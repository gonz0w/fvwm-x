#!/usr/bin/env python3
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License, version 2 or later.
"""Observe keyboard entry and return through the real configured desktop.

The focused mode uses a test-owned key binding to the existing settings command.
It retains the shipped focus styles and never focuses the opened Form through
Xlib or a test command. Native execution belongs to the integration lead.
"""
import argparse
import base64
import ctypes as C
import hashlib
import json
import os
import signal
from pathlib import Path
import shlex
import shutil
import subprocess
import sys
import time

from desktop_live import connect_client
from inspector_live import NativeView, Probe, atomic_json, module_probe
from native_bindings_live import rows
from native_module_proxy import module_proxy
from log_echo import echo_messages
from selection_live import Event, SelectionNotify
from form_ime_isolation_live import FormPipe, find_frame, xlib
from script_transport_live import packet
from live_x_harness import (HarnessError, HarnessRuntime, start_display_server,
                            wait_for_predicate)
from session_x_errors import SessionXErrors

PROFILES = ('slate-dark', 'dune-light', 'classic-large')
CALLER = 'Native control continuity caller'
CLIPBOARD_TITLE = 'Clipboard history metadata'
# A public fixture pattern belongs only to this independent X selection client.
# Neither the session peer nor Form is given its bytes.
CLIPBOARD_PATTERNS = (b'FVWM_NATIVE_METADATA_PRIVATE_PATTERN_one',
                      b'FVWM_NATIVE_METADATA_PRIVATE_PATTERN_two_two')


def digest(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


class ControlView(NativeView):
    def within(self, parent):
        """The Form may focus its real input child rather than its top window."""
        focused = self.focus()
        if focused == parent:
            return True
        pending, seen = [(parent, 0)], set()
        while pending:
            window, depth = pending.pop()
            assert len(seen) < 4096 and depth < 8
            if window in seen:
                continue
            seen.add(window)
            children = self.children(window)
            if focused in children:
                return True
            pending.extend((child, depth + 1) for child in children)
        return False

    def chord(self, symbol, modifier='Super_L'):
        codes = [self.x.XKeysymToKeycode(self.d,
            self.x.XStringToKeysym(name.encode())) for name in (modifier, symbol)]
        assert all(codes), (modifier, symbol)
        pressed = []
        try:
            for code in codes:
                assert self.pointer.x.XTestFakeKeyEvent(self.d, code, 1, 0)
                pressed.append(code)
        finally:
            for code in reversed(pressed):
                assert self.pointer.x.XTestFakeKeyEvent(self.d, code, 0, 0)
            self.x.XSync(self.d, 0)



def selection_source(arguments):
    """Independent X owner; its only output describes request types and sizes."""
    display, directory = arguments
    root = Path(directory)
    client = connect_client(display)
    x, d = client.x, client.display
    signatures = {
        'XInternAtom': ([C.c_void_p, C.c_char_p, C.c_int], C.c_ulong),
        'XSetSelectionOwner': ([C.c_void_p, C.c_ulong, C.c_ulong, C.c_ulong], C.c_int),
        'XGetSelectionOwner': ([C.c_void_p, C.c_ulong], C.c_ulong),
        'XChangeProperty': ([C.c_void_p, C.c_ulong, C.c_ulong, C.c_ulong,
            C.c_int, C.c_int, C.c_void_p, C.c_int], C.c_int),
        'XPending': ([C.c_void_p], C.c_int),
        'XNextEvent': ([C.c_void_p, C.POINTER(Event)], C.c_int),
        'XSendEvent': ([C.c_void_p, C.c_ulong, C.c_int, C.c_long,
            C.POINTER(Event)], C.c_int),
        'XDestroyWindow': ([C.c_void_p, C.c_ulong], C.c_int),
    }
    for name, (arguments_, result) in signatures.items():
        getattr(x, name).argtypes, getattr(x, name).restype = arguments_, result
    atom = lambda name: x.XInternAtom(d, name.encode(), 0)
    clipboard, targets, utf8, atom_type = map(atom,
        ('CLIPBOARD', 'TARGETS', 'UTF8_STRING', 'ATOM'))
    window = x.XCreateSimpleWindow(d, client.root, 0, 0, 1, 1, 0, 0, 0)
    assert window
    sequence, pattern, requests = 0, 0, []

    def claim(index):
        nonlocal pattern
        pattern = index
        x.XSetSelectionOwner(d, clipboard, window, 0)
        x.XSync(d, 0)
        assert x.XGetSelectionOwner(d, clipboard) == window

    claim(0)
    atomic_json(root / 'source-ready.json', {'window': window,
        'bytes': len(CLIPBOARD_PATTERNS[0])})
    deadline = time.monotonic() + 150
    stopped = []
    signal.signal(signal.SIGTERM, lambda *_: stopped.append(True))
    try:
        while time.monotonic() < deadline and not stopped:
            command = root / 'source-control.json'
            if command.exists():
                assert command.stat().st_size <= 512
                value = json.loads(command.read_text())
                assert set(value) == {'serial', 'operation', 'pattern'}
                assert type(value['serial']) is int and 0 < value['serial'] <= 32
                if value['serial'] > sequence:
                    sequence = value['serial']
                    assert value['operation'] == 'claim'
                    assert value['pattern'] in (0, 1)
                    claim(value['pattern'])
                    atomic_json(root / ('source-result-' + str(sequence) + '.json'),
                        {'serial': sequence, 'bytes': len(CLIPBOARD_PATTERNS[pattern])})
            while x.XPending(d):
                event = Event()
                x.XNextEvent(d, C.byref(event))
                if event.request.type != 30:
                    continue
                request = event.request
                assert request.selection == clipboard
                prop = request.property or request.target
                used = 0
                if request.target == targets:
                    values = (C.c_ulong * 1)(utf8)
                    x.XChangeProperty(d, request.requestor, prop, atom_type, 32, 0,
                                      C.cast(values, C.c_void_p), 1)
                    used = 1
                elif request.target == utf8:
                    payload = CLIPBOARD_PATTERNS[pattern]
                    value = C.create_string_buffer(payload)
                    x.XChangeProperty(d, request.requestor, prop, utf8, 8, 0,
                                      C.cast(value, C.c_void_p), len(payload))
                    used = len(payload)
                else:
                    prop = 0
                reply = Event()
                reply.selection = SelectionNotify(type=31, display=d,
                    requestor=request.requestor, selection=request.selection,
                    target=request.target, property=prop, time=request.time)
                assert x.XSendEvent(d, request.requestor, 0, 0, C.byref(reply))
                x.XSync(d, 0)
                requests.append({'target': ('TARGETS' if request.target == targets
                    else 'UTF8_STRING' if request.target == utf8 else 'unsupported'),
                    'units': used, 'pattern': pattern})
                assert len(requests) <= 128
                atomic_json(root / 'source-observations.json', requests)
            time.sleep(.005)
    finally:
        x.XDestroyWindow(d, window)
        client.close()
    return 0


def desktop_commands(directory):
    return [row['text'] for row in rows(directory) if row['direction'] == 'out']


def menu_rows(commands, name):
    result = []
    for command in commands:
        words = shlex.split(command)
        if len(words) >= 3 and words[0] == 'DestroyMenu' and words[-1] == name:
            result = []
        if len(words) < 4 or words[1] != name:
            continue
        if words[0] == 'AddToMenuLocalized':
            if len(words) < 5 or words[2] != 'normal':
                continue
            label, action = words[3], words[4:]
        elif words[0] == 'AddToMenu':
            if words[2] == 'Greyed':
                continue
            label, action = words[2], words[3:]
        else:
            continue
        if label.casefold() in ('dynamicpopupaction', 'dynamicpopdownaction'):
            continue
        if label and action and action[0] not in ('Title', 'Greyed', 'Nop'):
            result.append({'label': label, 'action': ' '.join(action)})
    return result


def mapped_root_windows(view):
    # Core menus are root children created on the core connection; they do not
    # set override_redirect. Observe the map delta around the actual command.
    return {window for window in view.children(view.client.root)
        if (attributes := view.attributes(window)) and attributes.map_state == 2}



class AssistiveView:
    """A real libatspi client on an already enabled, private accessibility bus."""
    def __init__(self, runtime, environment, launcher):
        bus_path = runtime.root / 'session-bus'
        address = 'unix:path=' + str(bus_path)
        environment['DBUS_SESSION_BUS_ADDRESS'] = address
        bus = runtime.start('session-bus', ['dbus-daemon', '--session',
            '--nofork', '--address=' + address], 'session-bus.log', environment)
        wait_for_predicate('private session bus', bus_path.exists,
                           time.monotonic() + 5, process=bus)
        # Application discovery stays private for Desktop. The existing system
        # launcher must still find its installed GSettings schemas/services.
        launcher_environment = dict(environment)
        data_dirs = os.environ.get('XDG_DATA_DIRS')
        if data_dirs is None:
            launcher_environment.pop('XDG_DATA_DIRS', None)
        else:
            launcher_environment['XDG_DATA_DIRS'] = data_dirs
        runtime.start('accessibility-launcher', [str(launcher), '--launch-immediately',
            '--a11y=1', '--screen-reader=1'], 'atspi-launcher.log', launcher_environment)
        os.environ.update(environment)
        import gi
        gi.require_version('Atspi', '2.0')
        from gi.repository import Atspi, GLib, Gio
        self.Atspi, self.GLib = Atspi, GLib
        session = Gio.DBusConnection.new_for_address_sync(address,
            Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT |
            Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION, None, None)

        def enabled():
            try:
                return session.call_sync('org.a11y.Bus', '/org/a11y/bus',
                    'org.freedesktop.DBus.Properties', 'Get',
                    GLib.Variant('(ss)', ('org.a11y.Status', 'IsEnabled')),
                    None, Gio.DBusCallFlags.NO_AUTO_START, 1000, None).unpack()[0]
            except GLib.Error:
                return False
        wait_for_predicate('enabled accessibility launcher', enabled,
                           time.monotonic() + 5)
        assert Atspi.init() == 0
        self.desktop = Atspi.get_desktop(0)
        assert self.desktop is not None

    def pump(self):
        context = self.GLib.MainContext.default()
        for _ in range(128):
            if not context.pending():
                break
            context.iteration(False)

    def tree(self, title):
        self.pump()
        for index in range(self.desktop.get_child_count()):
            app = self.desktop.get_child_at_index(index)
            try:
                if app is None:
                    continue
                pending, nodes = [app], []
                while pending:
                    node = pending.pop(0)
                    if node is None:
                        continue
                    assert len(nodes) < 8192
                    nodes.append(node)
                    if node.get_role() in (self.Atspi.Role.DIALOG, self.Atspi.Role.FRAME):
                        if node.get_name() == title:
                            children = [node.get_child_at_index(i)
                                for i in range(node.get_child_count())]
                            if any(child is None for child in children):
                                return None
                            return app, node, children
                    pending += [node.get_child_at_index(i)
                        for i in range(node.get_child_count())]
            except self.GLib.Error:
                # Discovery may see a retiring app. A bounded discovery timeout
                # still fails; this is never accepted as action refusal.
                continue
        return None

    def wait(self, title, predicate=lambda value: True):
        def found():
            try:
                result = self.tree(title)
                return result if result and predicate(result) else None
            except self.GLib.Error:
                # Discovery spans a real Form replacement. Retry only discovery
                # within this deadline; direct actions/refusals stay assertions.
                return None
        return wait_for_predicate('assistive view ' + title, found,
                                 time.monotonic() + 6)

    def record(self, title):
        app, dialog, controls = self.wait(title)
        result = {'bus': app.app.bus_name, 'dialog': dialog.path,
            'name': dialog.get_name(), 'controls': []}
        for node in controls:
            value = {'path': node.path, 'name': node.get_name(),
                'role': int(node.get_role()), 'children': node.get_child_count()}
            if node.get_role() == self.Atspi.Role.LIST:
                value['rows'] = [node.get_child_at_index(i).get_name()
                                 for i in range(node.get_child_count())]
            result['controls'].append(value)
        encoded = json.dumps(result)
        assert all(pattern.decode() not in encoded for pattern in CLIPBOARD_PATTERNS)
        return result

    def close(self):
        self.Atspi.exit()


def focus_return(view, core, evidence, title, caller):
    opened = view.wait(title)
    try:
        wait_for_predicate(title + ' automatically receives keyboard focus',
            lambda: view.within(opened), time.monotonic() + 3, process=core)
    finally:
        evidence['focus_samples'].append({'phase': title + ' mapped',
            'focus': view.focus(), 'view': opened, 'inside': view.within(opened)})
    view.key('Escape')
    wait_for_predicate(title + ' closes on keyboard Escape',
        lambda: view.named(title) is None, time.monotonic() + 5, process=core)
    wait_for_predicate(title + ' returns to caller', lambda: view.focus() == caller,
        time.monotonic() + 5, process=core)
    evidence['focus_samples'].append({'phase': title + ' returned caller',
        'focus': view.focus(), 'caller': caller})
    return opened


def settings_menu_flow(view, core, records, evidence, caller):
    before = mapped_root_windows(view)
    view.chord('F11')
    mapped = wait_for_predicate('actual native settings menu mapped',
        lambda: mapped_root_windows(view) - before, time.monotonic() + 5, process=core)
    assert len(mapped) == 1, mapped
    menu = wait_for_predicate('actual settings menu definitions',
        lambda: menu_rows(desktop_commands(records), 'SlateSettings'),
        time.monotonic() + 5, process=core)
    target = [i for i, row in enumerate(menu)
              if row['action'] == 'SendToModule FvwmDesktop edit-settings all']
    assert len(target) == 1, menu
    observation = {'rows': menu, 'selected_index': target[0],
        'mapped_menu_windows': sorted(mapped), 'logical_index': 0,
        'continuations': [], 'pages': [], 'warps': [], 'keys': ['Super+F11']}
    evidence['settings_menu'] = observation
    view.x.XQueryPointer.argtypes = [C.c_void_p, C.c_ulong,
        C.POINTER(C.c_ulong), C.POINTER(C.c_ulong), C.POINTER(C.c_int),
        C.POINTER(C.c_int), C.POINTER(C.c_int), C.POINTER(C.c_int),
        C.POINTER(C.c_uint)]
    view.x.XQueryPointer.restype = C.c_int

    def key(symbol):
        # Reserve one of the 128 input records for focus_return's Escape.
        assert len(observation['keys']) < 127, observation
        observation['keys'].append(symbol)
        view.key(symbol)

    def warp(symbol, window):
        previous = view.pointer.position()[:2]
        key(symbol)

        def moved():
            point = view.pointer.position()[:2]
            x, y, width, height = view.client.geometry(window)
            if (point != previous and x <= point[0] < x + width
                    and y <= point[1] < y + height):
                return point
            return None

        point = wait_for_predicate('settings menu ' + symbol + ' pointer warp',
            moved, time.monotonic() + 1, process=core)
        observation['warps'].append({'key': symbol, 'window': window,
            'point': list(point), 'logical_index': observation['logical_index']})
        return point

    def enter_page(window):
        assert len(observation['pages']) < 8, observation
        end = warp('End', window)
        geometry = list(view.client.geometry(window))
        first = warp('Home', window)
        page = {'window': window, 'geometry': geometry,
            'last_selectable_point': list(end), 'first_point': list(first),
            'first_logical_index': observation['logical_index']}
        observation['pages'].append(page)
        return page, first

    # Core continuations add More as the final physical row, with no trailing
    # warning. The last real footer instead precedes a greyed warning row.
    # Observe the End position and ordinary row pitch, rather than assuming
    # that the target and the global footer fit on the same physical page.
    page, point = enter_page(next(iter(mapped)))
    row_pitch = None
    while observation['logical_index'] < target[0]:
        previous = point
        point = warp('Down', page['window'])
        pitch = point[1] - previous[1]
        assert pitch > 0, (page, previous, point, observation)
        row_pitch = pitch if row_pitch is None else min(row_pitch, pitch)
        x, y, width, height = view.client.geometry(page['window'])
        bottom_gap = y + height - point[1]
        more = (list(point) == page['last_selectable_point']
                and 0 < bottom_gap < row_pitch)
        observation['warps'][-1].update(row_pitch=row_pitch,
            bottom_gap=bottom_gap, continuation=more)
        if more:
            before = mapped_root_windows(view)
            key('Insert')
            continuation = wait_for_predicate('next actual settings continuation',
                lambda: mapped_root_windows(view) - before,
                time.monotonic() + 1, process=core)
            assert len(continuation) == 1, continuation
            observation['continuations'].append(sorted(continuation))
            observation['logical_index'] += 1
            page, point = enter_page(next(iter(continuation)))
        else:
            observation['logical_index'] += 1
    key('Return')
    opened = focus_return(view, core, evidence, 'Desktop settings', caller)
    observation.update(settings_window=opened,
        input='XTest End/Home/Down/Insert/Return/Escape with pointer warp acknowledgments')
    observation['keys'].append('Escape')
    evidence['checks'].append('native settings menu keyboard entry and caller return')


def clipboard_driver(runtime, args, environment):
    root = runtime.root / 'clip'
    root.mkdir(mode=0o700)
    process = runtime.start('clipboard-fixture', [str(args.clipboard_fixture.resolve()),
        '-test.run=^TestNativeClipboardViewFixture$', '-test.v'],
        'clipboard-fixture.log', dict(environment,
            FVWM_TEST_PRIVATE_X='1',
            FVWM_TEST_NATIVE_CLIPBOARD=str(args.clipboard_capture.resolve()),
            FVWM_TEST_CLIPBOARD_VIEW_ROOT=str(root)))
    ready = root / 'ready.json'
    wait_for_predicate('private real clipboard fixture', ready.exists,
                      time.monotonic() + 8, process=process)
    data = json.loads(ready.read_text())
    assert set(data['environment']) == {'FVWM_SESSION_CONTROL_SOCKET',
                                       'FVWM_SESSION_CONTROL_CAPABILITY'}
    environment.update(data['environment'])
    source = runtime.start('selection-source', [sys.executable,
        str(Path(__file__).resolve()), '--selection-source',
        environment['DISPLAY'], str(root)], 'selection-source.log', environment)
    wait_for_predicate('independent clipboard X owner',
        (root / 'source-ready.json').exists, time.monotonic() + 5, process=source)
    return root, process


def fixture_control(root, process, serial, operation):
    atomic_json(root / 'control.json', {'serial': serial, 'operation': operation})
    output = root / ('control-result-' + str(serial) + '.json')
    wait_for_predicate('native clipboard fixture ' + operation, output.exists,
                      time.monotonic() + 5, process=process)
    result = json.loads(output.read_text())
    assert result['serial'] == serial and result['operation'] == operation
    assert result['success'] is True, result
    return result


def clipboard_cli(args, environment, command):
    executable = args.clipboard_cli or args.build / 'bin/FvwmPrompt/fvwm-clipboard'
    result = subprocess.run([str(executable.resolve()), *command], env=environment,
        capture_output=True, text=True, timeout=6)
    assert len(result.stdout) <= 65536 and len(result.stderr) <= 8192
    assert all(pattern.decode() not in result.stdout + result.stderr
               for pattern in CLIPBOARD_PATTERNS)
    return result.returncode, json.loads(result.stdout) if result.stdout else None


def clipboard_rows(assistive):
    tree = assistive.tree(CLIPBOARD_TITLE)
    if tree is None:
        return None
    _, _, controls = tree
    listing = next((n for n in controls if n.get_role() == assistive.Atspi.Role.LIST), None)
    if listing is None:
        return None
    children = [listing.get_child_at_index(i) for i in range(listing.get_child_count())]
    return None if any(child is None for child in children) else [child.get_name() for child in children]


def clipboard_flow(args, view, core, probe, records, assistive, environment,
                   native, evidence, caller, capture):
    assert assistive is not None, '--clipboard needs --atspi'
    result = {'scope': ('actual C owner plus private typed session-protocol fixture; '
                       'not sessionowner lifecycle or qualified lock provider'),
              'metadata': [], 'controls': []}
    evidence['clipboard'] = result
    root, process = native

    def page():
        code, data = clipboard_cli(args, environment, ['list'])
        return data if code == 0 and data and data.get('result') == 0 else None

    metadata = wait_for_predicate('real clipboard capture metadata',
        lambda: (value if (value := page()) and value['items'] else None),
        time.monotonic() + 8, process=process)
    assert metadata['items'][0]['length'] == str(len(CLIPBOARD_PATTERNS[0])), metadata
    result['metadata'].append(metadata)
    view.chord('F10')
    opened = view.wait(CLIPBOARD_TITLE)
    wait_for_predicate('clipboard manager automatically focused',
        lambda: view.within(opened), time.monotonic() + 4, process=core)
    wait_for_predicate('native metadata rows exported',
        lambda: clipboard_rows(assistive), time.monotonic() + 6, process=core)
    first = assistive.record(CLIPBOARD_TITLE)
    listing = next(n for n in first['controls'] if n['role'] == int(assistive.Atspi.Role.LIST))
    assert listing['name'] == 'History metadata', listing
    assert len(listing['rows']) == 1
    assert str(len(CLIPBOARD_PATTERNS[0])) + ' bytes' in listing['rows'][0]
    result['controls'].append(first)
    if capture:
        result['capture'] = capture()
    # Pages advance through configured slots, not the number of live items.
    # The second page is empty but still a genuine supported page.
    view.key('F2')
    assistive.wait(CLIPBOARD_TITLE, lambda tree:
        any(n.get_role() == assistive.Atspi.Role.LIST and n.get_child_count() == 0 for n in tree[2]) and
        any(n.get_role() == assistive.Atspi.Role.PUSH_BUTTON and n.get_name() == 'Previous page (F1)' for n in tree[2]))
    result['controls'].append(assistive.record(CLIPBOARD_TITLE))
    view.key('F1')
    wait_for_predicate('previous native metadata page restored', lambda:
        (items if (items := clipboard_rows(assistive)) and
         str(len(CLIPBOARD_PATTERNS[0])) + ' bytes' in items[0] else None),
        time.monotonic() + 6, process=core)
    before = len(desktop_commands(records))
    view.key('F3')
    metadata = wait_for_predicate('native exact item pinned', lambda:
        (value if (value := page()) and value['items'] and value['items'][0]['pinned'] else None),
        time.monotonic() + 6, process=process)
    result['metadata'].append(metadata)
    wait_for_predicate('pinned native metadata row', lambda:
        (items if (items := clipboard_rows(assistive)) and
         '; pinned' in items[0] else None), time.monotonic() + 6, process=core)
    # Replay the actual old native command, rather than inventing its token or
    # selection encoding. The retired view must not submit it to the C owner.
    retired = wait_for_predicate('recorded native pin command', lambda:
        next((command for command in desktop_commands(records)[before:]
              if command.startswith('SendToModule FvwmDesktop clipboard-control ')
              and ' pin ' in command), None), time.monotonic() + 5, process=core)
    def mutations():
        path = root / 'requests.jsonl'
        assert path.stat().st_size < 1024 * 1024
        requests = [json.loads(line) for line in path.read_text().splitlines()]
        return [request for request in requests if request['verb'] == 'clipboard']

    old_requests = mutations()
    current_view = assistive.record(CLIPBOARD_TITLE)
    current_window = view.wait(CLIPBOARD_TITLE)
    probe.command(retired)
    probe.barrier()
    code, unchanged = clipboard_cli(args, environment, ['list'])
    assert code == 0 and unchanged['items'] == metadata['items']
    new_requests = mutations()
    assert new_requests == old_requests, 'retired native callback submitted another mutation'
    after_view = assistive.record(CLIPBOARD_TITLE)
    assert after_view['bus'] == current_view['bus'] and view.named(CLIPBOARD_TITLE) == current_window, \
        'retired native callback replaced the current view or admitted pending work'
    result['stale_native_command'] = {'command': retired,
        'mutation_requests_before': len(old_requests), 'mutation_requests_after': len(new_requests),
        'metadata_unchanged': True, 'current_view_unchanged': True}
    view.key('F4')
    metadata = wait_for_predicate('native exact item unpinned', lambda:
        (value if (value := page()) and value['items'] and not value['items'][0]['pinned'] else None),
        time.monotonic() + 6, process=process)
    result['metadata'].append(metadata)
    wait_for_predicate('unpinned native metadata row', lambda:
        (items if (items := clipboard_rows(assistive)) and '; unpinned' in items[0] else None),
        time.monotonic() + 6, process=core)
    first_ref = metadata['items'][0]['ref']
    view.key('F8')
    empty = wait_for_predicate('native exact item removed', lambda:
        (value if (value := page()) and not value['items'] else None),
        time.monotonic() + 6, process=process)
    result['metadata'].append(empty)
    code, refused = clipboard_cli(args, environment, ['pin', '--epoch', first_ref['epoch'],
        '--item', first_ref['item'], '--generation', first_ref['generation']])
    assert code == 1 and refused and refused['result'] != 0
    result['stale_reference'] = refused
    atomic_json(root / 'source-control.json', {'serial': 1,
        'operation': 'claim', 'pattern': 1})
    wait_for_predicate('independent second selection ownership',
        (root / 'source-result-1.json').exists, time.monotonic() + 5)
    metadata = wait_for_predicate('second real clipboard capture', lambda:
        (value if (value := page()) and value['items'] and
         value['items'][0]['length'] == str(len(CLIPBOARD_PATTERNS[1])) else None),
        time.monotonic() + 8, process=process)
    result['metadata'].append(metadata)
    view.key('F5')
    wait_for_predicate('second native metadata row', lambda:
        (items if (items := clipboard_rows(assistive)) and
         str(len(CLIPBOARD_PATTERNS[1])) + ' bytes' in items[0] else None),
        time.monotonic() + 6, process=core)
    view.key('F9')
    assistive.wait(CLIPBOARD_TITLE, lambda tree:
        not any(n.get_role() == assistive.Atspi.Role.LIST for n in tree[2]) and
        any('Clear this session' in n.get_name() for n in tree[2]))
    assert page()['items'] == metadata['items'], 'opening confirmation changed history'
    view.key('Escape')
    wait_for_predicate('clear cancellation restores metadata view',
        lambda: clipboard_rows(assistive), time.monotonic() + 6, process=core)
    assert page()['items'] == metadata['items']
    view.key('F9')
    assistive.wait(CLIPBOARD_TITLE, lambda tree:
        not any(n.get_role() == assistive.Atspi.Role.LIST for n in tree[2]) and
        any('Clear this session' in n.get_name() for n in tree[2]))
    # Keep F9 down and inject repeat presses into the replacement Form.
    # Opening clear must not repeat into a destructive confirmation.
    before_repeat = mutations()
    repeat_code = view.x.XKeysymToKeycode(view.d, view.x.XStringToKeysym(b'F9'))
    assert repeat_code
    try:
        for _ in range(8):
            assert view.pointer.x.XTestFakeKeyEvent(view.d, repeat_code, 1, 0)
        view.x.XSync(view.d, 0)
        confirmation = assistive.record(CLIPBOARD_TITLE)
        assert any(node['name'] == 'Clear history (F10)' for node in confirmation['controls'])
        assert not any(node['name'] == 'Clear history (F9)' for node in confirmation['controls'])
        assert page()['items'] == metadata['items'], 'repeated F9 cleared history'
        assert mutations() == before_repeat, 'repeated F9 submitted a mutation'
    finally:
        assert view.pointer.x.XTestFakeKeyEvent(view.d, repeat_code, 0, 0)
        view.x.XSync(view.d, 0)
    result['held_f9'] = {'presses': 8, 'history_unchanged': True,
        'mutation_requests_unchanged': True, 'confirmation_key': 'F10'}
    view.key('F10')
    result['metadata'].append(wait_for_predicate('confirmed native history clear',
        lambda: (value if (value := page()) and not value['items'] else None),
        time.monotonic() + 6, process=process))
    assistive.wait(CLIPBOARD_TITLE, lambda tree:
        any(n.get_role() == assistive.Atspi.Role.LIST and n.get_child_count() == 0 for n in tree[2]) and
        any(n.get_role() == assistive.Atspi.Role.PUSH_BUTTON and n.get_name() == 'Clear history (F9)' for n in tree[2]))
    result['controls'].append(fixture_control(root, process, 1, 'lock'))
    view.key('F5')
    blocked = assistive.wait(CLIPBOARD_TITLE, lambda tree:
        any('locked' in n.get_name().lower() for n in tree[2]))
    assert not any(n.get_role() == assistive.Atspi.Role.PUSH_BUTTON and
        n.get_name().startswith(('Pin', 'Unpin', 'Remove', 'Clear')) for n in blocked[2])
    result['controls'].append(assistive.record(CLIPBOARD_TITLE))
    view.key('Escape')
    wait_for_predicate('clipboard Escape returns to caller', lambda:
        view.named(CLIPBOARD_TITLE) is None and view.focus() == caller,
        time.monotonic() + 5, process=core)
    result['controls'].append(fixture_control(root, process, 2, 'stop'))
    view.chord('F10')
    unavailable = assistive.wait(CLIPBOARD_TITLE, lambda tree:
        any('unavailable' in n.get_name().lower() for n in tree[2]))
    assert not any(n.get_role() == assistive.Atspi.Role.PUSH_BUTTON and
        n.get_name().startswith(('Pin', 'Unpin', 'Remove', 'Clear')) for n in unavailable[2])
    result['controls'].append(assistive.record(CLIPBOARD_TITLE))
    view.key('Escape')
    wait_for_predicate('unavailable clipboard Escape returns to caller', lambda:
        view.named(CLIPBOARD_TITLE) is None and view.focus() == caller,
        time.monotonic() + 5, process=core)
    evidence['checks'].extend(['real native clipboard metadata captured and named',
        'configured-slot next/previous page with empty page',
        'exact-reference pin/unpin/remove and stale-reference refusal',
        'clear confirmation cancellation/commit',
        'locked/unavailable controls and keyboard caller return'])



def browser_flow(args, runtime, view, core, probe, assistive, environment,
                 evidence, caller, capture):
    endpoint = runtime.root / ('fvwm_mfl_' + environment['DISPLAY'].replace(':', '_') + '.sock')
    if not endpoint.exists():
        probe.command('Module FvwmMFL')
    wait_for_predicate('actual browser MFL endpoint', endpoint.exists,
                      time.monotonic() + 8, process=core)
    folder = runtime.root / 'browser-files'
    folder.mkdir()
    (folder / 'report.txt').write_text('A public native-control fixture file.\n')
    (folder / 'second.txt').write_text('Another public fixture file.\n')
    executable = (args.browser or args.build / 'bin/FvwmPrompt/fvwm-file-browser').resolve()
    def start(name):
        return runtime.start(name, [str(executable), '--socket', str(endpoint),
            '--dir', str(folder), '--view', 'list', '--watch', 'off',
            '--opener', '/bin/true', '--terminal', '/bin/true'], name + '.log', environment)

    browser = start('file-browser')
    assert assistive is not None, '--browser-only needs --atspi for observed collection readiness'
    result = {'binary_sha256': digest(executable), 'children': [],
        'scope': 'real browser and native child views; no file mutation or external launch'}
    evidence['browser'] = result
    assistive.wait('File browser', lambda tree:
        any(n.get_role() == assistive.Atspi.Role.LIST and n.get_child_count() == 2 for n in tree[2]))
    main = view.wait('File browser')
    wait_for_predicate('browser automatically focused', lambda: view.within(main),
                      time.monotonic() + 4, process=core)
    result['main'] = {'window': main, 'focus': view.focus()}
    if assistive:
        semantic = assistive.record('File browser')
        result['semantics'] = semantic
        fields = [item for item in semantic['controls']
                  if item['role'] == int(assistive.Atspi.Role.TEXT)]
        assert any(item['name'] == 'Filter' for item in fields), fields
        listing = next(item for item in semantic['controls']
                       if item['role'] == int(assistive.Atspi.Role.LIST))
        assert listing['name'] == 'Files', listing
        assert len(listing['rows']) == 2, listing
    if capture:
        result['capture'] = capture()
    # Main Form starts with the filter input. One ordinary Tab reaches the
    # collection; no mouse or assistive focus operation substitutes for it.
    view.key('Tab')
    view.key('space')  # Select exactly one current regular file for its chooser.
    for shortcut, title, modifier in [
            ('F1', 'File browser details', None),
            ('F9', 'File jobs', None),
            ('F12', 'Open folder with', None),
            ('o', 'Open file with', 'Alt_L')]:
        if modifier:
            view.chord(shortcut, modifier)
        else:
            view.key(shortcut)
        opened = view.wait(title)
        wait_for_predicate('browser child ' + title + ' automatically focused',
            lambda: view.within(opened), time.monotonic() + 4, process=core)
        sample = {'title': title, 'key': shortcut, 'window': opened,
                  'focus': view.focus(), 'browser': main}
        if assistive:
            sample['semantics'] = assistive.record(title)
        view.key('Escape')
        wait_for_predicate(title + ' closes and returns to surviving browser',
            lambda: view.named(title) is None and view.named('File browser') == main
            and view.within(main), time.monotonic() + 5, process=core)
        sample['returned_focus'] = view.focus()
        result['children'].append(sample)
    view.key('Escape')
    wait_for_predicate('browser close returns to original caller', lambda:
        view.named('File browser') is None and view.focus() == caller,
        time.monotonic() + 5, process=core)
    assert browser.wait_until_exit(time.monotonic() + 5) == 0
    result['exit'] = browser.poll()
    # A separate instance tests parent destruction while its child owns focus.
    # Close is sent through the shared command engine, never raw XDestroyWindow.
    retiring = start('browser-parent-retirement')
    assistive.wait('File browser', lambda tree:
        any(n.get_role() == assistive.Atspi.Role.LIST and n.get_child_count() == 2 for n in tree[2]))
    parent = view.wait('File browser')
    wait_for_predicate('second browser automatically focused',
        lambda: view.within(parent), time.monotonic() + 4, process=core)
    view.key('F1')
    child = view.wait('File browser details')
    wait_for_predicate('retirement child automatically focused',
        lambda: view.within(child), time.monotonic() + 4, process=core)
    probe.command('WindowId ' + str(parent) + ' Close')
    wait_for_predicate('destroyed browser parent retires its child and returns caller',
        lambda: view.named('File browser') is None and
        view.named('File browser details') is None and view.focus() == caller,
        time.monotonic() + 6, process=core)
    assert retiring.wait_until_exit(time.monotonic() + 5) == 0
    result['parent_retirement'] = {'parent': parent, 'child': child,
        'caller': caller, 'returned_focus': view.focus(), 'exit': retiring.poll(),
        'operation': 'WindowId parent Close through shared core command engine'}
    evidence['checks'].extend(['browser receives keyboard focus without test focus repair',
        'Details/Jobs/file-role/folder-role native keyboard entry and parent return',
        'browser Escape returns to original caller and process exits cleanly',
        'parent Close retires focused child without stale caller focus'])



def panel_flow(view, core, probe, evidence, caller, capture):
    def messages():
        return [line for line in echo_messages(core.log_path.with_name('core-debug.log').read_text())
                if line.startswith('FVWM_BUTTONS_KEYBOARD_STATUS ')]

    def status():
        before = len(messages())
        probe.command('SendToModule SlateBar KeyboardStatus')
        value = wait_for_predicate('real SlateBar keyboard diagnostic', lambda:
            (values[-1] if len(values := messages()) > before else None),
            time.monotonic() + 3, process=core)
        fields = value.split()
        assert len(fields) == 10 and all(field.isdigit() for field in fields[1:]), value
        return [int(field) for field in fields[1:]]

    initial = status()
    assert initial[1] == 1, 'shipped SlateBar must enable KeyboardNavigation'
    assert view.focus() == caller
    view.chord('F6')
    first = wait_for_predicate('Super+F6 focuses actual shipped panel', lambda:
        (value if (value := status())[2] == 1 and value[3] > 0 and
         view.focus() == value[8] else None), time.monotonic() + 5, process=core)
    result = {'initial': initial, 'focused': first, 'input': 'native XTest Super+F6'}
    evidence['panel'] = result
    if capture:
        result['capture'] = capture()
    before = mapped_root_windows(view)
    view.key('Return')
    wait_for_predicate('panel keyboard activation opens native Applications menu',
        lambda: mapped_root_windows(view) - before, time.monotonic() + 5, process=core)
    view.key('Escape')
    wait_for_predicate('Applications menu closes to panel', lambda:
        not (mapped_root_windows(view) - before) and view.focus() == first[8],
        time.monotonic() + 5, process=core)
    view.key('Tab')
    moved = wait_for_predicate('Tab moves shipped panel control focus', lambda:
        (value if (value := status())[2] == 1 and value[3] != first[3]
         else None), time.monotonic() + 4, process=core)
    result['after_tab'] = moved
    view.key('Escape')
    wait_for_predicate('panel Escape returns to original caller',
        lambda: view.focus() == caller, time.monotonic() + 5, process=core)
    result['returned'] = status()
    assert result['returned'][2] == 0
    evidence['checks'].extend(['shipped panel Super+F6/Tab keyboard access',
        'panel Return activates native Applications menu',
        'menu/panel Escape restores predictable caller focus'])


def run(args, profile, flow=None, prepare=None):
    source, build = Path(__file__).resolve().parents[2], args.build.resolve()
    out = args.artifacts_dir.resolve() / profile
    out.mkdir(parents=True, exist_ok=False)
    desktop = (args.desktop or build / 'bin/FvwmPrompt/FvwmDesktop').resolve()
    worker = (args.worker or build / 'bin/FvwmPrompt/fvwm-desktop-worker').resolve()
    form = (args.form or build / 'modules/FvwmForm/FvwmForm').resolve()
    evidence = {'status': 'running', 'profile': profile,
        'scope': 'real configured desktop; test binding invokes existing settings',
        'inputs': {str(p): digest(p) for p in [Path(__file__).resolve(),
            source / 'default-config/config', source / 'default-config/desktop.fvwm']},
        'binaries': {str(p): digest(p) for p in [build / 'fvwm3', desktop,
            worker, form, build / 'modules/FvwmMFL/FvwmMFL']},
        'checks': [], 'focus_samples': [], 'failures': []}
    previous_environment = dict(os.environ)
    with HarnessRuntime(prefix='fvwm-control-continuity-') as runtime:
        client = errors = core = view = assistive = None
        native = None
        try:
            _, display = start_display_server(runtime, 'Xvfb',
                ['Xvfb', '-screen', '0',
                 '1920x1400x24' if args.browser_only else '1440x1200x24', '-noreset'],
                'xserver.log', time.monotonic() + 10)
            user, modules, probe_dir, records = (runtime.root / 'user',
                runtime.root / 'modules', runtime.root / 'probe',
                runtime.root / 'native-records')
            for directory in (user, modules, probe_dir, records):
                directory.mkdir(mode=0o700)
            for directory in (build / 'modules').iterdir():
                executable = directory / directory.name
                if executable.is_file() and directory.name != 'FvwmForm':
                    (modules / directory.name).symlink_to(executable)
            for alias, executable in [('FvwmForm', form), ('FvwmDesktop', desktop)]:
                wrapper = modules / alias
                wrapper.write_text('#!/bin/sh\nexec ' + shlex.join([sys.executable,
                    str(Path(__file__).resolve()), '--proxy', str(executable),
                    str(records)]) + ' "$@"\n')
                wrapper.chmod(0o700)
            observer = modules / 'InspectorProbe'
            observer.write_text('#!/bin/sh\nexec ' + shlex.join([sys.executable,
                str(Path(__file__).resolve()), '--probe']) + ' "$@" 2>' +
                shlex.quote(str(runtime.root / 'probe.log')) + '\n')
            observer.chmod(0o700)
            root = source / 'default-config'
            palette, appearance = (('dune', 'light') if profile == 'dune-light'
                                   else ('slate', 'dark'))
            (user / 'local.config').write_text('*FvwmDesktop: palette ' + palette +
                '\n*FvwmDesktop: appearance ' + appearance +
                '\n*FvwmDesktop: transparency Off\n*FvwmDesktop: motion Off\n')
            if prepare is not None:
                prepare(runtime, user, profile)
            body = (root / 'config').read_text().replace(
                '$[FVWM_DATADIR]/default-config', str(root))
            if profile == 'classic-large':
                body = body.replace('Sans:size=10:antialias=True',
                    'DejaVu Sans Mono:size=18:antialias=True')
            legacy = ('*FvwmFormDefault: Fore black\n*FvwmFormDefault: Back gray85\n'
                '*FvwmFormDefault: ItemFore black\n*FvwmFormDefault: ItemBack gray85\n'
                if profile == 'classic-large' else '')
            config = runtime.root / 'config'
            config.write_text('ModulePath ' + str(modules) + '\nRead ' +
                str(source / 'fvwm/ConfigFvwmDefaults') + '\n' + body + '\n' + legacy +
                '\nKey F12 A 4 SendToModule FvwmDesktop edit-settings all\n' +
                'Key F11 A 4 SendToModule FvwmDesktop settings all\n' +
                'Key F10 A 4 SendToModule FvwmDesktop clipboard-history\n' +
                'AddToFunc StartFunction I Module InspectorProbe ' + str(probe_dir) + '\n')
            environment = runtime.environment({'DISPLAY': display,
                'HOME': str(runtime.root), 'FVWM_USERDIR': str(user),
                'FVWM_DESKTOP_ROOT': str(root), 'FVWM_DESKTOP_WORKER': str(worker),
                'FVWMMFL_SOCKET_PATH': str(runtime.root),
                'XDG_DATA_HOME': str(runtime.root / 'data'),
                'XDG_DATA_DIRS': str(runtime.root / 'absent'),
                'LC_ALL': 'C.UTF-8', 'LANG': 'C.UTF-8'})
            evidence['display'] = display
            if args.clipboard:
                assert args.atspi, '--clipboard requires --atspi'
                assert args.clipboard_fixture and args.clipboard_capture
                native = clipboard_driver(runtime, args, environment)
            if args.atspi:
                assistive = AssistiveView(runtime, environment, args.launcher)
            core = runtime.start('core', [str(build / 'fvwm3'), '-d', display,
                '-f', str(config), '-v', '-o', str(runtime.root / 'core-debug.log')],
                'core.log', environment)
            wait_for_predicate('continuity observer module',
                (probe_dir / 'ready.json').exists, time.monotonic() + 10,
                process=core)
            probe = Probe(probe_dir, core)
            probe.barrier()
            client = connect_client(display)
            errors = SessionXErrors(client, evidence).install()
            view = ControlView(client, errors, core)
            view.pointer.motion(2, 2)
            client.create()
            client.x.XStoreName(client.display, client.window, CALLER.encode())
            client.x.XSync(client.display, 0)
            view.wait(CALLER)
            probe.command('WindowId ' + str(client.window) + ' Focus')
            wait_for_predicate('caller owns initial keyboard focus',
                lambda: view.focus() == client.window, time.monotonic() + 5,
                process=core)
            evidence['focus_samples'].append({'phase': 'caller',
                'focus': view.focus(), 'caller': client.window})
            def capture():
                executable = args.capture or build / 'bin/fvwm-desktop-capture'
                result = subprocess.run([str(executable.resolve()), str(out / 'captures')],
                    env=environment, capture_output=True, text=True, timeout=15)
                assert result.returncode == 0 and result.stdout.startswith('Screenshot saved: '), result.stderr
                return result.stdout.strip().removeprefix('Screenshot saved: ')

            if flow is not None:
                flow(args=args, profile=profile, runtime=runtime, view=view,
                    core=core, probe=probe, records=records, assistive=assistive,
                    environment=environment, evidence=evidence,
                    caller=client.window, capture=capture)
            elif args.clipboard:
                clipboard_flow(args, view, core, probe, records, assistive,
                    environment, native, evidence, client.window, capture)
            elif args.browser_only:
                browser_flow(args, runtime, view, core, probe, assistive,
                    environment, evidence, client.window, capture)
            elif args.panel_only:
                panel_flow(view, core, probe, evidence, client.window, capture)
            else:
                view.chord('F12')
                opened = view.wait('Desktop settings')
                evidence['settings_window'] = opened
                # No test command or Xlib call selects the newly opened Form.
                try:
                    wait_for_predicate('settings automatically receives keyboard focus',
                        lambda: view.within(opened), time.monotonic() + 3, process=core)
                finally:
                    evidence['focus_samples'].append({'phase': 'settings mapped',
                        'focus': view.focus(), 'settings': opened,
                        'inside': view.within(opened)})
                evidence['checks'].append('keyboard invocation automatically focuses settings')
                if not args.focus_only:
                    evidence['settings_capture'] = capture()
                    if assistive:
                        evidence['settings_semantics'] = assistive.record('Desktop settings')
                focus_return(view, core, evidence, 'Desktop settings', client.window)
                evidence['checks'].append('keyboard Escape closes and restores caller')
                if not args.focus_only:
                    settings_menu_flow(view, core, records, evidence, client.window)
                    view.chord('F12')
                    opened = view.wait('Desktop settings')
                    wait_for_predicate('reopened settings automatically focused',
                        lambda: view.within(opened), time.monotonic() + 3, process=core)
                    pages = [('F11', 'Desktop component defaults'),
                             ('F9', 'Launcher settings'), ('F10', 'Form settings'),
                             ('F8', 'Desktop component defaults')]
                    evidence['component_pages'] = []
                    for shortcut, title in pages:
                        view.key(shortcut)
                        current = view.wait(title)
                        wait_for_predicate('nested ' + title + ' owns keyboard focus',
                            lambda: view.within(current), time.monotonic() + 3, process=core)
                        evidence['component_pages'].append({'key': shortcut, 'title': title,
                            'window': current, 'focus': view.focus()})
                    view.key('Escape')
                    wait_for_predicate('component editor closes and returns to caller',
                        lambda: view.named('Desktop component defaults') is None and
                        view.focus() == client.window, time.monotonic() + 5, process=core)
                    evidence['checks'].append('nested component pages retain keyboard operation and return')
            evidence['status'] = 'passed'
        except BaseException as failure:
            evidence['status'] = 'failed'
            evidence['failures'].append({'type': type(failure).__name__,
                                        'message': str(failure)})
            raise
        finally:
            if assistive:
                assistive.close()
            if errors:
                errors.close_display()
            elif client:
                client.close()
            for process in reversed(runtime.processes):
                process.close(time.monotonic() + 3)
            evidence['children_after_cleanup'] = {p.name: p.poll()
                for p in runtime.processes}
            for directory in (runtime.root / 'probe', runtime.root / 'user',
                              runtime.root / 'native-records'):
                if directory.exists():
                    shutil.copytree(directory, out / directory.name)
            for path in runtime.root.iterdir():
                if path.is_file() and (path.suffix == '.log' or path.name == 'config'):
                    shutil.copy2(path, out / path.name)
            private = runtime.root / 'clip'
            if private.exists():
                for path in private.iterdir():
                    if path.is_file() and (path.name.startswith('control-result-') or
                            path.name in ('source-observations.json', 'requests.jsonl', 'result.json')):
                        shutil.copy2(path, out / path.name)
            evidence['privacy'] = {'payload_pattern_in_transcripts': any(
                pattern in path.read_bytes() for pattern in CLIPBOARD_PATTERNS
                for path in out.rglob('*') if path.is_file() and path.suffix in ('.log', '.jsonl'))}
            os.environ.clear()
            os.environ.update(previous_environment)
            (out / 'evidence.json').write_text(json.dumps(evidence, indent=2) + '\n')
    assert not evidence.get('observer_unexpected_x_errors'), evidence
    assert not evidence['privacy']['payload_pattern_in_transcripts'], evidence
    print('native control continuity ' + profile + ' passed')



def choice_keyboard(args, profile):
    """Actual native key input and independent substitutions, no assistive actions."""
    out = args.artifacts_dir.resolve() / profile
    out.mkdir(parents=True, exist_ok=False)
    module = (args.form or args.build / 'modules/FvwmForm/FvwmForm').resolve()
    evidence = {'status': 'failed', 'profile': profile,
        'scope': 'native Choice Tab/Space order; initial direct Form focus only',
        'module_sha256': digest(module), 'samples': [], 'failures': []}
    with HarnessRuntime(prefix='fvwm-choice-keyboard-') as runtime:
        connection = process = None
        descriptors = []
        try:
            _, display = start_display_server(runtime, 'Xvfb',
                ['Xvfb', '-screen', '0', '1200x900x24', '-noreset'],
                'xserver.log', time.monotonic() + 10)
            environment = runtime.environment({'DISPLAY': display,
                'LC_ALL': 'C.UTF-8', 'LANG': 'C.UTF-8', 'XMODIFIERS': '@im=none'})
            x, xt, connection = xlib(display)
            incoming, producer = os.pipe()
            consumer, outgoing = os.pipe()
            descriptors = [incoming, producer, consumer, outgoing]
            process = runtime.start('form', [str(module), str(outgoing),
                str(incoming), '/dev/null', '0', '0', 'ChoiceKeyboard'],
                'form.log', environment=environment, pass_fds=(incoming, outgoing))
            for fd in (incoming, outgoing):
                os.close(fd)
                descriptors.remove(fd)
            transport = FormPipe(consumer)
            transport.receive(lambda: any('Send_ConfigInfo' in c for c in transport.commands))
            os.write(producer, packet(1 << 18, (0, 0, 0), '*FvwmFormDefaultRead y'))
            os.write(producer, packet(1 << 19))
            transport.receive(lambda: sum('Send_ConfigInfo' in c for c in transport.commands) >= 2)
            font = 'xft:DejaVu Sans Mono:size=18' if profile == 'classic-large' else 'xft:DejaVu Sans:size=12'
            foreground, background = ('#222222', '#efeadc') if profile == 'dune-light' else ('#e7e9ed', '#20252b')
            if profile == 'classic-large':
                foreground, background = 'black', '#d9d9d9'
            config = ['Title "Choice keyboard continuity"', 'Position 20 20',
                'Font ' + font, 'InputFont ' + font,
                'Fore ' + foreground, 'Back ' + background,
                'ItemFore ' + foreground, 'ItemBack ' + background,
                'Line left', 'Text "First"', 'Input first 8 "one"',
                'Line left', 'Selection mode single',
                'Choice alpha alpha on "Alpha"', 'Choice beta beta off "Beta"',
                'Line left', 'Selection flags multiple',
                'Choice remember yes off "Remember"',
                'Line left', 'Text "Last"', 'Input last 8 "two"',
                'Line left', 'Button continue "Observe (F12)" F12',
                'Command Nop choice-values x$(first:Base64) x$(last:Base64) '
                    'x$(mode:Base64) x$(flags:Base64)']
            for line in config:
                os.write(producer, packet(1 << 18, (0, 0, 0), '*ChoiceKeyboard' + line))
            os.write(producer, packet(1 << 19))
            transport.receive(lambda: 'NOP FINISHED STARTUP' in transport.commands)
            shown = wait_for_predicate('Choice keyboard Form',
                lambda: find_frame(x, connection, 'Choice keyboard continuity'),
                time.monotonic() + 5, process=process)
            # Establish one native destination. Unlike the continuity test, this
            # isolated component scene does not claim automatic WM focus entry.
            x.XSetInputFocus(connection, shown, 1, 0)
            x.XSync(connection, 0)

            def key(symbol, shift=False):
                code = x.XKeysymToKeycode(connection, symbol)
                modifier = x.XKeysymToKeycode(connection, 0xffe1)
                assert code and (modifier or not shift)
                if shift:
                    assert xt.XTestFakeKeyEvent(connection, modifier, 1, 0)
                for down in (1, 0):
                    assert xt.XTestFakeKeyEvent(connection, code, down, 0)
                if shift:
                    assert xt.XTestFakeKeyEvent(connection, modifier, 0, 0)
                x.XSync(connection, 0)

            def sample(label, wanted):
                prefix = 'Nop choice-values '
                before = sum(c.startswith(prefix) for c in transport.commands)
                key(0xffc9)
                transport.receive(lambda: sum(c.startswith(prefix) for c in transport.commands) > before)
                raw = [c for c in transport.commands if c.startswith(prefix)][-1]
                values = [base64.urlsafe_b64decode(v[1:] + '===').decode()
                          for v in raw[len(prefix):].split()]
                value = {'label': label, 'native_command': raw,
                         'actual': values, 'expected': wanted}
                evidence['samples'].append(value)
                assert values == wanted, value

            sample('initial', ['one', 'two', 'alpha', ''])
            key(0xff09)
            key(ord(' '))
            sample('Tab reaches Alpha; Space leaves its single choice selected',
                   ['one', 'two', 'alpha', ''])
            key(0xff09)
            key(ord(' '))
            sample('next Tab reaches Beta; Space changes single selection',
                   ['one', 'two', 'beta', ''])
            key(0xff09)
            key(ord(' '))
            sample('next Tab reaches Remember; Space toggles checkbox',
                   ['one', 'two', 'beta', 'yes'])
            key(0xff09)
            key(ord('x'))
            sample('next Tab reaches Last input', ['one', 'xtwo', 'beta', 'yes'])
            key(0xff09, shift=True)
            key(ord(' '))
            sample('Shift-Tab returns to Remember and toggles it off',
                   ['one', 'xtwo', 'beta', ''])
            key(0xff09, shift=True)
            key(0xff09, shift=True)
            key(ord(' '))
            sample('reverse traversal reaches Alpha', ['one', 'xtwo', 'alpha', ''])
            if args.capture:
                result = subprocess.run([str(args.capture.resolve()), str(out / 'capture')],
                    env=environment, capture_output=True, text=True, timeout=15)
                assert result.returncode == 0, result.stderr
                evidence['capture'] = result.stdout.strip()
            evidence['status'] = 'passed'
        except BaseException as failure:
            evidence['failures'].append({'type': type(failure).__name__, 'message': str(failure)})
            raise
        finally:
            if connection:
                x.XCloseDisplay(connection)
            if process:
                process.close(time.monotonic() + 3)
                evidence['form_exit'] = process.poll()
            for fd in descriptors:
                os.close(fd)
            for p in runtime.processes:
                if p.log_path.exists():
                    shutil.copy2(p.log_path, out / p.log_path.name)
            (out / 'evidence.json').write_text(json.dumps(evidence, indent=2) + '\n')
    assert evidence['form_exit'] == 0


def main():
    if len(sys.argv) > 1 and sys.argv[1] == '--selection-source':
        return selection_source(sys.argv[2:])
    if len(sys.argv) > 3 and sys.argv[1] == '--proxy':
        return module_proxy(sys.argv[2], sys.argv[3], sys.argv[4:])
    if len(sys.argv) > 1 and sys.argv[1] == '--probe':
        module_probe(sys.argv[2:])
        return 0
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    parser.add_argument('--build', type=Path, required=True)
    parser.add_argument('--desktop', type=Path)
    parser.add_argument('--worker', type=Path)
    parser.add_argument('--form', type=Path)
    parser.add_argument('--artifacts-dir', type=Path, required=True)
    parser.add_argument('--profiles', nargs='+', choices=PROFILES,
                        default=['slate-dark'])
    parser.add_argument('--focus-only', action='store_true',
        help='only keyboard settings entry, focus and return')
    parser.add_argument('--atspi', action='store_true')
    parser.add_argument('--launcher', type=Path,
                        default=Path('/usr/libexec/at-spi-bus-launcher'))
    parser.add_argument('--capture', type=Path)
    parser.add_argument('--clipboard', action='store_true')
    parser.add_argument('--choice-only', action='store_true')
    parser.add_argument('--browser-only', action='store_true')
    parser.add_argument('--browser', type=Path)
    parser.add_argument('--panel-only', action='store_true')
    parser.add_argument('--clipboard-fixture', type=Path)
    parser.add_argument('--clipboard-capture', type=Path)
    parser.add_argument('--clipboard-cli', type=Path)
    args = parser.parse_args()
    if sum((args.focus_only, args.clipboard, args.choice_only, args.browser_only, args.panel_only)) > 1:
        parser.error('select only one focused mode')
    if args.atspi and len(args.profiles) > 1:
        # libatspi caches its bus/root globally even after exit. A private bus
        # per theme needs a fresh client process, not an inherited dead root.
        arguments = sys.argv[1:]
        if '--profiles' in arguments:
            start = arguments.index('--profiles')
            end = start + 1
            while end < len(arguments) and not arguments[end].startswith('--'):
                end += 1
            arguments = arguments[:start] + arguments[end:]
        for profile in args.profiles:
            result = subprocess.run([sys.executable, str(Path(__file__).resolve()),
                *arguments, '--profiles', profile], check=False)
            if result.returncode:
                return result.returncode
        return 0
    for profile in args.profiles:
        if args.choice_only:
            choice_keyboard(args, profile)
        else:
            run(args, profile)
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
