#!/usr/bin/env python3
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; either version 2, or any later version.
"""Qualify owned named Buttons controls through an actual libatspi client."""
import argparse
import ctypes as C
import hashlib
import json
import os
from pathlib import Path
import re
import resource
import shutil
import subprocess
import time

from colorset_live import WindowAttributes
from geometry_transition_live import Client, Pointer
from live_x_harness import HarnessRuntime, start_display_server, wait_for_predicate
from log_echo import echo_messages
from mfl_stream_live import Connection


def run(args):
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    out = args.artifacts_dir.resolve()
    out.mkdir(parents=True, exist_ok=True)
    evidence = {'status': 'failed', 'profile':
        'absent-service' if args.absent else
        'adapter-disabled' if args.adapter_disabled else
        'keyboard-off' if args.keyboard_off else
        'transient-panel' if args.transient_panel else 'named-controls',
        'font': args.font, 'foreground': args.foreground,
        'background': args.background, 'commands': [], 'events': [],
        'native_status': [], 'checks': [], 'sha256': {
            name: hashlib.sha256(path.read_bytes()).hexdigest()
            for name, path in [('fixture', Path(__file__)),
                ('module', args.module), ('core', args.fvwm), ('mfl', args.mfl)]},
        'module_exit': {'returncode': None,
            'reason': 'core-owned process; fixture is not its waitpid parent'}}
    previous_environment = dict(os.environ)
    with HarnessRuntime(prefix='fvwm-buttons-atspi-') as runtime:
        client = connection = core = launcher = listener = None
        Atspi = GLib = None
        config = runtime.root / 'config'
        try:
            _, display = start_display_server(runtime, 'Xvfb',
                ['Xvfb', '-screen', '0', '1000x700x24', '-noreset'],
                'xserver.log', time.monotonic() + 10)
            bus_path = runtime.root / 'session-bus'
            address = 'unix:path=' + str(bus_path)
            environment = runtime.environment({'DISPLAY': display,
                'LC_ALL': 'C.UTF-8', 'LANG': 'C.UTF-8',
                'DBUS_SESSION_BUS_ADDRESS': address,
                'FVWMMFL_SOCKET_PATH': str(runtime.root)})
            bus = runtime.start('session-bus', ['dbus-daemon', '--session',
                '--nofork', '--address=' + address], 'session-bus.log', environment)
            wait_for_predicate('private session bus', bus_path.exists,
                               time.monotonic() + 5, process=bus)
            if not args.absent:
                launcher = runtime.start('accessibility-launcher',
                    [str(args.launcher), '--launch-immediately', '--a11y=1',
                     '--screen-reader=1'], 'atspi-launcher.log', environment)
                os.environ.update(environment)
                import gi
                gi.require_version('Atspi', '2.0')
                from gi.repository import Atspi, GLib, Gio
                session = Gio.DBusConnection.new_for_address_sync(address,
                    Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT |
                    Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION, None, None)

                def enabled():
                    try:
                        return session.call_sync('org.a11y.Bus', '/org/a11y/bus',
                            'org.freedesktop.DBus.Properties', 'Get',
                            GLib.Variant('(ss)', ('org.a11y.Status', 'IsEnabled')),
                            None, Gio.DBusCallFlags.NO_AUTO_START, 1000,
                            None).unpack()[0]
                    except GLib.Error:
                        return False

                wait_for_predicate('enabled accessibility launcher', enabled,
                                   time.monotonic() + 5, process=launcher)
                assert Atspi.init() == 0
                desktop = Atspi.get_desktop(0)
                assert desktop is not None

                def record_event(event, *unused):
                    evidence['events'].append({'type': event.type,
                        'detail1': event.detail1, 'detail2': event.detail2,
                        'path': event.source.path if event.source else None})

                listener = Atspi.EventListener.new(record_event, None)
                listener.register('object:state-changed')
                listener.register('object:property-change:accessible-name')
                listener.register('object:bounds-changed')
                bus_address = session.call_sync('org.a11y.Bus', '/org/a11y/bus',
                    'org.a11y.Bus', 'GetAddress', None, None,
                    Gio.DBusCallFlags.NO_AUTO_START, 1000, None).unpack()[0]
                caller = Gio.DBusConnection.new_for_address_sync(bus_address,
                    Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT |
                    Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION, None, None)

            config.write_text(
                f'ModulePath {args.mfl.resolve().parent}:{args.module.resolve().parent}\n'
                'Style * NoTitle, NoHandles, BorderWidth 0, ClickToFocus, '
                'TileCascadePlacement\n'
                f'Colorset 0 fg {args.foreground}, bg {args.background}\n'
                'Colorset 1 fg white, bg #606060\n'
                'AddToFunc StartFunction I Module FvwmMFL\n')
            log = runtime.root / 'core-debug.log'
            core = runtime.start('core', [str(args.fvwm.resolve()), '-d', display,
                '-f', str(config), '-v', '-o', str(log)], 'core.log', environment)
            endpoint = runtime.root / f"fvwm_mfl_{display.replace(':', '_')}.sock"
            wait_for_predicate('Buttons MFL endpoint', endpoint.exists,
                               time.monotonic() + 10, process=core)
            connection = Connection(endpoint)
            evidence['connection_profile'] = connection.record()
            connection.send(b'set echo\n')
            connection.echo('buttons-atspi-ready')
            client = Client(display)
            client.create()
            x, d, root = client.x, client.display, client.root
            pointer = Pointer(client)
            P, W = C.c_void_p, C.c_ulong
            scene_width, scene_height, columns = 480, 80, 3
            cell_width = scene_width // columns
            signatures = {
                'XGetWindowProperty': ([P, W, W, C.c_long, C.c_long, C.c_int, W,
                    C.POINTER(W), C.POINTER(C.c_int), C.POINTER(W),
                    C.POINTER(W), C.POINTER(P)], C.c_int),
                'XFetchName': ([P, W, C.POINTER(P)], C.c_int),
                'XInternAtom': ([P, C.c_char_p, C.c_int], W),
                'XGetWindowAttributes': ([P, W, C.POINTER(WindowAttributes)], C.c_int),
                'XTranslateCoordinates': ([P, W, W, C.c_int, C.c_int,
                    C.POINTER(C.c_int), C.POINTER(C.c_int), C.POINTER(W)], C.c_int),
                'XSetInputFocus': ([P, W, C.c_int, W], C.c_int),
                'XKeysymToKeycode': ([P, W], C.c_uint),
                'XUnmapWindow': ([P, W], C.c_int),
                'XGrabServer': ([P], C.c_int),
                'XUngrabServer': ([P], C.c_int),
            }
            for name, (arguments, result) in signatures.items():
                getattr(x, name).argtypes = arguments
                getattr(x, name).restype = result
            pointer.x.XTestFakeKeyEvent.argtypes = [P, C.c_uint, C.c_int, W]
            pointer.x.XTestFakeKeyEvent.restype = C.c_int

            class XError(C.Structure):
                _fields_ = [('type', C.c_int), ('display', P), ('resource', W),
                    ('serial', W), ('code', C.c_ubyte), ('request', C.c_ubyte),
                    ('minor', C.c_ubyte)]

            errors = []
            handler_type = C.CFUNCTYPE(C.c_int, P, C.POINTER(XError))

            @handler_type
            def on_error(_, error):
                errors.append([error.contents.code, error.contents.request])
                return 0

            x.XSetErrorHandler.argtypes = [handler_type]
            x.XSetErrorHandler.restype = P
            previous_handler = x.XSetErrorHandler(on_error)
            module_name = 'AssistiveButtons'
            sequence = 0

            def pump():
                if GLib is not None:
                    context = GLib.MainContext.default()
                    for _ in range(32):
                        if not context.pending():
                            break
                        context.iteration(False)

            def command(text):
                evidence['commands'].append(text)
                connection.send((text + '\n').encode())
                connection.echo('buttons-atspi-command')

            def barrier():
                nonlocal sequence
                sequence += 1
                tag = f'AT-SPI-BARRIER-{sequence}'
                command(f'SendToModule {module_name} '
                        f'ExpandButtonVars alpha Echo {tag}')
                wait_for_predicate(tag, lambda: tag in echo_messages(log.read_text()),
                                   time.monotonic() + 5, process=core)
                pump()

            def recorded_actions():
                return [match.group(1) for message in echo_messages(log.read_text())
                        if (match := re.fullmatch(r'A11Y-ACT-(\w+)', message))]

            def actions():
                barrier()
                return recorded_actions()

            def status():
                offset = len(log.read_bytes())
                command(f'SendToModule {module_name} KeyboardStatus')
                barrier()
                text = log.read_bytes()[offset:].decode(errors='replace')
                lines = [message.removeprefix('FVWM_BUTTONS_KEYBOARD_STATUS ')
                         for message in echo_messages(text)
                         if re.fullmatch(r'FVWM_BUTTONS_KEYBOARD_STATUS(?: \d+){9}',
                                         message)]
                assert lines, text
                values = [int(v) for v in lines[-1].split()]
                assert len(values) == 9 and values[0] == shown, values
                evidence['native_status'].append({'raw': lines[-1], 'values': values})
                return values

            # Read only currently managed windows, as in buttons_keyboard_live.
            def window_named():
                x.XGrabServer(d)
                try:
                    return find_named_client()
                finally:
                    x.XUngrabServer(d)
                    x.XSync(d, 0)
                    # A dead client may remain in the core's list briefly.
                    assert all(error == [3, 20] for error in errors), errors
                    if errors:
                        evidence.setdefault('retired_lookup_errors', []).extend(errors)
                    errors.clear()

            def find_named_client():
                atom = x.XInternAtom(d, b'_NET_CLIENT_LIST', 0)
                actual, fmt, count, after, data = W(), C.c_int(), W(), W(), P()
                assert x.XGetWindowProperty(d, root, atom, 0, 256, 0, 33,
                    C.byref(actual), C.byref(fmt), C.byref(count), C.byref(after),
                    C.byref(data)) == 0
                try:
                    if not actual.value:
                        return None
                    assert actual.value == 33 and fmt.value == 32 and not after.value
                    for window in C.cast(data, C.POINTER(W))[:count.value]:
                        name = P()
                        if x.XFetchName(d, window, C.byref(name)) and name:
                            try:
                                if C.string_at(name).decode() == module_name:
                                    return window
                            finally:
                                x.XFree(name)
                finally:
                    if data:
                        x.XFree(data)
                return None

            lines = ['Rows 1', f'Columns {columns}',
                f'Geometry {scene_width}x{scene_height}+20+20',
                'Frame 0', 'Padding 0 0', 'Font ' + args.font, 'Colorset 0',
                'DisabledColorset 1',
                'KeyboardNavigation ' + ('0' if args.keyboard_off else '1'),
                '(1x1+0+0, Id alpha, Title Alpha, Action "Echo A11Y-ACT-alpha")',
                '(1x1+1+0, Id beta, Title Café, Action "Echo A11Y-ACT-beta")',
                '(1x1+2+0, Id disabled, Disabled, Title Disabled, '
                'Action "Echo A11Y-ACT-disabled")']
            evidence['module_configuration'] = lines
            command('\n'.join(f'*{module_name}: {line}' for line in lines))
            mode = '-transientpanel ' if args.transient_panel else ''
            command(f'Module {args.module.name} {mode}{module_name}')
            shown = wait_for_predicate('Buttons native window', window_named,
                                      time.monotonic() + 10, process=core)
            evidence['native_window'] = shown
            x.XSetInputFocus(d, shown, 1, 0)
            x.XSync(d, 0)
            barrier()

            def native_rectangle():
                attributes, px, py, child = (WindowAttributes(), C.c_int(),
                                             C.c_int(), W())
                assert x.XGetWindowAttributes(d, shown, C.byref(attributes))
                assert x.XTranslateCoordinates(d, shown, root, 0, 0,
                    C.byref(px), C.byref(py), C.byref(child))
                return [px.value, py.value, attributes.width, attributes.height]

            actual = native_rectangle()
            evidence['native_rectangle'] = actual
            assert actual[2:] == [scene_width, scene_height], actual

            def tap_return():
                code = x.XKeysymToKeycode(d, 0xff0d)
                assert code
                try:
                    assert pointer.x.XTestFakeKeyEvent(d, code, True, 0)
                finally:
                    assert pointer.x.XTestFakeKeyEvent(d, code, False, 0)
                    x.XSync(d, 0)
                barrier()

            def mouse(index):
                px, py, _, _ = native_rectangle()
                pointer.motion(px + index * cell_width + cell_width // 2,
                               py + scene_height // 2)
                try:
                    pointer.button(True)
                finally:
                    pointer.button(False)
                barrier()

            def application():
                pump()
                for index in range(desktop.get_child_count()):
                    node = desktop.get_child_at_index(index)
                    if node is not None and node.get_name() == module_name:
                        return node
                return None

            if args.absent or args.adapter_disabled:
                if args.adapter_disabled:
                    absence = []
                    evidence['absence_observation'] = absence
                    deadline = time.monotonic() + 3
                    while time.monotonic() < deadline:
                        found = application()
                        absence.append({'monotonic': time.monotonic(),
                                        'application_present': found is not None})
                        assert found is None, 'disabled adapter unexpectedly exported'
                        assert core.poll() is None
                        time.sleep(0.05)
                    evidence['checks'].append('enabled service; no optional export over 3s')
                else:
                    result = subprocess.run(['dbus-send', '--bus=' + address,
                        '--print-reply', '--dest=org.freedesktop.DBus',
                        '/org/freedesktop/DBus', 'org.freedesktop.DBus.NameHasOwner',
                        'string:org.a11y.Bus'], capture_output=True, text=True, timeout=3)
                    assert result.returncode == 0 and 'boolean false' in result.stdout
                    evidence['service_absence_reply'] = result.stdout
                before = actions()
                mouse(0)
                assert actions() == before + ['alpha']
                mouse(2)
                assert actions() == before + ['alpha']
                x.XSetInputFocus(d, shown, 1, 0)
                x.XSync(d, 0)
                tap_return()
                assert actions() == before + ['alpha', 'alpha']
                evidence['checks'].append('native mouse/keyboard usable; disabled mouse refused')
            else:
                app = wait_for_predicate('Buttons libatspi application', application,
                                         time.monotonic() + 8, process=core)
                evidence['application'] = {'path': app.path,
                    'bus_name': app.app.bus_name, 'role': int(app.get_role())}
                assert app.get_role() == Atspi.Role.APPLICATION
                assert app.get_child_count() == 1
                frame = app.get_child_at_index(0)
                assert frame.get_role() == Atspi.Role.FRAME
                assert frame.get_child_count() == 3
                nodes = [frame.get_child_at_index(i) for i in range(3)]
                paths = [n.path for n in nodes]
                evidence['controls'] = [{'path': n.path, 'name': n.get_name(),
                    'role': int(n.get_role())} for n in nodes]
                assert [n.get_name() for n in nodes] == ['Alpha', 'Café', 'Disabled']
                assert all(n.get_role() == Atspi.Role.PUSH_BUTTON for n in nodes)

                def has(node, state):
                    pump()
                    return node.get_state_set().contains(state)

                def rectangle(node):
                    r = Atspi.Component.get_extents(node, Atspi.CoordType.SCREEN)
                    return [r.x, r.y, r.width, r.height]

                def geometry():
                    def coherent():
                        pump()
                        actual = native_rectangle()
                        expected = [[actual[0] + i * cell_width, actual[1],
                                     cell_width, scene_height]
                                    for i in range(columns)]
                        observed = [rectangle(n) for n in nodes]
                        value = {'native': actual, 'actual_controls': observed,
                                 'expected_configured_cells': expected}
                        return value if observed == expected else None
                    value = wait_for_predicate('native/assistive button pixels',
                        coherent, time.monotonic() + 3, process=core)
                    evidence.setdefault('geometry', []).append(value)
                    assert [frame.get_child_at_index(i).path for i in range(3)] == paths

                def refused(label, operation):
                    receipt = {'label': label}
                    evidence.setdefault('live_refusals', []).append(receipt)
                    try:
                        result = operation()
                    except GLib.Error as error:
                        receipt.update(error=str(error),
                                       error_type=type(error).__name__)
                        raise
                    receipt.update(value=result if type(result) is bool else
                                   repr(result), type=type(result).__name__)
                    assert type(result) is bool and result is False, receipt
                    return True

                geometry()
                for n in nodes[:2]:
                    assert has(n, Atspi.StateType.ENABLED)
                    assert has(n, Atspi.StateType.SENSITIVE)
                    assert has(n, Atspi.StateType.VISIBLE)
                    assert has(n, Atspi.StateType.SHOWING)
                assert not has(nodes[2], Atspi.StateType.ENABLED)
                assert not has(nodes[2], Atspi.StateType.SENSITIVE)
                before = actions()
                assert refused('disabled action',
                    lambda: Atspi.Action.do_action(nodes[2], 0))
                assert refused('disabled focus',
                    lambda: Atspi.Component.grab_focus(nodes[2]))
                assert actions() == before
                if args.transient_panel:
                    replies = []
                    submitted = []
                    evidence['queued_withdrawal'] = {'submitted': submitted,
                        'replies': replies, 'ordering': 'same connection; both '
                        'submitted before client pumping; server UnmapNotify '
                        'interleaving is not directly observed'}

                    def completed(connection, result, ordinal):
                        value = {'ordinal': ordinal,
                                 'monotonic': time.monotonic()}
                        try:
                            value['accepted'] = connection.call_finish(
                                result).unpack()[0]
                        except GLib.Error as error:
                            value['error'] = str(error)
                        replies.append(value)

                    for ordinal in range(2):
                        submitted.append({'ordinal': ordinal,
                            'path': nodes[0].path, 'interface':
                            'org.a11y.atspi.Action', 'method': 'DoAction',
                            'index': 0, 'monotonic': time.monotonic()})
                        caller.call(nodes[0].app.bus_name, nodes[0].path,
                            'org.a11y.atspi.Action', 'DoAction',
                            GLib.Variant('(i)', (0,)), None,
                            Gio.DBusCallFlags.NO_AUTO_START, 2000, None,
                            completed, ordinal)
                    caller.flush_sync(None)

                    def queued_finished():
                        pump()
                        return len(replies) == 2

                    wait_for_predicate('queued transient withdrawal replies',
                        queued_finished, time.monotonic() + 4, process=core)
                    ordered = sorted(replies, key=lambda value: value['ordinal'])
                    assert [value.get('accepted') for value in ordered] == [True, False]
                    assert actions() == before + ['alpha']
                    wait_for_predicate('transient native hide reflected', lambda:
                        not has(nodes[0], Atspi.StateType.SHOWING),
                        time.monotonic() + 3, process=core)
                    assert refused('transient hidden focus',
                        lambda: Atspi.Component.grab_focus(nodes[0]))
                    x.XMapWindow(d, shown)
                    x.XSync(d, 0)
                    wait_for_predicate('transient same-window remap', lambda:
                        has(nodes[0], Atspi.StateType.SHOWING),
                        time.monotonic() + 3, process=core)
                    geometry()
                    assert Atspi.Action.do_action(nodes[0], 0)
                    assert actions() == before + ['alpha', 'alpha']
                    evidence['checks'].extend(['queued native transient withdrawal '
                        'accepts first and refuses second action',
                        'one native command per mapped activation',
                        'same identities and geometry recover after remap'])
                else:
                    assert Atspi.Action.do_action(nodes[0], 0)
                    assert actions() == before + ['alpha']
                    if args.keyboard_off:
                        assert refused('navigation-off focus',
                            lambda: Atspi.Component.grab_focus(nodes[1]))
                        assert not any(has(n, Atspi.StateType.FOCUSED) for n in nodes)
                        assert status()[1:4] == [0, 0, 0]
                        evidence['checks'].append('navigation off refuses assistive focus')
                    else:
                        assert has(nodes[0], Atspi.StateType.FOCUSED)
                        event_start = len(evidence['events'])
                        evidence['native_tab_observation'] = {
                            'target_path': nodes[1].path,
                            'events_from': event_start,
                            'ordering': 'XTest Tab then GLib pumping only; no '
                                'assistive query or module barrier before event'}
                        code = x.XKeysymToKeycode(d, 0xff09)
                        assert code
                        try:
                            assert pointer.x.XTestFakeKeyEvent(d, code, True, 0)
                        finally:
                            assert pointer.x.XTestFakeKeyEvent(d, code, False, 0)
                            x.XSync(d, 0)

                        def native_focus_event():
                            pump()
                            return next((event for event in
                                evidence['events'][event_start:]
                                if event['path'] == nodes[1].path and
                                event['type'].startswith(
                                    'object:state-changed:focused') and
                                event['detail1'] == 1), None)

                        observed = wait_for_predicate('native Tab focus event '
                            'without assistive query', native_focus_event,
                            time.monotonic() + 3, process=core)
                        evidence['native_tab_observation']['event'] = observed
                        assert has(nodes[1], Atspi.StateType.FOCUSED)
                        assert status()[1:6] == [1, 1, 2, 0, 0]
                        assert Atspi.Component.grab_focus(nodes[0])
                        wait_for_predicate('assistive focus reset to Alpha',
                            lambda: has(nodes[0], Atspi.StateType.FOCUSED),
                            time.monotonic() + 3, process=core)
                        evidence['checks'].append('native Tab publishes focus '
                            'event without an assistive query waking the server')
                        assert Atspi.Component.grab_focus(nodes[1])

                        def focused():
                            pump()
                            return [i for i, n in enumerate(nodes)
                                if has(n, Atspi.StateType.FOCUSED)] == [1]

                        wait_for_predicate('Café actual assistive focus', focused,
                                           time.monotonic() + 3, process=core)
                        assert status()[1:6] == [1, 1, 2, 0, 0]
                        tap_return()
                        assert actions() == before + ['alpha', 'beta']
                        evidence['checks'].append('assistive focus agrees with native status and Return')
                    command(f'SendToModule {module_name} ChangeButton beta '
                            'Title "Café new", Enabled 0')
                    barrier()
                    def title_committed():
                        pump()
                        return (nodes[1].get_name() == 'Café new' and
                                not has(nodes[1], Atspi.StateType.ENABLED))

                    wait_for_predicate('committed semantic title and disabled state',
                        title_committed,
                        time.monotonic() + 3, process=core)
                    before = actions()
                    assert refused('dynamically disabled action',
                        lambda: Atspi.Action.do_action(nodes[1], 0))
                    assert refused('dynamically disabled focus',
                        lambda: Atspi.Component.grab_focus(nodes[1]))
                    assert actions() == before
                    command(f'SendToModule {module_name} ChangeButton beta Enabled 1')
                    barrier()
                    wait_for_predicate('committed enabled state',
                        lambda: has(nodes[1], Atspi.StateType.ENABLED),
                        time.monotonic() + 3, process=core)
                    geometry()
                    assert Atspi.Action.do_action(nodes[1], 0)
                    assert actions() == before + ['beta']
                    x.XUnmapWindow(d, shown)
                    x.XSync(d, 0)
                    wait_for_predicate('hidden assistive controls', lambda:
                        not has(nodes[0], Atspi.StateType.SHOWING),
                        time.monotonic() + 3, process=core)
                    before = actions()
                    assert refused('hidden action',
                        lambda: Atspi.Action.do_action(nodes[0], 0))
                    assert refused('hidden focus',
                        lambda: Atspi.Component.grab_focus(nodes[0]))
                    assert actions() == before
                    x.XMapWindow(d, shown)
                    x.XSync(d, 0)
                    wait_for_predicate('remapped assistive controls', lambda:
                        has(nodes[0], Atspi.StateType.SHOWING),
                        time.monotonic() + 3, process=core)
                    geometry()
                    assert Atspi.Action.do_action(nodes[0], 0)
                    assert actions() == before + ['alpha']
                    if args.capture:
                        result = subprocess.run([str(args.capture.resolve()),
                            str(out / 'named-buttons')], env=environment,
                            capture_output=True, text=True, timeout=10)
                        assert result.returncode == 0, result.stderr
                        evidence['capture'] = result.stdout.strip()
                    evidence['checks'].extend(['actual names/roles/configured cell pixels',
                        'disabled assistive action/focus refusal',
                        'exactly-once native command dispatch',
                        'committed title/availability preserve identities and native action',
                        'hidden refusal and same-identity remap recovery'])
            evidence['native_actions'] = actions()
            command(f'KillModule {args.module.name} {module_name}')
            wait_for_predicate('Buttons native window removed',
                lambda: window_named() is None, time.monotonic() + 5, process=core)
            evidence['native_window_removed'] = True

            def destroyed():
                assert not errors, errors
                rr, parent, values, count = W(), W(), C.POINTER(W)(), C.c_uint()
                exists = x.XQueryTree(d, shown, C.byref(rr), C.byref(parent),
                                     C.byref(values), C.byref(count))
                x.XSync(d, 0)
                if exists:
                    if values:
                        x.XFree(values)
                    assert not errors, errors
                    return False
                # Scoped expected BadWindow from this exact retired-window query.
                assert errors == [[3, 15]], errors
                evidence['destroyed_window_query'] = {'window': shown,
                    'result': exists, 'xerrors': list(errors)}
                errors.clear()
                return True

            wait_for_predicate('Buttons X window destroyed', destroyed,
                               time.monotonic() + 5, process=core)
            evidence['native_window_destroyed'] = True
            if not args.absent and not args.adapter_disabled:
                stale = []
                evidence['stale_calls'] = stale
                for interface, member, parameters in [
                    ('org.a11y.atspi.Accessible', 'GetRole', None),
                    ('org.a11y.atspi.Action', 'DoAction', GLib.Variant('(i)', (0,)))]:
                    def retired():
                        try:
                            reply = caller.call_sync(
                                nodes[0].app.bus_name, nodes[0].path,
                                interface, member, parameters, None,
                                Gio.DBusCallFlags.NO_AUTO_START, 1000, None)
                            stale.append({'interface': interface, 'member': member,
                                'reply': str(reply), 'monotonic': time.monotonic()})
                            return False
                        except GLib.Error as error:
                            value = str(error)
                            stale.append({'interface': interface, 'member': member,
                                'error': value, 'monotonic': time.monotonic()})
                            # A timeout does not establish retirement/refusal.
                            assert any(name in value for name in (
                                'UnknownObject', 'ServiceUnknown', 'NameHasNoOwner')), value
                            return True
                    wait_for_predicate('retired raw Buttons ' + member,
                        retired, time.monotonic() + 3, process=core)
                assert recorded_actions() == evidence['native_actions']
                evidence['checks'].append('retired raw D-Bus query/action refused')
            connection.send(b'Quit\n')
            code = core.wait_until_exit(time.monotonic() + 5)
            evidence['core_exit'] = {'returncode': code, 'clean': code == 0}
            assert code == 0
            evidence['status'] = 'passed'
        except BaseException as error:
            evidence['error'] = repr(error)
            raise
        finally:
            if connection:
                connection.close()
            if core:
                core.close(time.monotonic() + 5)
                evidence.setdefault('core_exit', {'returncode': core.poll(),
                    'clean': core.poll() == 0, 'cleanup_observation': True})
            if client:
                client.close()
                if 'previous_handler' in locals():
                    x.XSetErrorHandler.argtypes = [P]
                    x.XSetErrorHandler(previous_handler)
            if Atspi is not None:
                if listener is not None:
                    listener.deregister('object:state-changed')
                    listener.deregister('object:property-change:accessible-name')
                    listener.deregister('object:bounds-changed')
                Atspi.exit()
            os.environ.clear()
            os.environ.update(previous_environment)
            for path in runtime.root.glob('*.log'):
                shutil.copy2(path, out / path.name)
            if config.exists():
                shutil.copy2(config, out / 'config')
            (out / 'evidence.json').write_text(json.dumps(evidence, indent=2) + '\n')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    for name in ('module', 'fvwm', 'mfl', 'artifacts-dir'):
        parser.add_argument('--' + name, type=Path, required=True)
    parser.add_argument('--launcher', type=Path,
                        default=Path('/usr/libexec/at-spi-bus-launcher'))
    parser.add_argument('--font', default='xft:DejaVu Sans:size=12')
    parser.add_argument('--foreground', default='white')
    parser.add_argument('--background', default='#253140')
    parser.add_argument('--capture', type=Path)
    profiles = parser.add_mutually_exclusive_group()
    profiles.add_argument('--absent', action='store_true')
    profiles.add_argument('--adapter-disabled', action='store_true')
    profiles.add_argument('--keyboard-off', action='store_true')
    profiles.add_argument('--transient-panel', action='store_true')
    run(parser.parse_args())
