#!/usr/bin/env python3
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License; either version 2,
# or (at your option) any later version.
"""Query and operate native Form through libatspi on an owned private bus."""
import argparse
import base64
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

UNICODE_TEXT = ('a\u0301\U0001f469\u200d\U0001f4bb'
                '\U0001f1fa\U0001f1f8z')


def run(args):
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    args.module = args.module.resolve()
    args.artifacts_dir.mkdir(parents=True, exist_ok=True)
    evidence = {'module_sha256': hashlib.sha256(args.module.read_bytes()).hexdigest(),
                'profile': 'grapheme-interoperability' if args.graphemes else
                           'list-selection' if args.list_selection else
                           'queued-timeout' if args.queued_timeout else
                           'unicode-scale' if args.unicode_scale else
                           'absent-service' if args.absent else 'libatspi',
                'font': args.font, 'status': 'failed', 'checks': []}
    row_profile = (args.row_boundaries or args.export_limit or
                   args.export_over_limit or args.adapter_disabled)
    if row_profile:
        evidence['profile'] = ('row-boundaries' if args.row_boundaries else
            'export-limit' if args.export_limit else
            'adapter-disabled' if args.adapter_disabled else 'export-over-limit')
    screen_width, screen_height = ((args.row_screen_width or 1600, 1000)
                                   if args.row_boundaries else (1000, 700))
    previous_environment = dict(os.environ)
    with HarnessRuntime(prefix='fvwm-form-atspi-') as runtime:
        _, display = start_display_server(runtime, 'Xvfb',
            ['Xvfb', '-screen', '0',
             f'{screen_width}x{screen_height}x24', '-noreset'],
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
                events.append({'type': event.type, 'detail1': event.detail1,
                    'source_path': getattr(event.source, 'path', None),
                    'child_path': getattr(event.any_data, 'path', None)})

            listener = Atspi.EventListener.new(record_event, None)
            listener.register('object:state-changed')
            listener.register('object:text-caret-moved')
            if args.list_selection or args.row_boundaries or args.export_limit or args.large_collection:
                listener.register('object:selection-changed')
            if args.large_collection:
                listener.register('object:children-changed')

        x = C.CDLL(ctypes.util.find_library('X11'))
        P, W = C.c_void_p, C.c_ulong
        signatures = {
            'XOpenDisplay': ([C.c_char_p], P),
            'XDefaultRootWindow': ([P], W),
            'XQueryTree': ([P, W, C.POINTER(W), C.POINTER(W),
                           C.POINTER(C.POINTER(W)), C.POINTER(C.c_uint)], C.c_int),
            'XFetchName': ([P, W, C.POINTER(P)], C.c_int),
            'XInternAtom': ([P, C.c_char_p, C.c_int], W),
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
            'XResizeWindow': ([P, W, C.c_uint, C.c_uint], C.c_int),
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
            if args.large_collection:
                config = ['Position 20 20', 'Fore ' + args.foreground,
                    'Back ' + args.background, 'ItemFore ' + args.foreground,
                    'ItemBack ' + args.background, 'Font ' + args.font,
                    'InputFont ' + args.font, 'Line left', 'Text "Query"',
                    'Input query 16 "seed"', 'Line left', 'Text "Files"',
                    'Line left', 'List picks 32 4', 'ListViewport 18 1',
                    'ListVersioned', 'ListWatch large-watch']
                config += ['ListItem off "Entry %04d" file' % i for i in range(4096)]
                config += ['Line left', 'Button continue "Apply" F12',
                    'Command Nop a11y-activated']
            if args.scroll_pointer:
                pointer_text = ''.join(chr(33 + i) for i in range(80))
                config = ['Position 20 20', 'Fore ' + args.foreground,
                    'Back ' + args.background, 'ItemFore ' + args.foreground,
                    'ItemBack ' + args.background, 'Font ' + args.font,
                    'InputFont ' + args.font, 'Line left', 'Text "Query"',
                    'InputHex query 8 x' + pointer_text.encode().hex(),
                    'Line left', 'Button continue "Apply" F12',
                    'Command Nop a11y-activated']
            if args.choice_keyboard:
                config = ['Position 20 20', 'Fore ' + args.foreground,
                    'Back ' + args.background, 'ItemFore ' + args.foreground,
                    'ItemBack ' + args.background, 'Font ' + args.font,
                    'ButtonFont ' + args.font, 'InputFont ' + args.font,
                    'Line left', 'Text "Query"', 'Input query 16 "seed"',
                    'Line left', 'Selection mode single',
                    'Choice red red on "Red"', 'Choice blue blue off "Blue"',
                    'Line left', 'Selection options multiple',
                    'Choice enabled yes off "Enabled"',
                    'Line left', 'Text "Tail"', 'Input tail 16 "tail"',
                    'Line left', 'Button continue "Apply" F12',
                    'Command Nop a11y-activated']
            if args.unicode_scale:
                config = ['Position 20 20', 'UIScale monitor',
                    'Fore ' + args.foreground, 'Back ' + args.background,
                    'ItemFore ' + args.foreground, 'ItemBack ' + args.background,
                    'Font ' + args.font, 'ButtonFont ' + args.font,
                    'InputFont ' + args.font, 'Line left', 'Text "Query"',
                    'InputHex query 16 x' + UNICODE_TEXT.encode().hex(),
                    'Line left', 'List picks 32 3', 'ListViewport 24 1',
                    'ListVersioned', 'ListItem off "scale fixture" file',
                    'Line left', 'Button continue "Apply" F12',
                    'Command Nop a11y-activated']
            if args.graphemes:
                config = ['Position 20 20', 'Fore ' + args.foreground,
                    'Back ' + args.background, 'ItemFore ' + args.foreground,
                    'ItemBack ' + args.background, 'Font ' + args.font,
                    'ButtonFont ' + args.font, 'InputFont ' + args.font,
                    'Line left', 'Text "Query"', 'InputHex query 16 x' +
                    UNICODE_TEXT.encode().hex(), 'Line left', 'Text "Read only"',
                    'InputHex locked 16 x' + UNICODE_TEXT.encode().hex(),
                    'InputReadonly locked', 'Line left',
                    'Button continue "Observe" F12',
                    'Command Nop grapheme-values x$(query:Base64) x$(locked:Base64)',
                    'Button restart "Reset" F10']
                if args.grapheme_regressions_only:
                    config += ['Line left', 'Text "Paste target"',
                        'InputHex paste 16 x' + '👩💻'.encode().hex(),
                        'Line left', 'Text "Merge target"',
                        'InputHex merge 16 x' + '🇦x🇧'.encode().hex(),
                        'Line left', 'Button continue "Regression values" F9',
                        'Command Nop grapheme-regressions '
                        'x$(paste:Base64) x$(merge:Base64)']
            if args.list_selection:
                config = ['Position 20 20', 'Fore ' + args.foreground,
                    'Back ' + args.background, 'ItemFore ' + args.foreground,
                    'ItemBack ' + args.background, 'Font ' + args.font,
                    'InputFont ' + args.font, 'Line left', 'Text "Query"',
                    'Input query 16 "seed"', 'Line left', 'List picks 32 3',
                    'ListVersioned', 'ListWatch a11y-list-watch',
                    'ListItem on "Alpha" file',
                    'ListItem off "Café" directory',
                    'ListItem off "Third" file', 'Line left',
                    'Button continue "Apply" F12',
                    'Command Nop a11y-activated']
            if row_profile and not args.adapter_disabled:
                row_count = 6 if args.row_boundaries else 4096
                extra_controls = 250 if args.export_limit else 251 if args.export_over_limit else 0
                labels = [f'Entry {i + 1:03d} Café' for i in range(row_count)]
                config = ['Position 20 20', 'Fore ' + args.foreground,
                    'Back ' + args.background, 'ItemFore ' + args.foreground,
                    'ItemBack ' + args.background, 'Font ' + args.font,
                    'ButtonFont ' + args.font, 'InputFont ' + args.font,
                    'Line left', 'Text "Query"', 'Input query 16 "seed"',
                    'Line left', 'List picks 64 2']
                if extra_controls:
                    query_index = config.index('Text "Query"')
                    config[query_index:query_index] = ['Text "Aux %03d"' % i
                        for i in range(extra_controls)] + ['Line left']
                if args.row_boundaries:
                    config += ['ListViewport 12 2', 'UIScale monitor']
                config += ['ListVersioned', 'ListWatch boundary-watch']
                config += ['ListItem off "' + label + '" file'
                           for label in labels]
                config += ['Line left', 'Button continue "Apply" F12',
                           'Command Nop a11y-activated']
                evidence['row_config'] = {'rows': row_count,
                    'non_row_objects': {'application': 1, 'dialog': 1,
                        'label': 1 + extra_controls, 'input': 1, 'list': 1, 'button': 1},
                    'expected_objects': row_count + 6 + extra_controls, 'labels': labels}
            if args.adapter_disabled:
                config = ['Position 20 20', 'Fore ' + args.foreground,
                    'Back ' + args.background, 'ItemFore ' + args.foreground,
                    'ItemBack ' + args.background, 'Font ' + args.font,
                    'InputFont ' + args.font, 'Line left', 'Text "Query"',
                    'Input query 16 "seed"', 'Line left',
                    'Button continue "Apply" F12',
                    'Command Nop a11y-activated']
                evidence['disabled_config'] = {'controls': ['label', 'input',
                    'button'], 'expected_objects_if_enabled': 5}
            if args.queued_timeout:
                # Leave time for actual registry export, then use the existing
                # live lease renewal to arm one tick after the server grab.
                config.extend(['Line left',
                    'Timeout 300 "Nop a11y-timer-fired" "Remaining %%"'])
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

                if args.export_over_limit or args.adapter_disabled:
                    reason = ('adapter-disabled' if args.adapter_disabled
                              else '257-object export refused')
                    absence = []
                    deadline = time.monotonic() + 3
                    while time.monotonic() < deadline:
                        pump()
                        found = application()
                        absence.append({'monotonic': time.monotonic(),
                                        'application_present': found is not None})
                        assert found is None, reason + ': unexpected export'
                        assert process.poll() is None
                        time.sleep(0.05)
                    evidence['absence_observation'] = {
                        'reason': reason, 'duration_seconds': 3,
                        'interpretation': ('disabled-adapter qualification'
                            if args.adapter_disabled else
                            'expected source-guard capacity decline; absence '
                            'requires same-ELF exact-cap positive control'),
                        'expected_objects_if_enabled': (5 if args.adapter_disabled
                            else evidence['row_config']['expected_objects']),
                        'samples': absence}
                    event = Event()
                    event.key.type, event.key.display = 2, connection
                    event.key.window, event.key.root = shown, root
                    event.key.same_screen = 1
                    event.key.keycode = x.XKeysymToKeycode(connection, 0xffc9)
                    assert x.XSendEvent(connection, shown, 0, 1, C.byref(event))
                    x.XSync(connection, 0)
                    receive(lambda: 'Nop a11y-activated' in commands)
                    assert commands.count('Nop a11y-activated') == 1
                    evidence['commands'] = list(commands)
                    evidence['checks'].extend(['enabled assistive service',
                        reason + ': no Form application or partial export over 3s',
                        'native keyboard command remains usable'])
                    evidence['status'] = 'passed'
                    return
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
                if args.large_collection:
                    evidence['profile'] = 'large-collection'
                    listing = next(c for c in controls if c.get_role() == Atspi.Role.LIST)
                    assert listing.get_name() == 'Files'
                    assert listing.get_child_count() == 4096
                    address_reply = session.call_sync('org.a11y.Bus',
                        '/org/a11y/bus', 'org.a11y.Bus', 'GetAddress', None, None,
                        Gio.DBusCallFlags.NO_AUTO_START, 1000, None)
                    caller = Gio.DBusConnection.new_for_address_sync(address_reply.unpack()[0],
                        Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT |
                        Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION, None, None)
                    result = {'count': 4096, 'paths': [], 'names_sha256': None,
                        'bulk_error': None, 'stale_errors': [], 'event_indices': {}}
                    evidence['large_collection'] = result
                    def raw(path, interface, member, arguments=None):
                        return caller.call_sync(listing.app.bus_name, path,
                            interface, member, arguments, None,
                            Gio.DBusCallFlags.NO_AUTO_START, 3000, None).unpack()
                    try:
                        try:
                            raw(listing.path, 'org.a11y.atspi.Accessible', 'GetChildren')
                        except GLib.Error as error:
                            result['bulk_error'] = Gio.DBusError.get_remote_error(error)
                            assert result['bulk_error'] == 'org.freedesktop.DBus.Error.NotSupported'
                        else:
                            raise AssertionError('oversized bulk reply was not explicitly refused')
                        names = hashlib.sha256()
                        for index in range(4096):
                            child = listing.get_child_at_index(index)
                            assert child is not None
                            name = child.get_name()
                            assert name == 'Entry %04d' % index, (index, name)
                            assert child.get_index_in_parent() == index
                            assert child.get_role() == Atspi.Role.LIST_ITEM
                            result['paths'].append(child.path)
                            names.update(name.encode() + b'\0')
                            if index % 64 == 0:
                                pump()
                        assert len(set(result['paths'])) == 4096
                        result['names_sha256'] = names.hexdigest()
                        # Normal consecutive actions must retain current authority,
                        # independently of any deliberately overloaded profile.
                        assert Atspi.Selection.select_child(listing, 0)
                        last = listing.get_child_at_index(4095)
                        assert Atspi.Component.grab_focus(last)
                        assert Atspi.Selection.select_child(listing, 4095)
                        assert Atspi.Selection.is_child_selected(listing, 0)
                        assert Atspi.Selection.is_child_selected(listing, 4095)
                        result['normal_consecutive_actions'] = 'passed'
                        def update(text):
                            os.write(producer, packet(1 << 18, (0, 0, 0), '*FormAtspi' + text))
                        # Observe the complete replacement, not a partially
                        # populated tree. Original IDs must retire immediately.
                        update('ListBegin picks 1 2')
                        for index in range(4096):
                            update('ListEntry picks 2 0 "New %04d" file' % index)
                        update('ListCommit picks 2')
                        original = set(result['paths'])
                        def replacement_visible():
                            reference = raw(listing.path, 'org.a11y.atspi.Accessible',
                                'GetChildAtIndex', GLib.Variant('(i)', (0,)))[0]
                            if reference[1] in original:
                                return None
                            return reference
                        reference = wait_for_predicate('complete replacement query tree',
                            replacement_visible, time.monotonic() + 10, process=process)
                        result['replacement_first'] = reference
                        for old_path in (result['paths'][0], result['paths'][-1]):
                            try:
                                raw(old_path, 'org.a11y.atspi.Component', 'GrabFocus')
                            except GLib.Error as error:
                                name = Gio.DBusError.get_remote_error(error)
                                result['stale_errors'].append(name)
                                assert name == 'org.freedesktop.DBus.Error.UnknownObject'
                            else:
                                raise AssertionError('stale row action still exported')
                        def complete_events():
                            pump()
                            for operation in ('remove', 'add'):
                                result['event_indices'][operation] = [e['detail1'] for e in events
                                    if e['source_path'] == listing.path and
                                    e['type'] == 'object:children-changed:' + operation]
                            return all(len(v) >= 4096 for v in result['event_indices'].values())
                        wait_for_predicate('ordered complete replacement events', complete_events,
                            time.monotonic() + 30, process=process)
                        assert result['event_indices']['remove'] == list(range(4095, -1, -1))
                        assert result['event_indices']['add'] == list(range(4096))
                        # The bounded bulk error and replacement do not disconnect
                        # ordinary methods or native command servicing.
                        assert raw(listing.path, 'org.a11y.atspi.Accessible', 'GetChildAtIndex',
                            GLib.Variant('(i)', (4095,)))[0][1] not in original
                        event = Event()
                        event.key.type, event.key.display = 2, connection
                        event.key.window, event.key.root = shown, root
                        event.key.same_screen = 1
                        event.key.keycode = x.XKeysymToKeycode(connection, 0xffc9)
                        assert x.XSendEvent(connection, shown, 0, 1, C.byref(event))
                        x.XSync(connection, 0)
                        receive(lambda: 'Nop a11y-activated' in commands)
                        evidence['checks'].extend(['complete4096 indexed names/roles/indices',
                            'typed bounded bulk refusal without disconnect',
                            'normal consecutive select/focus actions',
                            'complete replacement with immediate stale-action refusal',
                            'descending removals/ascending additions',
                            'native command remains usable'])
                        evidence['status'] = 'passed'
                    finally:
                        caller.close_sync(None)
                    return
                if args.scroll_pointer:
                    evidence['profile'] = 'scrolled-pointer'
                    xt = C.CDLL(ctypes.util.find_library('Xtst'))
                    xt.XTestFakeKeyEvent.argtypes = [P, C.c_uint, C.c_int, W]
                    xt.XTestFakeKeyEvent.restype = C.c_int
                    xt.XTestFakeMotionEvent.argtypes = [P, C.c_int, C.c_int, C.c_int, W]
                    xt.XTestFakeMotionEvent.restype = C.c_int
                    xt.XTestFakeButtonEvent.argtypes = [P, C.c_uint, C.c_int, W]
                    xt.XTestFakeButtonEvent.restype = C.c_int
                    def key(symbol):
                        code = x.XKeysymToKeycode(connection, symbol)
                        assert code
                        for down in (1, 0):
                            assert xt.XTestFakeKeyEvent(connection, code, down, 0)
                        x.XSync(connection, 0)
                    def barrier():
                        before = commands.count('Nop a11y-activated')
                        key(0xffc9)
                        receive(lambda: commands.count('Nop a11y-activated') > before)
                    assert Atspi.Component.grab_focus(field)
                    key(0xff57)
                    barrier()
                    pump()
                    assert Atspi.Text.get_caret_offset(field) == 80
                    assert Atspi.Text.get_text(field, 0, -1) == pointer_text
                    rect = Atspi.Component.get_extents(field, Atspi.CoordType.SCREEN)
                    result = {'original_hex': pointer_text.encode().hex(),
                        'end_caret': 80, 'bounds': [rect.x, rect.y, rect.width, rect.height],
                        'pointer_column': 10}
                    evidence['scrolled_pointer'] = result
                    assert rect.width < 160
                    if args.capture:
                        capture = subprocess.run([str(args.capture.resolve()),
                            str(args.artifacts_dir.resolve() / 'scrolled-before-click')],
                            env=environment, capture_output=True, text=True, timeout=10)
                        assert capture.returncode == 0, capture.stderr
                        result['capture'] = capture.stdout.strip()
                    assert xt.XTestFakeMotionEvent(connection, 0, rect.x + 10,
                                                  rect.y + rect.height // 2, 0)
                    for down in (1, 0):
                        assert xt.XTestFakeButtonEvent(connection, 1, down, 0)
                    x.XSync(connection, 0)
                    barrier()
                    pump()
                    caret = Atspi.Text.get_caret_offset(field)
                    result['clicked_caret'] = caret
                    # An eight-column ASCII field showing its end cannot place
                    # a near-left click back in the first64 characters.
                    assert 64 <= caret < 80, result
                    key(ord('x'))
                    barrier()
                    result['edited_hex'] = Atspi.Text.get_text(field, 0, -1).encode().hex()
                    assert Atspi.Text.get_text(field, 0, -1) == pointer_text[:caret] + 'x' + pointer_text[caret:]
                    evidence['checks'].extend(['End scrolls long native field',
                        'pointer insertion preserves the already painted viewport'])
                    evidence['status'] = 'passed'
                    return
                if args.choice_keyboard:
                    evidence['profile'] = 'choice-keyboard'
                    xt = C.CDLL(ctypes.util.find_library('Xtst'))
                    xt.XTestFakeKeyEvent.argtypes = [P, C.c_uint, C.c_int, W]
                    xt.XTestFakeKeyEvent.restype = C.c_int
                    choices = {c.get_name(): c for c in controls if c.get_role() in
                               (Atspi.Role.RADIO_BUTTON, Atspi.Role.CHECK_BOX)}
                    inputs = {c.get_name(): c for c in controls if
                              c.get_role() == Atspi.Role.TEXT}
                    result = {'samples': [], 'paths': {n: c.path for n, c in choices.items()}}
                    evidence['choice_keyboard'] = result
                    assert set(choices) == {'Red', 'Blue', 'Enabled'}
                    assert set(inputs) == {'Query', 'Tail'}

                    def key(symbol, shifted=False):
                        codes = [x.XKeysymToKeycode(connection, symbol)]
                        if shifted:
                            codes.insert(0, x.XKeysymToKeycode(connection, 0xffe1))
                        assert all(codes)
                        for code in codes:
                            assert xt.XTestFakeKeyEvent(connection, code, 1, 0)
                        for code in reversed(codes):
                            assert xt.XTestFakeKeyEvent(connection, code, 0, 0)
                        x.XSync(connection, 0)

                    def barrier():
                        before = sum(c == 'Nop a11y-activated' for c in commands)
                        key(0xffc9)
                        receive(lambda: sum(c == 'Nop a11y-activated' for c in commands) > before)

                    def focus(name):
                        node = choices.get(name, inputs.get(name))
                        def has_focus():
                            pump()
                            return node.get_state_set().contains(Atspi.StateType.FOCUSED)
                        result['samples'].append({'expected_focus': name,
                            'before_wait': bool(has_focus()),
                            'input': Atspi.Text.get_text(inputs['Query'], 0, -1)})
                        wait_for_predicate('native focus on ' + name, has_focus,
                            time.monotonic() + 3, process=process)
                        assert Atspi.Text.get_text(inputs['Query'], 0, -1) == 'seed'
                        assert Atspi.Text.get_text(inputs['Tail'], 0, -1) == 'tail'

                    assert Atspi.Component.grab_focus(inputs['Query'])
                    focus('Query')
                    for name in ['Red', 'Blue', 'Enabled', 'Tail', 'Query']:
                        key(0xff09)
                        barrier()
                        focus(name)
                        if name in ('Blue', 'Enabled'):
                            key(0x20)
                            barrier()
                            pump()
                            assert choices[name].get_state_set().contains(Atspi.StateType.CHECKED)
                            if name == 'Blue':
                                assert not choices['Red'].get_state_set().contains(Atspi.StateType.CHECKED)
                    for name in ['Tail', 'Enabled', 'Blue', 'Red', 'Query']:
                        key(0xff09, True)
                        barrier()
                        focus(name)
                    assert Atspi.Component.grab_focus(choices['Enabled'])
                    focus('Enabled')
                    key(0x20)
                    barrier()
                    pump()
                    assert not choices['Enabled'].get_state_set().contains(Atspi.StateType.CHECKED)
                    if args.capture:
                        capture = subprocess.run([str(args.capture.resolve()),
                            str(args.artifacts_dir.resolve() / 'choice-keyboard')],
                            env=environment, capture_output=True, text=True, timeout=10)
                        assert capture.returncode == 0, capture.stderr
                        result['capture'] = capture.stdout.strip()
                    evidence['checks'].extend(['native forward/reverse Input/Choice traversal',
                        'radio and checkbox Space activation without text edits',
                        'assistive focus joins native Choice activation'])
                    evidence['status'] = 'passed'
                    return
                if args.graphemes:
                    xt = C.CDLL(ctypes.util.find_library('Xtst'))
                    xt.XTestFakeKeyEvent.argtypes = [P, C.c_uint, C.c_int, W]
                    xt.XTestFakeKeyEvent.restype = C.c_int
                    xt.XTestFakeMotionEvent.argtypes = [P, C.c_int, C.c_int,
                                                       C.c_int, W]
                    xt.XTestFakeMotionEvent.restype = C.c_int
                    xt.XTestFakeButtonEvent.argtypes = [P, C.c_uint, C.c_int, W]
                    xt.XTestFakeButtonEvent.restype = C.c_int
                    locked = next(c for c in controls if
                        c.get_role() == Atspi.Role.TEXT and c.get_name() == 'Read only')
                    assert field.get_name() == 'Query'
                    paths = [field.path, locked.path]
                    result = {'index_units': 'Unicode code points',
                        'grapheme_scalar_boundaries': [0, 2, 5, 7, 8],
                        'paths': paths, 'samples': [], 'refusals': [],
                        'pointer_samples': []}
                    evidence['graphemes'] = result

                    def key(symbol):
                        code = x.XKeysymToKeycode(connection, symbol)
                        assert code
                        for down in (1, 0):
                            assert xt.XTestFakeKeyEvent(connection, code, down, 0)
                        x.XSync(connection, 0)

                    def fresh_caret(node, offset):
                        def matches():
                            pump()
                            return Atspi.Text.get_caret_offset(node) == offset
                        wait_for_predicate('grapheme caret ' + str(offset), matches,
                            time.monotonic() + 3, process=process)

                    def set_caret(offset):
                        assert Atspi.Component.grab_focus(field)
                        value = Atspi.Text.set_caret_offset(field, offset)
                        assert type(value) is bool and value is True
                        fresh_caret(field, offset)

                    def native(label, text=UNICODE_TEXT, caret=None):
                        prefix = 'Nop grapheme-values '
                        before = sum(c.startswith(prefix) for c in commands)
                        key(0xffc9)  # F12: independent Form value substitution.
                        receive(lambda: sum(c.startswith(prefix) for c in commands)
                                > before)
                        raw = [c for c in commands if c.startswith(prefix)][-1]
                        values = [base64.urlsafe_b64decode(v[1:] + '===').decode()
                                  for v in raw[len(prefix):].split()]
                        value = {'label': label, 'native_command': raw,
                            'expected_hex': text.encode().hex(),
                            'actual_hex': values[0].encode().hex(),
                            'readonly_hex': values[1].encode().hex()}
                        result['samples'].append(value)
                        assert values == [text, UNICODE_TEXT], value
                        assert Atspi.Text.get_text(field, 0, -1) == text
                        assert Atspi.Text.get_character_count(field) == len(text)
                        if caret is not None:
                            fresh_caret(field, caret)
                            value['caret'] = Atspi.Text.get_caret_offset(field)
                        assert [field.path, locked.path] == paths

                    def reset():
                        key(0xffc7)  # F10 restores original bytes and first input.
                        native('reset', caret=0)

                    def refused(label, operation):
                        value = operation()
                        result['refusals'].append({'label': label,
                            'value': value, 'type': type(value).__name__})
                        assert type(value) is bool and value is False, label

                    if args.grapheme_regressions_only:
                        targets = {c.get_name(): c for c in controls
                                   if c.get_role() == Atspi.Role.TEXT}
                        paste_target = targets['Paste target']
                        merge_target = targets['Merge target']
                        regressions = {'samples': [], 'placement_samples': [],
                            'paste_bytes_hex': '\u200dx'.encode().hex()}
                        evidence['grapheme_regressions'] = regressions

                        def regression_values(label, expected_paste,
                                              expected_merge, node, caret):
                            prefix = 'Nop grapheme-regressions '
                            before = sum(c.startswith(prefix) for c in commands)
                            key(0xffc6)  # F9: independent native field values.
                            receive(lambda: sum(c.startswith(prefix) for c in commands)
                                    > before)
                            raw = [c for c in commands if c.startswith(prefix)][-1]
                            values = [base64.urlsafe_b64decode(v[1:] + '===').decode()
                                      for v in raw[len(prefix):].split()]
                            sample = {'label': label, 'native_command': raw,
                                'expected_hex': [s.encode().hex() for s in
                                    (expected_paste, expected_merge)],
                                'actual_hex': [s.encode().hex() for s in values]}
                            regressions['samples'].append(sample)
                            assert values == [expected_paste, expected_merge], sample
                            assert Atspi.Text.get_text(paste_target, 0, -1) == expected_paste
                            assert Atspi.Text.get_text(merge_target, 0, -1) == expected_merge
                            fresh_caret(node, caret)
                            sample['caret'] = Atspi.Text.get_caret_offset(node)

                        def pointer(column, button):
                            assert xt.XTestFakeMotionEvent(connection, 0,
                                rectangle.x + column,
                                rectangle.y + rectangle.height // 2, 0)
                            for down in (1, 0):
                                assert xt.XTestFakeButtonEvent(connection, button, down, 0)
                            x.XSync(connection, 0)

                        # Middle-click first hit-tests the pointer. Discover a
                        # real pixel yielding scalar1 rather than assuming emoji
                        # advance or bypassing the native paste request path.
                        assert Atspi.Component.grab_focus(paste_target)
                        rectangle = Atspi.Component.get_extents(paste_target,
                                                               Atspi.CoordType.SCREEN)
                        insertion_column = None
                        for column in range(1, rectangle.width - 1):
                            pointer(column, 1)
                            native('paste pointer barrier')
                            caret = Atspi.Text.get_caret_offset(paste_target)
                            regressions['placement_samples'].append(
                                {'column': column, 'caret': caret})
                            if caret == 1:
                                insertion_column = column
                                break
                        assert insertion_column is not None, regressions
                        regressions['paste_pointer_column'] = insertion_column
                        x.XStoreBuffer.argtypes = [P, C.c_char_p, C.c_int, C.c_int]
                        x.XStoreBuffer.restype = C.c_int
                        payload = '\u200dx'.encode()
                        x.XStoreBuffer(connection, payload, len(payload), 0)
                        x.XSync(connection, 0)
                        assert Atspi.Text.set_caret_offset(paste_target, 1)
                        fresh_caret(paste_target, 1)
                        pointer(insertion_column, 2)
                        regression_values('contiguous ZWJ+x cut-buffer paste',
                            '👩\u200dx💻', '🇦x🇧', paste_target, 3)

                        for symbol, offset in ((0xffff, 1), (0xff08, 2)):
                            reset()
                            assert Atspi.Component.grab_focus(merge_target)
                            assert Atspi.Text.set_caret_offset(merge_target, offset)
                            fresh_caret(merge_target, offset)
                            key(symbol)
                            regression_values('RI merge deletion ' + str(symbol),
                                '👩💻', '🇦🇧', merge_target, 2)
                        evidence['checks'].extend([
                            'contiguous multi-scalar cut-buffer paste preserves byte order',
                            'Delete and Backspace merge RI neighbors with boundary caret'])
                        evidence['status'] = 'passed'
                        return

                    assert Atspi.Component.grab_focus(field)
                    native('initial', caret=0)
                    for offset in range(9):
                        set_caret(offset)
                        native('scalar caret ' + str(offset), caret=offset)
                    for offset in (-1, 9):
                        refused('invalid scalar caret ' + str(offset), lambda:
                            Atspi.Text.set_caret_offset(field, offset))
                    for offset, left, right in ((1, 0, 2), (3, 2, 5),
                                                 (4, 2, 5), (6, 5, 7)):
                        for symbol, wanted in ((0xff51, left), (0xff53, right)):
                            set_caret(offset)
                            key(symbol)
                            native(f'interior {offset} movement {symbol:x}',
                                   caret=wanted)
                    for offset, begin, end in ((1, 0, 2), (3, 2, 5), (6, 5, 7)):
                        wanted = UNICODE_TEXT[:begin] + UNICODE_TEXT[end:]
                        for symbol in (0xff08, 0xffff):
                            reset()
                            set_caret(offset)
                            key(symbol)
                            native(f'interior {offset} deletion {symbol:x}',
                                   wanted, begin)
                    for offset, end in ((1, 2), (3, 5), (6, 7)):
                        reset()
                        set_caret(offset)
                        key(ord('x'))
                        native('interior insertion after cluster ' + str(offset),
                            UNICODE_TEXT[:end] + 'x' + UNICODE_TEXT[end:], end + 1)
                    reset()
                    set_caret(2)
                    key(ord('x'))
                    native('boundary ASCII insertion',
                           UNICODE_TEXT[:2] + 'x' + UNICODE_TEXT[2:], 3)
                    key(0xff08)
                    native('delete inserted ASCII without splitting neighbor',
                           caret=2)
                    assert Atspi.Component.grab_focus(locked)
                    assert Atspi.Text.set_caret_offset(locked, 3)
                    fresh_caret(locked, 3)
                    assert not locked.get_state_set().contains(Atspi.StateType.EDITABLE)
                    for symbol in (ord('x'), 0xff08, 0xffff):
                        key(symbol)
                        native('readonly refuses native ' + str(symbol))
                        assert Atspi.Text.get_text(locked, 0, -1) == UNICODE_TEXT
                    reset()
                    assert Atspi.Component.grab_focus(field)
                    rect = Atspi.Component.get_extents(field, Atspi.CoordType.SCREEN)
                    # Real pointer placement must never expose an interior native
                    # caret. Sample across the actual input pixels; no glyph or
                    # equal-width assumption supplies the expected boundary.
                    for column in sorted({1, rect.width // 8, rect.width // 4,
                                          rect.width // 2, rect.width - 2}):
                        assert xt.XTestFakeMotionEvent(connection, 0,
                            rect.x + column, rect.y + rect.height // 2, 0)
                        for down in (1, 0):
                            assert xt.XTestFakeButtonEvent(connection, 1, down, 0)
                        x.XSync(connection, 0)
                        native('pointer placement ' + str(column))
                        caret = Atspi.Text.get_caret_offset(field)
                        result['pointer_samples'].append({'column': column,
                            'caret': caret, 'bounds': [rect.x, rect.y,
                                                       rect.width, rect.height]})
                        assert caret in result['grapheme_scalar_boundaries']
                    if args.capture:
                        capture = subprocess.run([str(args.capture.resolve()),
                            str(args.artifacts_dir.resolve() / 'grapheme-editing')],
                            env=environment, capture_output=True, text=True, timeout=10)
                        assert capture.returncode == 0, capture.stderr
                        result['capture'] = capture.stdout.strip()
                    os.write(producer, packet(1 << 18, (0, 0, 0), '*FormAtspiUnMap'))
                    wait_for_predicate('hidden grapheme Form', lambda:
                        x.XGetWindowAttributes(connection, shown, C.byref(attributes))
                        and attributes.map_state == 0, time.monotonic() + 3,
                        process=process)
                    refused('hidden focus', lambda: Atspi.Component.grab_focus(field))
                    refused('hidden scalar caret', lambda:
                            Atspi.Text.set_caret_offset(field, 3))
                    assert Atspi.Text.get_text(field, 0, -1) == UNICODE_TEXT
                    os.write(producer, packet(1 << 18, (0, 0, 0), '*FormAtspiMap'))
                    wait_for_predicate('remapped grapheme focus', lambda:
                        Atspi.Component.grab_focus(field), time.monotonic() + 3,
                        process=process)
                    set_caret(3)
                    key(0xff53)
                    native('remapped interior movement', caret=5)
                    evidence['checks'].extend(['all code-point caret offsets unchanged',
                        'interior-cluster native movement and deletion',
                        'interior insertion follows enclosing cluster',
                        'boundary insertion preserves neighboring clusters',
                        'readonly native edit refusal',
                        'actual pointer carets remain on cluster boundaries',
                        'typed-False invalid/hidden refusals and remap recovery'])
                    evidence['status'] = 'passed'
                    return
                if args.export_limit:
                    pending, visited, roles = [app], [], []
                    while pending:
                        node = pending.pop(0)
                        identity = [node.app.bus_name, node.path]
                        assert identity not in visited, identity
                        visited.append(identity)
                        roles.append(str(node.get_role()))
                        assert len(visited) <= evidence['row_config']['expected_objects']
                        pending += [node.get_child_at_index(i)
                                    for i in range(node.get_child_count())]
                        assert all(n is not None for n in pending)
                    assert len(visited) == evidence['row_config']['expected_objects']
                    assert len(visited) == 4352
                    listing = next(c for c in controls
                                   if c.get_role() == Atspi.Role.LIST)
                    assert listing.get_child_count() == 4096
                    last = listing.get_child_at_index(4095)
                    assert last.get_name() == labels[4095]
                    assert last.get_role() == Atspi.Role.LIST_ITEM
                    assert Atspi.Selection.select_child(listing, 4095)
                    assert Atspi.Selection.is_child_selected(listing, 4095)
                    assert Atspi.Selection.get_n_selected_children(listing) == 1
                    assert Atspi.Selection.get_selected_child(listing, 0).path == last.path
                    evidence['exact_limit'] = {'objects': visited, 'roles': roles,
                        'last_row_name': last.get_name(), 'last_row_path': last.path}
                    evidence['checks'].extend(['exact 256-object tree complete',
                        'all 250 list children present including final UTF-8 label',
                        'selection remains usable at exact cap'])
                    evidence['status'] = 'passed'
                    return
                if args.row_boundaries:
                    listing = next(c for c in controls
                                   if c.get_role() == Atspi.Role.LIST)
                    assert listing.get_child_count() == 6
                    row_nodes = [listing.get_child_at_index(i) for i in range(6)]
                    assert [r.get_name() for r in row_nodes] == labels
                    assert all(r.get_role() == Atspi.Role.LIST_ITEM
                               for r in row_nodes)
                    ids = [r.path for r in row_nodes]
                    result = {'list_path': listing.path, 'row_paths': ids,
                              'bus_name': listing.app.bus_name, 'samples': [],
                              'native_status': [], 'scale_status': []}
                    evidence['row_boundaries'] = result
                    serial = 0

                    def update(line):
                        os.write(producer, packet(1 << 18, (0, 0, 0),
                                                 '*FormAtspi' + line))

                    def rectangle(node):
                        rect = Atspi.Component.get_extents(node,
                                                          Atspi.CoordType.SCREEN)
                        return [rect.x, rect.y, rect.width, rect.height]

                    def native(label, focus, selected):
                        nonlocal serial
                        serial += 1
                        token = f'rowbound{serial}'
                        update('ListWatchStatus picks boundary-watch ' + token)
                        prefix = 'Echo FVWM_FORM_LIST ' + token + ' '
                        receive(lambda: any(c.startswith(prefix) for c in commands))
                        raw = next(c for c in commands if c.startswith(prefix))
                        parts = raw.removeprefix('Echo ').split()
                        assert len(parts) == 6 and parts[2:5] == ['1', '0', '0']
                        data = base64.urlsafe_b64decode(parts[5][1:] + '===')
                        assert len(data) == 7 and int.from_bytes(data[:4], 'big') == 1
                        value = {'label': label, 'raw': raw, 'hex': data.hex(),
                            'focus': int.from_bytes(data[4:6], 'big'),
                            'selected': [i for i in range(6) if data[6] & (1 << i)]}
                        result['native_status'].append(value)
                        assert data[6] & ~63 == 0
                        assert value['focus'] == focus and value['selected'] == selected
                        return value

                    def sample(label, expected_visible, focus, selected,
                               row_focused=True):
                        def ready():
                            pump()
                            showing = [i for i, row in enumerate(row_nodes)
                                if row.get_state_set().contains(
                                    Atspi.StateType.SHOWING)]
                            focused = [i for i, row in enumerate(row_nodes)
                                if row.get_state_set().contains(
                                    Atspi.StateType.FOCUSED)]
                            return (showing == expected_visible and focused ==
                                    ([focus] if row_focused else []))
                        wait_for_predicate('coherent row visibility ' + label,
                            ready, time.monotonic() + 3, process=process)
                        parent = rectangle(listing)
                        bounds = [rectangle(row) for row in row_nodes]
                        showing = []
                        for index, (row, rect) in enumerate(zip(row_nodes, bounds)):
                            assert row.path == ids[index]
                            assert row.get_state_set().contains(Atspi.StateType.VISIBLE)
                            assert row.get_state_set().contains(Atspi.StateType.SELECTABLE)
                            assert row.get_state_set().contains(
                                Atspi.StateType.SELECTED) == (index in selected)
                            if index not in expected_visible:
                                assert rect == [-1, -1, 0, 0], (index, rect)
                                continue
                            showing.append(rect)
                            assert rect[2] > 0 and rect[3] > 0
                            assert rect[0] >= parent[0] and rect[1] >= parent[1]
                            assert rect[0] + rect[2] <= parent[0] + parent[2]
                            assert rect[1] + rect[3] <= parent[1] + parent[3]
                        assert len({r[0] for r in showing}) == 2, showing
                        assert len({r[1] for r in showing}) == 2, showing
                        ordered = sorted(showing, key=lambda r: (r[1], r[0]))
                        for a, b in ((ordered[0], ordered[1]),
                                     (ordered[2], ordered[3])):
                            assert a[0] + a[2] <= b[0]
                        assert max(r[1] + r[3] for r in ordered[:2]) <= ordered[2][1]
                        value = {'label': label, 'container': parent,
                            'bounds': bounds, 'visible_indices': expected_visible,
                            'focused_indices': [i for i, row in enumerate(row_nodes)
                                if row.get_state_set().contains(
                                    Atspi.StateType.FOCUSED)],
                            'native': native(label, focus, selected)}
                        result['samples'].append(value)
                        return value

                    initial = sample('initial', [0, 1, 2, 3], 0, [],
                                     row_focused=False)
                    def native_rectangle(window):
                        attr = WindowAttributes()
                        assert x.XGetWindowAttributes(connection, window, C.byref(attr))
                        px, py, child = C.c_int(), C.c_int(), W()
                        assert x.XTranslateCoordinates(connection, window, root,
                            0, 0, C.byref(px), C.byref(py), C.byref(child))
                        return [px.value, py.value, attr.width, attr.height]
                    matches = [w for w in children(shown)
                               if native_rectangle(w) == initial['container']]
                    assert len(matches) == 1, matches
                    native_list = matches[0]
                    base_frame_size = native_rectangle(shown)[2:]
                    result['native_list_window'] = native_list
                    assert Atspi.Component.grab_focus(row_nodes[5])
                    sample('offscreen focus reveals', [2, 3, 4, 5], 5, [])
                    assert Atspi.Selection.select_child(listing, 5)
                    sample('revealed selection', [2, 3, 4, 5], 5, [5])
                    atom = x.XInternAtom(connection, b'FormAtspiRows', 0)
                    assert atom

                    def scale_status(epoch, quarters):
                        nonlocal serial
                        serial += 1
                        token = f'rowscale{serial}'
                        prefix = 'Echo FVWM_FORM_UI_SCALE ' + token + ' '
                        update('UIScaleStatus ' + token)
                        receive(lambda: any(c.startswith(prefix) for c in commands))
                        raw = next(c for c in commands if c.startswith(prefix))
                        parts = raw.removeprefix('Echo ').split()
                        assert len(parts) == 15, raw
                        result['scale_status'].append(raw)
                        return (parts[2] == '1' and parts[3] == 'ready' and
                            int(parts[4]) == int(parts[5]) == quarters and
                            parts[6] == parts[7] == f'{epoch:016x}' and
                            int(parts[8]) == int(parts[9]) == atom)

                    for epoch, quarters in ((1, 4), (2, 8), (3, 4)):
                        tag = f'{epoch:016x}'
                        for line in [f'MonitorUI 1 BEGIN {tag} 1 0',
                            f'MonitorUI 1 ROW {tag} 0 {atom} {quarters} 1 0 0 '
                            f'{screen_width} {screen_height} 466f726d4174737069526f7773',
                            f'MonitorUI 1 END {tag} 1']:
                            os.write(producer, packet(1 << 18, (0, 0, 0), line))
                        os.write(producer, packet(1 << 19))
                        wait_for_predicate('adopted list module scale', lambda:
                            scale_status(epoch, quarters), time.monotonic() + 5,
                            process=process)
                        # A client resize keeps comparable viewport capacity;
                        # module scale does not scale arbitrary X client pixels.
                        target = [v * quarters // 4 for v in base_frame_size]
                        assert x.XResizeWindow(connection, shown, *target)
                        x.XSync(connection, 0)
                        wait_for_predicate('fixture frame resize', lambda:
                            native_rectangle(shown)[2:] == target,
                            time.monotonic() + 3, process=process)
                        value = sample(f'scale-{epoch}-{quarters}',
                                       [2, 3, 4, 5], 5, [5])
                        assert [listing.get_child_at_index(i).path
                                for i in range(6)] == ids
                        assert native_list in children(shown)
                        wait_for_predicate('scaled native list pixels', lambda:
                            native_rectangle(native_list) == rectangle(listing),
                            time.monotonic() + 3, process=process)
                        value['native_rectangle'] = native_rectangle(native_list)
                        value['fixture_frame_size'] = target
                        if args.capture:
                            capture = subprocess.run([str(args.capture.resolve()),
                                str(args.artifacts_dir.resolve() /
                                    f'rows-scale-{epoch}-{quarters}')],
                                env=environment, capture_output=True, text=True,
                                timeout=10)
                            assert capture.returncode == 0, capture.stderr
                            value['capture'] = capture.stdout.strip()
                    scales = result['samples'][-3:]
                    assert scales[1]['container'][2] > scales[0]['container'][2]
                    assert scales[2]['container'][2:] == scales[0]['container'][2:]
                    result['commands'] = list(commands)
                    evidence['checks'].extend(['offscreen row states and zero bounds',
                        'row focus reveals without selecting',
                        'two-column visible cells inside actual native list pixels',
                        '100/200/100 module scale acknowledged',
                        'same generation row IDs/selection/focus preserved'])
                    evidence['status'] = 'passed'
                    return
                if args.list_selection:
                    listing = next(c for c in controls
                                   if c.get_role() == Atspi.Role.LIST)
                    result = {'list_path': listing.path,
                        'bus_name': listing.app.bus_name, 'samples': [],
                        'native_status': [], 'events': events}
                    evidence['list_selection'] = result
                    serial = 0

                    def update(line):
                        os.write(producer, packet(1 << 18, (0, 0, 0),
                                                 '*FormAtspi' + line))

                    def rows(names):
                        def observed():
                            pump()
                            count = listing.get_child_count()
                            result.setdefault('child_count_observations', []).append(
                                {'count': count, 'monotonic': time.monotonic()})
                            if count != len(names):
                                return None
                            values = [listing.get_child_at_index(i)
                                      for i in range(len(names))]
                            return values if (all(r is not None for r in values)
                                and [r.get_role() for r in values] == [
                                    Atspi.Role.LIST_ITEM] * len(names)
                                and [r.get_name() for r in values] == names) else None
                        return wait_for_predicate('current named accessible rows',
                            observed, time.monotonic() + 3, process=process)

                    def native(label, selected, generation=1):
                        nonlocal serial
                        serial += 1
                        token = f'a11y-list-{serial}'
                        update('ListWatchStatus picks a11y-list-watch ' + token)
                        prefix = 'Echo FVWM_FORM_LIST ' + token + ' '
                        receive(lambda: any(c.startswith(prefix)
                                            for c in commands))
                        raw = next(c for c in commands if c.startswith(prefix))
                        parts = raw.removeprefix('Echo ').split()
                        assert len(parts) == 6 and parts[5].startswith('x'), raw
                        packet_bytes = base64.urlsafe_b64decode(
                            parts[5][1:] + '===')
                        assert len(packet_bytes) == 7, packet_bytes
                        observed = [i for i in range(3)
                                    if packet_bytes[6] & (1 << i)]
                        state = {'label': label, 'raw': raw,
                            'packet_hex': packet_bytes.hex(),
                            'generation': int.from_bytes(packet_bytes[:4], 'big'),
                            'focus': int.from_bytes(packet_bytes[4:6], 'big'),
                            'selected': observed}
                        result['native_status'].append(state)
                        assert parts[2:5] == [str(generation), '0', '0'], raw
                        assert state['generation'] == generation
                        assert 0 <= state['focus'] < 3
                        assert packet_bytes[6] & ~7 == 0
                        assert observed == selected, (state, selected)
                        return state

                    initial = rows(['Alpha', 'Café', 'Third'])
                    original_paths = [r.path for r in initial]
                    result['original_paths'] = original_paths
                    container_rect = Atspi.Component.get_extents(listing,
                        Atspi.CoordType.SCREEN)
                    rectangles = []
                    for row in initial:
                        rect = Atspi.Component.get_extents(row,
                            Atspi.CoordType.SCREEN)
                        values = [rect.x, rect.y, rect.width, rect.height]
                        rectangles.append(values)
                        assert rect.width > 0 and rect.height > 0
                        assert rect.x >= container_rect.x
                        assert rect.y >= container_rect.y
                        assert rect.x + rect.width <= (
                            container_rect.x + container_rect.width)
                        assert rect.y + rect.height <= (
                            container_rect.y + container_rect.height)
                    assert all(a[1] + a[3] <= b[1] for a, b in
                               zip(rectangles, rectangles[1:]))
                    result['container_screen_rectangle'] = [container_rect.x,
                        container_rect.y, container_rect.width, container_rect.height]
                    result['row_screen_rectangles'] = rectangles

                    def selection(label, selected, generation=1, names=None):
                        current = rows(names or ['Alpha', 'Café', 'Third'])
                        def selection_count():
                            pump()
                            return Atspi.Selection.get_n_selected_children(
                                listing) == len(selected)
                        wait_for_predicate('selected count ' + label,
                            selection_count, time.monotonic() + 3, process=process)
                        count = len(selected)
                        chosen = [Atspi.Selection.get_selected_child(listing, i)
                                  for i in range(count)]
                        chosen_paths = [r.path for r in chosen]
                        assert chosen_paths == [current[i].path for i in selected]
                        for index, row in enumerate(current):
                            assert Atspi.Selection.is_child_selected(
                                listing, index) == (index in selected)
                            assert row.get_state_set().contains(
                                Atspi.StateType.SELECTED) == (index in selected)
                        result['samples'].append({'label': label,
                            'row_paths': [r.path for r in current],
                            'selected_paths': chosen_paths})
                        return native(label, selected, generation)

                    selection('initial', [0])
                    # Submit an ordered client batch without pumping callbacks.
                    # The selected-subset ordinal must see the prior mutation,
                    # even when both requests are handled in one service turn.
                    address_reply = session.call_sync('org.a11y.Bus',
                        '/org/a11y/bus', 'org.a11y.Bus', 'GetAddress', None, None,
                        Gio.DBusCallFlags.NO_AUTO_START, 1000, None)
                    queued_caller = Gio.DBusConnection.new_for_address_sync(
                        address_reply.unpack()[0],
                        Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT |
                        Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION, None, None)
                    queued_replies = []

                    def queued_complete(connection, reply, ordinal):
                        entry = {'ordinal': ordinal,
                                 'monotonic': time.monotonic()}
                        try:
                            entry['payload'] = connection.call_finish(reply).unpack()
                        except GLib.Error as error:
                            entry['error'] = str(error)
                        queued_replies.append(entry)

                    result['queued_selection'] = {
                        'initial_selected': [0], 'submitted': [],
                        'replies': queued_replies,
                        'ordering': 'same connection; all calls submitted before '
                            'callback pumping; server turn boundary not asserted'}
                    requests = [
                        ('org.a11y.atspi.Selection', 'SelectChild',
                         GLib.Variant('(i)', (2,))),
                        ('org.a11y.atspi.Selection', 'DeselectSelectedChild',
                         GLib.Variant('(i)', (1,))),
                        ('org.freedesktop.DBus.Properties', 'Get',
                         GLib.Variant('(ss)', ('org.a11y.atspi.Selection',
                                              'NSelectedChildren')))]
                    try:
                        for ordinal, (interface, method, arguments) in enumerate(
                                requests):
                            result['queued_selection']['submitted'].append({
                                'ordinal': ordinal, 'method': method,
                                'monotonic': time.monotonic()})
                            queued_caller.call(listing.app.bus_name, listing.path,
                                interface, method, arguments, None,
                                Gio.DBusCallFlags.NO_AUTO_START, 2000, None,
                                queued_complete, ordinal)
                        queued_caller.flush_sync(None)

                        def queued_finished():
                            pump()
                            return len(queued_replies) == len(requests)

                        wait_for_predicate('ordered selection/subset replies',
                            queued_finished, time.monotonic() + 3,
                            process=process)
                        ordered = sorted(queued_replies,
                                         key=lambda entry: entry['ordinal'])
                        assert all('error' not in entry for entry in ordered), ordered
                        for entry in ordered[:2]:
                            assert entry['payload'] == (True,), ordered
                            assert type(entry['payload'][0]) is bool, ordered
                        assert ordered[2]['payload'] == (1,), ordered
                        assert type(ordered[2]['payload'][0]) is int, ordered
                    finally:
                        queued_caller.close_sync(None)
                    selection('queued selected-subset uses current state', [0])
                    marker = commands.count('Echo FVWM_FORM_CHANGED a11y-list-watch')
                    assert Atspi.Selection.select_child(listing, 1)
                    receive(lambda: commands.count(
                        'Echo FVWM_FORM_CHANGED a11y-list-watch') > marker)
                    selection('select second', [0, 1])
                    assert Atspi.Selection.deselect_child(listing, 1)
                    selection('deselect child index one', [0])
                    assert Atspi.Selection.select_child(listing, 2)
                    selection('noncontiguous selection', [0, 2])
                    assert Atspi.Selection.deselect_selected_child(listing, 1)
                    selection('deselect selected ordinal one', [0])
                    assert Atspi.Selection.clear_selection(listing)
                    selection('clear', [])
                    assert Atspi.Selection.select_all(listing)
                    selection('all', [0, 1, 2])
                    for index in (-1, 3):
                        assert not Atspi.Selection.select_child(listing, index)
                        assert not Atspi.Selection.deselect_child(listing, index)
                        assert not Atspi.Selection.deselect_selected_child(
                            listing, index)
                        assert not Atspi.Selection.is_child_selected(listing, index)
                    selection('invalid indices unchanged', [0, 1, 2])
                    assert Atspi.Component.grab_focus(listing)
                    update('ListFocus picks 1 3')
                    state = selection('same-generation focus', [0, 1, 2])
                    assert state['focus'] == 2
                    wait_for_predicate('focused third accessible row', lambda:
                        rows(['Alpha', 'Café', 'Third'])[2].get_state_set().contains(
                            Atspi.StateType.FOCUSED), time.monotonic() + 3,
                        process=process)
                    assert [r.path for r in rows(['Alpha', 'Café', 'Third'])] == \
                        original_paths
                    if args.capture:
                        capture = subprocess.run([str(args.capture.resolve()),
                            str(args.artifacts_dir.resolve() / 'selected-list')],
                            env=environment, capture_output=True, text=True,
                            timeout=10)
                        assert capture.returncode == 0, capture.stderr
                        result['capture'] = capture.stdout.strip()
                    update('ListBegin picks 1 2')
                    for label in ('New Alpha', 'Nouveau Café', 'New Third'):
                        update('ListEntry picks 2 0 "' + label + '" file')
                    update('ListCommit picks 2')
                    native('replacement acknowledged', [], 2)
                    replacement_names = ['New Alpha', 'Nouveau Café', 'New Third']
                    replacement = rows(replacement_names)
                    new_paths = [r.path for r in replacement]
                    assert not set(original_paths) & set(new_paths)
                    result['replacement_paths'] = new_paths
                    selection('replacement', [], 2, replacement_names)
                    address_reply = session.call_sync('org.a11y.Bus',
                        '/org/a11y/bus', 'org.a11y.Bus', 'GetAddress', None, None,
                        Gio.DBusCallFlags.NO_AUTO_START, 1000, None)
                    caller = Gio.DBusConnection.new_for_address_sync(
                        address_reply.unpack()[0],
                        Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT |
                        Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION, None, None)
                    stale = []
                    try:
                        for old_path in original_paths:
                            for interface, method in (
                                ('Accessible', 'GetRole'), ('Component', 'GrabFocus')):
                                try:
                                    caller.call_sync(listing.app.bus_name, old_path,
                                        'org.a11y.atspi.' + interface, method, None,
                                        None, Gio.DBusCallFlags.NO_AUTO_START,
                                        1000, None)
                                except GLib.Error as error:
                                    stale.append({'path': old_path, 'method': method,
                                                  'error': str(error)})
                                else:
                                    raise AssertionError('retired row still exported')
                    finally:
                        caller.close_sync(None)
                    result['stale_raw_queries'] = stale
                    native('stale calls unchanged', [], 2)
                    update('UnMap')
                    wait_for_predicate('hidden list', lambda:
                        x.XGetWindowAttributes(connection, shown,
                            C.byref(attributes)) and attributes.map_state == 0,
                        time.monotonic() + 3, process=process)
                    assert not Atspi.Selection.select_child(listing, 0)
                    assert not Atspi.Selection.deselect_child(listing, 0)
                    assert not Atspi.Selection.clear_selection(listing)
                    assert not Atspi.Selection.select_all(listing)
                    assert not Atspi.Component.grab_focus(listing)
                    native('hidden unchanged', [], 2)
                    update('Map')
                    wait_for_predicate('remapped list', lambda:
                        Atspi.Component.grab_focus(listing),
                        time.monotonic() + 3, process=process)
                    assert Atspi.Selection.select_child(listing, 1)
                    selection('remap selection', [1], 2, replacement_names)
                    result['commands'] = list(commands)
                    pump()
                    assert any(e['type'].startswith('object:selection-changed')
                               for e in events), events
                    evidence['checks'].extend(['three named list-item rows',
                        'Selection queries and separate child/selected indices',
                        'queued mutation/subset/property ordering',
                        'native selection packets and interactive notification',
                        'same-generation row identity and focus',
                        'replacement retires row paths and raw stale queries',
                        'hidden mutation refusal and remap recovery'])
                    evidence['status'] = 'passed'
                    return
                if args.unicode_scale:
                    assert len(UNICODE_TEXT) == 8
                    assert len(UNICODE_TEXT.encode()) == 23
                    assert field.get_name() == 'Query'
                    field_path = field.path
                    field_bus = field.app.bus_name
                    scale_evidence = {'text_hex': UNICODE_TEXT.encode().hex(),
                        'code_points': [f'U+{ord(c):04X}' for c in UNICODE_TEXT],
                        'index_units': 'Unicode code points',
                        'scope': 'module-protocol scale adoption on Xvfb; '
                            'no core-producer, physical-scale or glyph claim',
                        'field_path': field_path, 'samples': [], 'status_queries': []}
                    evidence['unicode_scale'] = scale_evidence
                    serial = 0

                    def fresh_field():
                        current = [dialog.get_child_at_index(i)
                                   for i in range(dialog.get_child_count())]
                        value = next(c for c in current
                                     if c.get_role() == Atspi.Role.TEXT)
                        assert value.path == field_path
                        assert value.app.bus_name == field_bus
                        return value

                    def input_rectangle():
                        rect = Atspi.Component.get_extents(field,
                                                          Atspi.CoordType.SCREEN)
                        return [rect.x, rect.y, rect.width, rect.height]

                    def native_rectangle(window):
                        child_attributes = WindowAttributes()
                        assert x.XGetWindowAttributes(connection, window,
                                                       C.byref(child_attributes))
                        px, py, child = C.c_int(), C.c_int(), W()
                        assert x.XTranslateCoordinates(connection, window, root,
                            0, 0, C.byref(px), C.byref(py), C.byref(child))
                        return [px.value, py.value, child_attributes.width,
                                child_attributes.height]

                    original_rect = input_rectangle()
                    matches = [w for w in children(shown)
                               if native_rectangle(w) == original_rect]
                    assert len(matches) == 1, (matches, original_rect)
                    input_window = matches[0]
                    scale_evidence['input_window'] = input_window
                    assert Atspi.Component.grab_focus(field)

                    def focused():
                        pump()
                        return field.get_state_set().contains(Atspi.StateType.FOCUSED)

                    wait_for_predicate('Unicode input focus', focused,
                                       time.monotonic() + 3, process=process)

                    def unicode_sample(label, preserved_caret):
                        fresh_field()
                        text = Atspi.Text.get_text(field, 0, -1)
                        assert text == UNICODE_TEXT
                        assert Atspi.Text.get_character_count(field) == 8
                        assert Atspi.Text.get_caret_offset(field) == preserved_caret
                        sample = {'label': label, 'text_hex': text.encode().hex(),
                            'character_count': 8, 'field_path': field.path,
                            'scalar_slices': [], 'caret_offsets': []}
                        scale_evidence['samples'].append(sample)
                        for index, scalar in enumerate(UNICODE_TEXT):
                            value = Atspi.Text.get_text(field, index, index + 1)
                            sample['scalar_slices'].append(value.encode().hex())
                            assert value == scalar, (index, value, scalar)
                        for offset in range(9):
                            assert Atspi.Text.set_caret_offset(field, offset)

                            def caret_matches():
                                pump()
                                return Atspi.Text.get_caret_offset(field) == offset

                            wait_for_predicate(f'Unicode caret {offset}',
                                caret_matches, time.monotonic() + 3,
                                process=process)
                            sample['caret_offsets'].append(offset)
                        for offset in (-1, 9):
                            assert not Atspi.Text.set_caret_offset(field, offset)
                        assert Atspi.Text.get_caret_offset(field) == 8
                        assert focused()
                        return sample

                    monitor_name = 'FormAtspiScale'
                    monitor_atom = x.XInternAtom(connection, monitor_name.encode(), 0)
                    assert monitor_atom

                    def scale_status():
                        nonlocal serial
                        serial += 1
                        token = f'a11yscale{serial}'
                        prefix = 'Echo FVWM_FORM_UI_SCALE ' + token + ' '
                        os.write(producer, packet(1 << 18, (0, 0, 0),
                            '*FormAtspiUIScaleStatus ' + token))
                        receive(lambda: any(c.startswith(prefix) for c in commands),
                                timeout=3)
                        raw = next(c for c in commands if c.startswith(prefix))
                        parts = raw.removeprefix('Echo ').split()
                        assert len(parts) == 15, raw
                        value = {'raw': raw, 'enabled': int(parts[2]),
                            'state': parts[3], 'quarters': int(parts[4]),
                            'desired_quarters': int(parts[5]), 'epoch': parts[6],
                            'desired_epoch': parts[7], 'atom': int(parts[8]),
                            'desired_atom': int(parts[9]), 'generation': int(parts[10])}
                        scale_evidence['status_queries'].append(value)
                        assert value['state'] not in ('unsupported', 'refused'), value
                        return value

                    for epoch, quarters in ((1, 4), (2, 8), (3, 4)):
                        epoch_text = f'{epoch:016x}'
                        rows = [f'MonitorUI 1 BEGIN {epoch_text} 1 0',
                            f'MonitorUI 1 ROW {epoch_text} 0 {monitor_atom} '
                            f'{quarters} 1 0 0 1000 700 {monitor_name.encode().hex()}',
                            f'MonitorUI 1 END {epoch_text} 1']
                        for row in rows:
                            os.write(producer, packet(1 << 18, (0, 0, 0), row))
                        os.write(producer, packet(1 << 19))

                        def adopted():
                            value = scale_status()
                            return value if (value['enabled'] == 1 and
                                value['state'] == 'ready' and
                                value['quarters'] == value['desired_quarters'] == quarters and
                                value['epoch'] == value['desired_epoch'] == epoch_text and
                                value['atom'] == value['desired_atom'] == monitor_atom) else None

                        adopted_status = wait_for_predicate('adopted module scale',
                            adopted, time.monotonic() + 5, process=process)
                        assert input_window in children(shown)

                        def coherent_rectangle():
                            pump()
                            actual = native_rectangle(input_window)
                            return actual if input_rectangle() == actual else None

                        actual = wait_for_predicate('scaled AT-SPI pixel rectangle',
                            coherent_rectangle, time.monotonic() + 3,
                            process=process)
                        sample = unicode_sample(f'epoch-{epoch}', 0 if epoch == 1 else 8)
                        sample.update({'adopted_status': adopted_status,
                                       'actual_input_rectangle': actual})
                        if args.capture:
                            destination = args.artifacts_dir.resolve() / f'scale-{epoch}-{quarters}'
                            capture = subprocess.run([str(args.capture.resolve()),
                                str(destination)], env=environment,
                                capture_output=True, text=True, timeout=10)
                            assert capture.returncode == 0, capture.stderr
                            sample['capture'] = capture.stdout.strip()
                    samples = scale_evidence['samples']
                    first_size = samples[0]['actual_input_rectangle'][2:]
                    second_size = samples[1]['actual_input_rectangle'][2:]
                    assert all(after > before for before, after in
                               zip(first_size, second_size)), samples
                    assert samples[2]['actual_input_rectangle'][2:] == first_size
                    os.write(producer, packet(1 << 18, (0, 0, 0), '*FormAtspiUnMap'))
                    wait_for_predicate('hidden Unicode Form', lambda:
                        x.XGetWindowAttributes(connection, shown, C.byref(attributes))
                        and attributes.map_state == 0, time.monotonic() + 3,
                        process=process)
                    assert not Atspi.Component.grab_focus(field)
                    assert not Atspi.Text.set_caret_offset(field, 2)
                    assert Atspi.Text.get_text(field, 0, -1) == UNICODE_TEXT
                    os.write(producer, packet(1 << 18, (0, 0, 0), '*FormAtspiMap'))
                    wait_for_predicate('remapped Unicode focus', lambda:
                        Atspi.Component.grab_focus(field), time.monotonic() + 3,
                        process=process)
                    wait_for_predicate('remapped Unicode focused state', focused,
                                       time.monotonic() + 3, process=process)
                    unicode_sample('remapped', 0)
                    assert input_window in children(shown)
                    evidence['checks'].extend(['eight Unicode code-point offsets',
                        'all scalar slices and caret offsets including interior cluster positions',
                        'invalid caret refusal', 'adopted module 100/200/100 scale epochs',
                        'stable accessible path and native input window',
                        'scaled actual-pixel bounds and unchanged text/focus',
                        'hidden focus/caret refusal and remap recovery'])
                    evidence['status'] = 'passed'
                    return
                choice = next(c for c in controls if c.get_role() == Atspi.Role.CHECK_BOX)
                button = next(c for c in controls if c.get_role() == Atspi.Role.PUSH_BUTTON)
                assert field.get_name() == 'Query'
                assert choice.get_name() == 'Enabled' and button.get_name() == 'Apply'
                if args.queued_timeout:
                    assert Atspi.Action.get_n_actions(button) == 1
                    assert Atspi.Action.do_action(button, 0)
                    receive(lambda: 'Nop a11y-activated' in commands)
                    initial_actions = commands.count('Nop a11y-activated')
                    assert initial_actions == 1
                    assert 'Nop a11y-timer-fired' not in commands, \
                        'timeout expired before export/action readiness'
                    a11y_address = session.call_sync('org.a11y.Bus',
                        '/org/a11y/bus', 'org.a11y.Bus', 'GetAddress', None, None,
                        Gio.DBusCallFlags.NO_AUTO_START, 1000, None).unpack()[0]
                    caller = Gio.DBusConnection.new_for_address_sync(a11y_address,
                        Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT |
                        Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION, None, None)
                    replies = []
                    grabbed = False
                    timer_evidence = {'initial_ticks': 300, 'renewed_ticks': 1,
                        'ordering': 'two async calls queued after timer command '
                            'and before UnmapNotify',
                        'initial_action_commands': initial_actions}
                    evidence['queued_timeout'] = timer_evidence

                    def mapped_state():
                        assert x.XGetWindowAttributes(connection, shown,
                                                       C.byref(attributes))
                        return attributes.map_state

                    def drain_commands():
                        # Action command writes precede their D-Bus replies.
                        # Read the ready pipe without waiting for an action
                        # which must not execute on the corrected candidate.
                        for _ in range(4):
                            try:
                                data = os.read(consumer, 65536)
                            except BlockingIOError:
                                break
                            assert data, 'Form transport closed'
                            buffer.extend(data)
                            while len(buffer) >= 2 * WORD:
                                _, length = struct.unpack('@LL', buffer[:2 * WORD])
                                assert length < 20000
                                size = 3 * WORD + length
                                if len(buffer) < size:
                                    break
                                commands.append(bytes(
                                    buffer[2 * WORD:2 * WORD + length]).decode())
                                del buffer[:size]

                    def completed(connection, result, ordinal):
                        reply = {'ordinal': ordinal,
                                 'monotonic': time.monotonic()}
                        try:
                            reply['accepted'] = connection.call_finish(
                                result).unpack()[0]
                        except GLib.Error as error:
                            reply['error'] = str(error)
                        replies.append(reply)

                    try:
                        x.XGrabServer(connection)
                        grabbed = True
                        x.XSync(connection, 0)
                        timer_evidence['grab_monotonic'] = time.monotonic()
                        timer_evidence['map_state_before_timer'] = mapped_state()
                        assert timer_evidence['map_state_before_timer'] == 2
                        os.write(producer, packet(1 << 18, (0, 0, 0),
                            '*FormAtspiRenewTimeout 1'))
                        receive(lambda: 'Nop a11y-timer-fired' in commands,
                                timeout=3)
                        timer_evidence['timer_command_monotonic'] = time.monotonic()
                        timer_evidence['map_state_after_timer'] = mapped_state()
                        assert timer_evidence['map_state_after_timer'] == 2
                        # This is a post-timeout queued pair. The server grab
                        # prevents Form's unmap request and UnmapNotify from
                        # progressing; all refusal must precede that event.
                        timer_evidence['queued_monotonic'] = time.monotonic()
                        for ordinal in range(2):
                            caller.call(button.app.bus_name, button.path,
                                'org.a11y.atspi.Action', 'DoAction',
                                GLib.Variant('(i)', (0,)), None,
                                Gio.DBusCallFlags.NO_AUTO_START, 2000, None,
                                completed, ordinal)
                        caller.flush_sync(None)

                        def timeout_replies():
                            pump()
                            return len(replies) == 2

                        wait_for_predicate('two queued post-timeout replies',
                            timeout_replies, time.monotonic() + 3,
                            process=process)
                        drain_commands()
                        timer_evidence.update({'replies': replies,
                            'timer_command_count': commands.count(
                                'Nop a11y-timer-fired'),
                            'action_command_count': commands.count(
                                'Nop a11y-activated'),
                            'map_state_after_replies': mapped_state(),
                            'commands': list(commands)})
                        assert timer_evidence['map_state_after_replies'] == 2
                        assert sorted((r['ordinal'], r.get('accepted'))
                            for r in replies) == [(0, False), (1, False)], replies
                        assert timer_evidence['timer_command_count'] == 1
                        assert timer_evidence['action_command_count'] == initial_actions
                    finally:
                        timer_evidence['replies'] = replies
                        if grabbed:
                            timer_evidence['ungrab_monotonic'] = time.monotonic()
                            x.XUngrabServer(connection)
                            x.XSync(connection, 0)
                        caller.close_sync(None)
                    wait_for_predicate('timeout unmap after release', lambda:
                        mapped_state() == 0, time.monotonic() + 3,
                        process=process)
                    drain_commands()
                    assert commands.count('Nop a11y-timer-fired') == 1
                    assert commands.count('Nop a11y-activated') == initial_actions
                    evidence['checks'].extend(['actual libatspi action readiness',
                        'timeout command exactly once under server grab',
                        'two queued post-timeout actions refused before UnmapNotify',
                        'no extra action command', 'unmap after server release'])
                    evidence['status'] = 'passed'
                    return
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
            list_exit_failed = False
            if row_profile:
                evidence['commands'] = list(commands)
                evidence['events'] = events
                evidence['native_frame'] = locals().get('shown')
            if args.list_selection and 'list_selection' in evidence:
                evidence['list_selection']['commands'] = list(commands)
            if process is not None:
                process.close(time.monotonic() + 3)
                (args.artifacts_dir / 'form.log').write_bytes(process.log_path.read_bytes())
                if args.list_selection or row_profile or args.graphemes or args.choice_keyboard or args.scroll_pointer or args.large_collection:
                    code = process.poll()
                    evidence['form_exit'] = {'returncode': code,
                        'forced_kill': code == -9, 'clean': code == 0}
                    if evidence['status'] == 'passed' and code != 0:
                        evidence.update(status='failed',
                            error='Form did not exit cleanly')
                        list_exit_failed = True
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
            if list_exit_failed:
                raise RuntimeError('Form did not exit cleanly')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--module', type=Path, required=True)
    parser.add_argument('--artifacts-dir', type=Path, required=True)
    parser.add_argument('--large-collection', action='store_true',
        help='check full4096 indexed rows and ordered replacement events')
    parser.add_argument('--scroll-pointer', action='store_true',
        help='check clicking an already scrolled long input')
    parser.add_argument('--choice-keyboard', action='store_true',
        help='check native Choice traversal/Space and assistive focus')
    parser.add_argument('--launcher', type=Path,
                        default=Path('/usr/libexec/at-spi-bus-launcher'))
    parser.add_argument('--font', default='xft:DejaVu Sans:size=12')
    parser.add_argument('--foreground', default='white')
    parser.add_argument('--background', default='#253140')
    parser.add_argument('--capture', type=Path)
    parser.add_argument('--whole-frame-destroy', action='store_true',
        help='diagnose inherited whole-frame destruction; not a passing acceptance profile')
    parser.add_argument('--absent', action='store_true')
    parser.add_argument('--queued-timeout', action='store_true',
        help='queue actions after timeout withdrawal while UnmapNotify is blocked')
    parser.add_argument('--list-selection', action='store_true',
        help='query native list rows and mutate selection through libatspi')
    parser.add_argument('--unicode-scale', action='store_true',
        help='check Unicode code-point interfaces and protocol-driven module scaling')
    parser.add_argument('--graphemes', action='store_true',
        help='check grapheme editing after scalar assistive caret placement')
    parser.add_argument('--grapheme-regressions-only', action='store_true',
        help='check contiguous joining paste and post-deletion RI merge')
    parser.add_argument('--row-boundaries', action='store_true',
        help='check offscreen grid rows and acknowledged module scale')
    parser.add_argument('--row-screen-width', type=int, choices=(1600, 2400),
        help='bounded row-boundaries screen width (default: 1600)')
    parser.add_argument('--export-limit', action='store_true',
        help='check complete optional export at exactly 4352 objects')
    parser.add_argument('--export-over-limit', action='store_true',
        help='check 4353-object/257-control optional refusal with native keyboard usable')
    parser.add_argument('--adapter-disabled', action='store_true',
        help='check disabled adapter with enabled service and native keyboard')
    options = parser.parse_args()
    if (options.large_collection or options.scroll_pointer) and (
        options.large_collection + options.scroll_pointer != 1 or
        options.choice_keyboard or options.absent or options.whole_frame_destroy or
        options.graphemes or options.grapheme_regressions_only or
        options.list_selection or options.queued_timeout or options.unicode_scale or
        options.row_boundaries or options.export_limit or options.export_over_limit or
        options.adapter_disabled):
        parser.error('large-collection and scroll-pointer are separate profiles')
    if options.choice_keyboard and (options.absent or options.graphemes or options.list_selection or
        options.queued_timeout or options.unicode_scale or options.row_boundaries or
        options.export_limit or options.export_over_limit or options.adapter_disabled):
        parser.error('--choice-keyboard is a separate live assistive profile')
    if options.grapheme_regressions_only:
        options.graphemes = True
    if options.graphemes and (options.absent or options.whole_frame_destroy or
        options.queued_timeout or options.list_selection or options.unicode_scale or
        options.row_boundaries or options.export_limit or options.export_over_limit or
        options.adapter_disabled):
        parser.error('--graphemes is a separate live assistive profile')
    if options.queued_timeout and (options.absent or options.whole_frame_destroy):
        parser.error('--queued-timeout requires the normal live assistive profile')
    if options.unicode_scale and (options.absent or options.whole_frame_destroy or
                                 options.queued_timeout):
        parser.error('--unicode-scale is a separate live assistive profile')
    if options.list_selection and (options.absent or options.whole_frame_destroy or
                                   options.queued_timeout or options.unicode_scale):
        parser.error('--list-selection is a separate live assistive profile')
    if options.row_screen_width is not None and not options.row_boundaries:
        parser.error('--row-screen-width requires --row-boundaries')
    profiles = [options.row_boundaries, options.export_limit,
                options.export_over_limit, options.adapter_disabled]
    if any(profiles) and (sum(profiles) != 1 or options.absent or
        options.whole_frame_destroy or options.list_selection or
        options.queued_timeout or options.unicode_scale):
        parser.error('row/export/disabled checks are separate assistive profiles')
    run(options)
