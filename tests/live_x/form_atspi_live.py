#!/usr/bin/env python3
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License; either version 2,
# or (at your option) any later version.
"""Query and operate native Form through libatspi on an owned private bus."""
import argparse
import ctypes as C
import ctypes.util
import hashlib
import json
import os
from pathlib import Path
import selectors
import resource
import struct
import subprocess
import time

from colorset_live import WindowAttributes
from live_x_harness import HarnessRuntime, start_display_server, wait_for_predicate
from script_transport_live import packet, WORD
from selection_live import Event


def run(args):
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    args.module = args.module.resolve()
    args.artifacts_dir.mkdir(parents=True, exist_ok=True)
    evidence = {'module_sha256': hashlib.sha256(args.module.read_bytes()).hexdigest(),
                'profile': 'absent-service' if args.absent else 'libatspi',
                'font': args.font, 'status': 'failed', 'checks': []}
    previous_environment = dict(os.environ)
    with HarnessRuntime(prefix='fvwm-form-atspi-') as runtime:
        _, display = start_display_server(runtime, 'Xvfb',
            ['Xvfb', '-screen', '0', '1000x700x24', '-noreset'],
            'xserver.log', time.monotonic() + 10)
        bus_path = runtime.root / 'session-bus'
        address = 'unix:path=' + str(bus_path)
        environment = runtime.environment({'DISPLAY': display,
            'LC_ALL': 'C.UTF-8', 'LANG': 'C.UTF-8', 'XMODIFIERS': '@im=none',
            'DBUS_SESSION_BUS_ADDRESS': address})
        bus = runtime.start('session-bus', ['dbus-daemon', '--session',
            '--nofork', '--address=' + address], 'session-bus.log',
            environment=environment)
        wait_for_predicate('private session bus', bus_path.exists,
                           time.monotonic() + 5, process=bus)
        launcher = None
        Atspi = GLib = None
        events = []
        listener = None
        if not args.absent:
            launcher = runtime.start('accessibility-launcher', [str(args.launcher),
                '--launch-immediately', '--a11y=1', '--screen-reader=1'],
                'atspi-launcher.log', environment=environment)
            os.environ.update(environment)
            import gi
            gi.require_version('Atspi', '2.0')
            from gi.repository import Atspi, GLib, Gio
            session = Gio.DBusConnection.new_for_address_sync(address,
                Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT |
                Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION, None, None)

            def enabled():
                try:
                    result = session.call_sync('org.a11y.Bus', '/org/a11y/bus',
                        'org.freedesktop.DBus.Properties', 'Get',
                        GLib.Variant('(ss)', ('org.a11y.Status', 'IsEnabled')),
                        None, Gio.DBusCallFlags.NO_AUTO_START, 1000, None)
                    return result.unpack()[0]
                except GLib.Error:
                    return False

            wait_for_predicate('enabled accessibility launcher', enabled,
                               time.monotonic() + 5, process=launcher)
            assert Atspi.init() == 0
            desktop = Atspi.get_desktop(0)
            assert desktop is not None

            def record_event(event, *unused):
                events.append({'type': event.type, 'detail1': event.detail1})

            listener = Atspi.EventListener.new(record_event, None)
            listener.register('object:state-changed')
            listener.register('object:text-caret-moved')

        x = C.CDLL(ctypes.util.find_library('X11'))
        P, W = C.c_void_p, C.c_ulong
        signatures = {
            'XOpenDisplay': ([C.c_char_p], P),
            'XDefaultRootWindow': ([P], W),
            'XQueryTree': ([P, W, C.POINTER(W), C.POINTER(W),
                           C.POINTER(C.POINTER(W)), C.POINTER(C.c_uint)], C.c_int),
            'XFetchName': ([P, W, C.POINTER(P)], C.c_int),
            'XFree': ([P], C.c_int),
            'XGetWindowAttributes': ([P, W, C.POINTER(WindowAttributes)], C.c_int),
            'XTranslateCoordinates': ([P, W, W, C.c_int, C.c_int,
                C.POINTER(C.c_int), C.POINTER(C.c_int), C.POINTER(W)], C.c_int),
            'XKeysymToKeycode': ([P, W], C.c_uint),
            'XSendEvent': ([P, W, C.c_int, C.c_long, C.POINTER(Event)], C.c_int),
            'XSetInputFocus': ([P, W, C.c_int, W], C.c_int),
            'XSync': ([P, C.c_int], C.c_int),
            'XGrabServer': ([P], C.c_int),
            'XUngrabServer': ([P], C.c_int),
            'XMapWindow': ([P, W], C.c_int),
            'XDestroyWindow': ([P, W], C.c_int),
            'XCloseDisplay': ([P], C.c_int),
        }
        for name, (arguments, result) in signatures.items():
            getattr(x, name).argtypes = arguments
            getattr(x, name).restype = result
        connection = x.XOpenDisplay(display.encode())
        assert connection
        incoming, producer = os.pipe()
        consumer, outgoing = os.pipe()
        process = None
        try:
            root = x.XDefaultRootWindow(connection)
            process = runtime.start('form', [str(args.module), str(outgoing),
                str(incoming), '/dev/null', '0', '0', 'FormAtspi'],
                'form.log', environment=environment, pass_fds=(incoming, outgoing))
            os.close(incoming)
            incoming = -1
            os.close(outgoing)
            outgoing = -1
            os.set_blocking(consumer, False)
            buffer, commands = bytearray(), []

            def receive(predicate, timeout=5):
                deadline = time.monotonic() + timeout
                with selectors.DefaultSelector() as ready:
                    ready.register(consumer, selectors.EVENT_READ)
                    while not predicate():
                        left = deadline - time.monotonic()
                        assert left > 0 and ready.select(left), commands
                        data = os.read(consumer, 65536)
                        assert data, commands
                        buffer.extend(data)
                        while len(buffer) >= 2 * WORD:
                            _, length = struct.unpack('@LL', buffer[:2 * WORD])
                            assert length < 20000
                            size = 3 * WORD + length
                            if len(buffer) < size:
                                break
                            commands.append(bytes(buffer[2 * WORD:2 * WORD + length]).decode())
                            del buffer[:size]

            receive(lambda: any('Send_ConfigInfo' in line for line in commands))
            os.write(producer, packet(1 << 18, (0, 0, 0), '*FvwmFormDefaultRead y'))
            os.write(producer, packet(1 << 19))
            receive(lambda: sum('Send_ConfigInfo' in line for line in commands) >= 2)
            config = ['Position 0', 'Fore ' + args.foreground,
                'Back ' + args.background, 'ItemFore ' + args.foreground,
                'ItemBack ' + args.background,
                'Font ' + args.font, 'ButtonFont ' + args.font,
                'InputFont ' + args.font, 'Line left',
                'Text "Query"', 'Input query 16 "seed-é"',
                'Line left', 'Selection options multiple',
                'Choice enabled yes off "Enabled"', 'Line left',
                'Button continue "Apply" F12', 'Command Nop a11y-activated',
                'Button quit "Quit" F11', 'Command Nop a11y-quit']
            for line in config:
                os.write(producer, packet(1 << 18, (0, 0, 0), '*FormAtspi' + line))
            os.write(producer, packet(1 << 19))
            receive(lambda: 'NOP FINISHED STARTUP' in commands)

            def children(window):
                rr, parent = W(), W()
                values, count = C.POINTER(W)(), C.c_uint()
                assert x.XQueryTree(connection, window, C.byref(rr), C.byref(parent),
                                   C.byref(values), C.byref(count))
                try:
                    return list(values[:count.value])
                finally:
                    if values:
                        x.XFree(values)

            def frame():
                for window in children(root):
                    name = P()
                    if x.XFetchName(connection, window, C.byref(name)) and name:
                        try:
                            if C.string_at(name) == b'FormAtspi':
                                return window
                        finally:
                            x.XFree(name)
                return None

            shown = wait_for_predicate('FormAtspi frame', frame,
                                       time.monotonic() + 5, process=process)
            attributes = WindowAttributes()
            wait_for_predicate('mapped FormAtspi', lambda:
                x.XGetWindowAttributes(connection, shown, C.byref(attributes)) and
                attributes.map_state == 2, time.monotonic() + 5, process=process)
            x.XSetInputFocus(connection, shown, 1, 0)
            x.XSync(connection, 0)

            def pump():
                if GLib is not None:
                    context = GLib.MainContext.default()
                    for _ in range(32):
                        if not context.pending():
                            break
                        context.iteration(False)

            if args.absent:
                event = Event()
                event.key.type, event.key.display = 2, connection
                event.key.window, event.key.root = shown, root
                event.key.same_screen = 1
                event.key.keycode = x.XKeysymToKeycode(connection, 0xffc9)  # F12
                assert x.XSendEvent(connection, shown, 0, 1, C.byref(event))
                x.XSync(connection, 0)
                receive(lambda: 'Nop a11y-activated' in commands)
                result = subprocess.run(['dbus-send', '--bus=' + address,
                    '--print-reply', '--dest=org.freedesktop.DBus',
                    '/org/freedesktop/DBus', 'org.freedesktop.DBus.NameHasOwner',
                    'string:org.a11y.Bus'], capture_output=True, text=True, timeout=3)
                assert result.returncode == 0 and 'boolean false' in result.stdout
                evidence['checks'].append('mapped keyboard action without assistive service')
            else:
                def application():
                    pump()
                    for index in range(desktop.get_child_count()):
                        app = desktop.get_child_at_index(index)
                        if app is not None and app.get_name() == 'FormAtspi':
                            return app
                    return None

                app = wait_for_predicate('libatspi Form application', application,
                                         time.monotonic() + 8, process=process)
                assert app.get_role() == Atspi.Role.APPLICATION
                dialog = app.get_child_at_index(0)
                assert dialog.get_role() == Atspi.Role.DIALOG
                controls = [dialog.get_child_at_index(i)
                            for i in range(dialog.get_child_count())]
                assert any(c.get_role() == Atspi.Role.LABEL and c.get_name() == 'Query'
                           for c in controls)
                field = next(c for c in controls if c.get_role() == Atspi.Role.TEXT)
                choice = next(c for c in controls if c.get_role() == Atspi.Role.CHECK_BOX)
                button = next(c for c in controls if c.get_role() == Atspi.Role.PUSH_BUTTON)
                assert field.get_name() == 'Query'
                assert choice.get_name() == 'Enabled' and button.get_name() == 'Apply'
                # GI returns Accessible proxies for interface lookups. Its
                # deprecated no-argument get_text shadows Text.get_text; call
                # the interface explicitly to select the actual wire method.
                assert Atspi.Text.get_text(field, 0, -1) == 'seed-é'
                assert Atspi.Text.get_character_count(field) == 6
                assert 0 <= Atspi.Text.get_caret_offset(field) <= 6
                assert Atspi.Component.grab_focus(field)
                assert Atspi.Text.set_caret_offset(field, 2)

                def caret_changed():
                    pump()
                    return Atspi.Text.get_caret_offset(field) == 2

                wait_for_predicate('assistive caret change', caret_changed,
                                   time.monotonic() + 3, process=process)
                rect = Atspi.Component.get_extents(field, Atspi.CoordType.SCREEN)
                observed = (rect.x, rect.y, rect.width, rect.height)
                actual = []
                for window in children(shown):
                    child_attributes = WindowAttributes()
                    if not x.XGetWindowAttributes(connection, window,
                                                   C.byref(child_attributes)):
                        continue
                    px, py, child = C.c_int(), C.c_int(), W()
                    assert x.XTranslateCoordinates(connection, window, root, 0, 0,
                        C.byref(px), C.byref(py), C.byref(child))
                    actual.append((px.value, py.value, child_attributes.width,
                                   child_attributes.height))
                assert observed in actual, (observed, actual)
                evidence['input_screen_pixels'] = list(observed)
                if args.capture:
                    capture = subprocess.run([str(args.capture.resolve()),
                        str(args.artifacts_dir.resolve())], env=environment,
                        capture_output=True, text=True, timeout=10)
                    assert capture.returncode == 0, capture.stderr
                    evidence['capture'] = capture.stdout.strip()
                proc = Path('/proc') / str(process.process.pid)
                if proc.is_dir():
                    def sample():
                        status = dict(line.split(':', 1) for line in
                            (proc / 'status').read_text().splitlines() if ':' in line)
                        usage = (proc / 'stat').read_text().split(') ', 1)[1].split()
                        return {'rss': status.get('VmRSS', '').strip(),
                            'threads': int(status['Threads']),
                            'user_ticks': int(usage[11]), 'system_ticks': int(usage[12]),
                            'voluntary_switches': int(status['voluntary_ctxt_switches']),
                            'involuntary_switches': int(status['nonvoluntary_ctxt_switches'])}
                    before = sample()
                    time.sleep(1)
                    after = sample()
                    evidence['idle_observation'] = {'seconds': 1,
                        'clock_ticks_per_second': os.sysconf('SC_CLK_TCK'),
                        'before': before, 'after': after,
                        'scope': 'single Form process high-water/idle observation, not a whole desktop benchmark'}
                assert not choice.get_state_set().contains(Atspi.StateType.CHECKED)
                assert Atspi.Action.do_action(choice, 0)

                def checked():
                    pump()
                    return choice.get_state_set().contains(Atspi.StateType.CHECKED)

                wait_for_predicate('assistive choice state', checked,
                                   time.monotonic() + 3, process=process)
                assert Atspi.Action.get_n_actions(button) == 1
                assert Atspi.Action.do_action(button, 0)
                receive(lambda: 'Nop a11y-activated' in commands)
                os.write(producer, packet(1 << 18, (0, 0, 0), '*FormAtspiUnMap'))
                wait_for_predicate('hidden Form', lambda:
                    x.XGetWindowAttributes(connection, shown, C.byref(attributes)) and
                    attributes.map_state == 0, time.monotonic() + 3, process=process)
                assert not Atspi.Action.do_action(button, 0)
                os.write(producer, packet(1 << 18, (0, 0, 0), '*FormAtspiMap'))
                wait_for_predicate('remapped assistive focus',
                    lambda: Atspi.Component.grab_focus(field),
                    time.monotonic() + 3, process=process)
                quit_button = next(c for c in controls if c.get_name() == 'Quit')
                a11y_address = session.call_sync('org.a11y.Bus', '/org/a11y/bus',
                    'org.a11y.Bus', 'GetAddress', None, None,
                    Gio.DBusCallFlags.NO_AUTO_START, 1000, None).unpack()[0]
                caller = Gio.DBusConnection.new_for_address_sync(a11y_address,
                    Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT |
                    Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION, None, None)
                replies = []
                def completed(connection, result, ordinal):
                    replies.append((ordinal, connection.call_finish(result).unpack()[0]))
                for ordinal in range(2):
                    caller.call(quit_button.app.bus_name, quit_button.path,
                        'org.a11y.atspi.Action', 'DoAction', GLib.Variant('(i)', (0,)),
                        None, Gio.DBusCallFlags.NO_AUTO_START, 2000, None,
                        completed, ordinal)
                def withdrawn_replies():
                    pump()
                    return len(replies) == 2
                wait_for_predicate('two queued withdrawal actions', withdrawn_replies,
                    time.monotonic() + 3, process=process)
                assert sorted(replies) == [(0, True), (1, False)], replies
                receive(lambda: 'Nop a11y-quit' in commands)
                assert commands.count('Nop a11y-quit') == 1
                caller.close_sync(None)
                evidence['queued_quit_replies'] = sorted(replies)
                if args.whole_frame_destroy:
                    # Queue a MapNotify for a window already destroyed by the time
                    # its owner can query coordinates. The grab is fixture-owned.
                    x.XGrabServer(connection)
                    x.XMapWindow(connection, shown)
                    x.XDestroyWindow(connection, shown)
                    x.XSync(connection, 0)
                    x.XUngrabServer(connection)
                    x.XSync(connection, 0)
                else:
                    process.close(time.monotonic() + 3)
                stale_refused = False
                try:
                    stale_refused = not Atspi.Action.do_action(button, 0)
                except GLib.Error:
                    stale_refused = True
                assert stale_refused
                if args.whole_frame_destroy:
                    evidence['post_destroy_form_exit'] = process.process.poll()
                    assert evidence['post_destroy_form_exit'] is None, 'stale coordinate query killed Form'
                process.close(time.monotonic() + 3)
                pump()
                assert any(e['type'].startswith('object:state-changed:checked')
                           for e in events), events
                evidence['events'] = events
                evidence['checks'].extend(['names and roles', 'UTF-8 text and caret',
                    'actual X child pixel rectangle', 'choice action and state event',
                    'button through Form command engine', 'hidden action refusal',
                    'queued withdrawal action revoked before UnmapNotify',
                    ('whole-frame survival (separate diagnostic)' if args.whole_frame_destroy
                     else 'stale process action refusal')])
            evidence['status'] = 'passed'
        finally:
            if process is not None:
                process.close(time.monotonic() + 3)
                (args.artifacts_dir / 'form.log').write_bytes(process.log_path.read_bytes())
            if launcher is not None:
                (args.artifacts_dir / 'atspi-launcher.log').write_bytes(
                    launcher.log_path.read_bytes())
            for descriptor in (incoming, outgoing, producer, consumer):
                if descriptor >= 0:
                    os.close(descriptor)
            x.XCloseDisplay(connection)
            if Atspi is not None:
                if listener is not None:
                    listener.deregister('object:state-changed')
                    listener.deregister('object:text-caret-moved')
                Atspi.exit()
            os.environ.clear()
            os.environ.update(previous_environment)
            (args.artifacts_dir / 'evidence.json').write_text(
                json.dumps(evidence, indent=2) + '\n')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--module', type=Path, required=True)
    parser.add_argument('--artifacts-dir', type=Path, required=True)
    parser.add_argument('--launcher', type=Path,
                        default=Path('/usr/libexec/at-spi-bus-launcher'))
    parser.add_argument('--font', default='xft:DejaVu Sans:size=12')
    parser.add_argument('--foreground', default='white')
    parser.add_argument('--background', default='#253140')
    parser.add_argument('--capture', type=Path)
    parser.add_argument('--whole-frame-destroy', action='store_true',
        help='diagnose inherited whole-frame destruction; not a passing acceptance profile')
    parser.add_argument('--absent', action='store_true')
    run(parser.parse_args())
