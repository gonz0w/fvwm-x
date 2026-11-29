#!/usr/bin/env python3
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; either version 2, or any later version.
"""External Hangul/XTest diagnosis or uninstrumented Form value checks."""
import argparse
import base64
import ctypes as C
import ctypes.util
import hashlib
import json
import os
from pathlib import Path
import selectors
import shutil
import signal
import struct
import subprocess
import time

from colorset_live import WindowAttributes
from live_x_harness import HarnessRuntime, start_display_server, wait_for_predicate
from script_transport_live import packet, WORD


LIMIT = 1024 * 1024
WIRE_LIMIT = 16 * LIMIT


def json_records(path):
    if not path.exists():
        return []
    with path.open('rb') as stream:
        data = stream.read(LIMIT + 1)
    if len(data) > LIMIT:
        raise RuntimeError(f'diagnostic log exceeds bound: {path.name}')
    # A regular-file producer may be between writes; only consume whole lines.
    return [json.loads(line) for line in data.split(b'\n')[:-1] if line]


def process_state(process):
    result = {'pid': process.pid, 'returncode': process.poll()}
    for name, limit in (('status', 8192), ('wchan', 256), ('stack', 4096)):
        try:
            with Path(f'/proc/{process.pid}/{name}').open('rb') as stream:
                result[name] = stream.read(limit).decode(errors='replace')
        except OSError as error:
            result[name] = f'unavailable: {error}'
    return result


def remote(environment, options):
    result = subprocess.run(['fcitx5-remote'] + options, env=environment,
                            capture_output=True, text=True, timeout=2)
    if result.returncode != 0:
        raise RuntimeError(f'fcitx5-remote {options}: {result.stderr}')
    return result.stdout.strip()


def external_hangul(runtime, environment):
    """Own the provider configuration; root style is intentional for isolation."""
    config = runtime.root / 'config' / 'fcitx5'
    (config / 'conf').mkdir(parents=True)
    (config / 'conf' / 'xim.conf').write_text('UseOnTheSpot=False\n')
    (config / 'profile').write_text(
        '[Groups/0]\nName=Default\nDefault Layout=us\nDefaultIM=hangul\n'
        '[Groups/0/Items/0]\nName=keyboard-us\nLayout=\n'
        '[Groups/0/Items/1]\nName=hangul\nLayout=\n'
        '[GroupOrder]\n0=Default\n')
    run = runtime.root / 'run'
    run.mkdir(mode=0o700)
    address = 'unix:path=' + str(run / 'bus')
    environment.update({'HOME': str(runtime.root),
        'XDG_CONFIG_HOME': str(config.parent),
        'XDG_DATA_HOME': str(runtime.root / 'data'),
        'XDG_CACHE_HOME': str(runtime.root / 'cache'),
        'XDG_RUNTIME_DIR': str(run), 'DBUS_SESSION_BUS_ADDRESS': address,
        'XMODIFIERS': '@im=fcitx'})
    bus = runtime.start('ime-bus', ['dbus-daemon', '--session', '--nofork',
        '--address=' + address], 'ime-bus.log', environment=environment)
    wait_for_predicate('private IME bus', lambda: (run / 'bus').exists(),
                       time.monotonic() + 3, process=bus)
    provider = runtime.start('fcitx', ['fcitx5', '-D', '--disable', 'all',
        '--enable', 'keyboard,xcb,xim,hangul,dbus,classicui',
        '--verbose', 'key_trace=5'], 'fcitx.log', environment=environment)
    wait_for_predicate('Fcitx service', lambda:
        remote(environment, []) in {'0', '1', '2'},
        time.monotonic() + 3, process=provider)
    return provider


class FormPipe:
    def __init__(self, descriptor):
        self.descriptor = descriptor
        os.set_blocking(descriptor, False)
        self.buffer = bytearray()
        self.commands = []

    def receive(self, predicate):
        deadline = time.monotonic() + 3
        with selectors.DefaultSelector() as ready:
            ready.register(self.descriptor, selectors.EVENT_READ)
            while not predicate():
                left = deadline - time.monotonic()
                if left <= 0 or not ready.select(left):
                    raise RuntimeError('Form transport deadline expired')
                data = os.read(self.descriptor, 65536)
                if not data:
                    raise RuntimeError('Form transport closed')
                self.buffer.extend(data)
                if len(self.buffer) > LIMIT:
                    raise RuntimeError('Form transport exceeds bound')
                while len(self.buffer) >= 2 * WORD:
                    _, length = struct.unpack('@LL', self.buffer[:2 * WORD])
                    if length > 20000:
                        raise RuntimeError('invalid Form command length')
                    size = 3 * WORD + length
                    if len(self.buffer) < size:
                        break
                    self.commands.append(bytes(
                        self.buffer[2 * WORD:2 * WORD + length]).decode())
                    del self.buffer[:size]


def xlib(display):
    libraries = [ctypes.util.find_library(name) for name in ('X11', 'Xtst')]
    if not all(libraries):
        raise RuntimeError('X11 and Xtst shared libraries are required')
    x, xt = (C.CDLL(name) for name in libraries)
    P, W = C.c_void_p, C.c_ulong
    signatures = {
        'XOpenDisplay': ([C.c_char_p], P),
        'XDefaultRootWindow': ([P], W),
        'XKeysymToKeycode': ([P, W], C.c_uint),
        'XQueryTree': ([P, W, C.POINTER(W), C.POINTER(W),
            C.POINTER(C.POINTER(W)), C.POINTER(C.c_uint)], C.c_int),
        'XFetchName': ([P, W, C.POINTER(P)], C.c_int),
        'XFree': ([P], C.c_int),
        'XGetWindowAttributes': ([P, W, C.POINTER(WindowAttributes)], C.c_int),
        'XSetInputFocus': ([P, W, C.c_int, W], C.c_int),
        'XGetInputFocus': ([P, C.POINTER(W), C.POINTER(C.c_int)], C.c_int),
        'XInternAtom': ([P, C.c_char_p, C.c_int], W),
        'XGetSelectionOwner': ([P, W], W),
        'XTranslateCoordinates': ([P, W, W, C.c_int, C.c_int,
            C.POINTER(C.c_int), C.POINTER(C.c_int), C.POINTER(W)], C.c_int),
        'XSync': ([P, C.c_int], C.c_int),
        'XCloseDisplay': ([P], C.c_int),
    }
    for name, (arguments, result) in signatures.items():
        getattr(x, name).argtypes = arguments
        getattr(x, name).restype = result
    xt.XTestFakeKeyEvent.argtypes = [P, C.c_uint, C.c_int, W]
    xt.XTestFakeKeyEvent.restype = C.c_int
    xt.XTestFakeMotionEvent.argtypes = [P, C.c_int, C.c_int, C.c_int, W]
    xt.XTestFakeMotionEvent.restype = C.c_int
    xt.XTestFakeButtonEvent.argtypes = [P, C.c_uint, C.c_int, W]
    xt.XTestFakeButtonEvent.restype = C.c_int
    connection = x.XOpenDisplay(display.encode())
    if not connection:
        raise RuntimeError('cannot connect to private X server')
    return x, xt, connection


def find_frame(x, connection, title):
    W, P = C.c_ulong, C.c_void_p
    root, parent, count = W(), W(), C.c_uint()
    children = C.POINTER(W)()
    if not x.XQueryTree(connection, x.XDefaultRootWindow(connection),
        C.byref(root), C.byref(parent), C.byref(children), C.byref(count)):
        return None
    try:
        for window in children[:count.value]:
            name = P()
            if x.XFetchName(connection, window, C.byref(name)) and name:
                try:
                    if C.string_at(name) == title.encode():
                        return window
                finally:
                    x.XFree(name)
    finally:
        if children:
            x.XFree(children)
    return None


def stop_reference(process):
    if process.poll() is None:
        try:
            process.stdin.write(b'quit\n')
            process.stdin.flush()
            process.wait(timeout=1)
        except (BrokenPipeError, subprocess.TimeoutExpired):
            os.killpg(process.pid, signal.SIGTERM)
            try:
                process.wait(timeout=1)
            except subprocess.TimeoutExpired:
                os.killpg(process.pid, signal.SIGKILL)
                process.wait(timeout=1)
    process.stdin.close()


def input_controls(x, connection, shown):
    """Resolve this fixed startup schema; geometry only validates that schema."""
    W = C.c_ulong
    root, parent, count = W(), W(), C.c_uint()
    children = C.POINTER(W)()
    if not x.XQueryTree(connection, shown, C.byref(root), C.byref(parent),
                        C.byref(children), C.byref(count)):
        raise RuntimeError('cannot query Form input controls')
    try:
        controls = list(children[:count.value])
    finally:
        if children:
            x.XFree(children)
    # As in form_input_continuity_live.py, siblings retain creation order:
    # first Input, second Input, Restart and Observe. This fixture never
    # raises/replaces individual controls or adds dynamic children.
    if len(controls) != 4:
        raise RuntimeError(f'unexpected Form control schema: {controls}')
    inputs = []
    for name, window in zip(('first', 'second'), controls[:2]):
        attributes = WindowAttributes()
        if not x.XGetWindowAttributes(connection, window, C.byref(attributes)):
            raise RuntimeError('cannot inspect input control geometry')
        inputs.append({'name': name, 'window': window,
            'x': attributes.x, 'y': attributes.y, 'width': attributes.width,
            'height': attributes.height, 'map_state': attributes.map_state})
    if (inputs[0]['width'] != inputs[1]['width'] or
        inputs[0]['height'] != inputs[1]['height'] or
        inputs[0]['y'] >= inputs[1]['y'] or
        any(i['width'] <= 0 or i['height'] <= 0 or i['map_state'] != 2
            for i in inputs)):
        raise RuntimeError(f'input geometry violates fixed schema: {inputs}')
    return inputs


def run(args):
    out = args.artifacts_dir.resolve()
    out.mkdir(parents=True, exist_ok=True)
    if any((out / name).exists() for name in
           ('evidence.json', 'xim-trace.jsonl', 'reference.jsonl', 'form.log',
            'xtrace.log', 'xrecord.jsonl')):
        raise RuntimeError('use a new fixture evidence directory')
    target = (args.module or args.reference).resolve()
    shim = args.shim.resolve() if args.shim else None
    proxy = args.xtrace.resolve() if args.xtrace else None
    recorder = args.record_helper.resolve() if args.record_helper else None
    evidence = {'status': 'failed', 'locale': args.locale,
        'input_method': '@im=fcitx', 'provider': 'fcitx5/Hangul',
        'style': 'root (UseOnTheSpot=False)', 'input': 'XTest press/release',
        'target': str(target), 'mode': 'form' if args.module else 'reference',
        'instrumented': shim is not None or recorder is not None,
        'target_preload': shim is not None, 'keys': [], 'observations': []}
    if args.acceptance or args.withdraw_only:
        evidence.update({'qualification': ('instrumented withdrawal diagnostic'
            if args.withdraw_only and shim else 'passive withdrawal diagnostic'
            if args.withdraw_only and recorder else 'uninstrumented withdrawal values'
            if args.withdraw_only else 'instrumented full-sequence diagnostic'
            if args.acceptance and shim else 'passive full-sequence diagnostic'
            if args.acceptance and recorder else 'uninstrumented committed values'
            if args.acceptance else 'instrumented withdrawal diagnostic'),
            'key_cadence_seconds': 0.15, 'observer_settle_seconds': 0.25,
            'timing_assumption': 'human cadence permits asynchronous IM delivery; '
                'settling is not a protocol completion barrier',
            'preedit_paint': 'not verified'})
    if args.withdraw_only:
        evidence['scenario'] = 'withdraw-only'
        evidence['pending_settle_seconds'] = 0.25
    record_process = None
    record_monitor_active = False
    record_offset = 0
    record_pending = bytearray()
    record_complete = False

    def record_check():
        nonlocal record_offset, record_pending, record_complete
        path = out / 'xrecord.jsonl'
        if not recorder or not path.exists():
            return
        if path.stat().st_size > WIRE_LIMIT:
            raise RuntimeError('XRecord output exceeded the 16 MiB cap')
        with path.open('rb') as stream:
            stream.seek(record_offset)
            data = stream.read(WIRE_LIMIT + 1 - record_offset)
        record_offset += len(data)
        record_pending.extend(data)
        lines = record_pending.split(b'\n')
        record_pending = bytearray(lines.pop())
        for line in lines:
            if len(line) > 16384:
                raise RuntimeError('XRecord JSON block exceeded its bound')
            record = json.loads(line)
            if record.get('event') == 'truncated':
                raise RuntimeError('XRecord explicitly truncated: ' +
                                   record.get('reason', 'unknown limit'))
            if record.get('event') == 'incomplete':
                raise RuntimeError('XRecord observer reported an incomplete tail')
            if record.get('event') == 'complete' and record.get('end_of_data'):
                record_complete = True
        if len(record_pending) > 16384:
            raise RuntimeError('XRecord partial JSON block exceeded its bound')
        if record_monitor_active and record_process.poll() is not None:
            raise RuntimeError(f'XRecord observer exited: {record_process.poll()}')

    def trace_records():
        record_check()
        if proxy and (out / 'xtrace.log').exists():
            if (out / 'xtrace.log').stat().st_size > WIRE_LIMIT:
                raise RuntimeError('xtrace wire log exceeded the 16 MiB cap')
        records = json_records(out / 'xim-trace.jsonl') if shim else []
        if any(r.get('event') == 'truncated' for r in records):
            raise RuntimeError('XIM protocol trace reached its explicit cap')
        return records

    def phase(name):
        evidence['current_case'] = name
        evidence.setdefault('phases', []).append({'phase': name,
            'monotonic': time.monotonic(), 'last_trace_seq': max(
                (r.get('seq', 0) for r in trace_records()), default=0),
            'wire_bytes': (out / 'xtrace.log').stat().st_size
                if (out / 'xtrace.log').exists() else 0,
            'record_bytes': (out / 'xrecord.jsonl').stat().st_size
                if (out / 'xrecord.jsonl').exists() else 0})

    passed_status = ('passed diagnostic' if args.withdraw_only and shim
        else 'passed passive withdrawal diagnostic' if args.withdraw_only and recorder
        else 'passed acceptance' if args.withdraw_only and args.acceptance
        else 'passed instrumented full diagnostic'
        if args.acceptance and shim else 'passed passive full diagnostic'
        if args.acceptance and recorder else 'passed acceptance'
        if args.acceptance else 'passed diagnostic')
    reference = form = provider = connection = server = None
    descriptors, streams = [], []
    with HarnessRuntime(prefix='fvwm-ime-isolation-') as runtime:
        try:
            for name, path in (('target', target), ('shim', shim), ('xtrace', proxy),
                ('record_helper', recorder),
                ('driver', Path(__file__)),
                ('trace_source', Path(__file__).with_name('xim_trace.c')),
                ('reference_source', Path(__file__).with_name('xim_reference.c'))):
                if path is not None:
                    evidence[name + '_sha256'] = hashlib.sha256(
                        path.read_bytes()).hexdigest()
            version = subprocess.run(['fcitx5', '--version'], capture_output=True,
                                     text=True, timeout=2)
            evidence['provider_version'] = (version.stdout + version.stderr).strip()
            provider_binary = Path(shutil.which('fcitx5')).resolve()
            evidence['provider_binary_sha256'] = hashlib.sha256(
                provider_binary.read_bytes()).hexdigest()
            server, display = start_display_server(runtime, 'Xvfb',
                ['Xvfb', '-screen', '0', '800x600x24', '-noreset'],
                'xserver.log', time.monotonic() + 3)
            evidence['display'] = display
            environment = runtime.environment({'DISPLAY': display,
                'LC_ALL': args.locale, 'LANG': args.locale})
            provider = external_hangul(runtime, environment)
            x, xt, connection = xlib(display)
            atom = x.XInternAtom(connection, b'@server=fcitx', 0)
            wait_for_predicate('XIM selection owner', lambda:
                x.XGetSelectionOwner(connection, atom),
                time.monotonic() + 3, process=provider)
            if recorder:
                record_process = runtime.start('xrecord', [str(recorder),
                    '--display', display, '--output', str(out / 'xrecord.jsonl')],
                    'xrecord-helper.log', environment=environment)

                def record_ready():
                    path = out / 'xrecord.jsonl'
                    if not path.exists():
                        return None
                    with path.open('rb') as stream:
                        line = stream.readline(16384)
                    if not line.endswith(b'\n'):
                        return None
                    record = json.loads(line)
                    if record.get('event') != 'ready':
                        raise RuntimeError('XRecord did not start with ready JSON')
                    return record

                evidence['record_ready'] = wait_for_predicate('XRecord ready',
                    record_ready, time.monotonic() + 3, process=record_process)
                record_monitor_active = True
            child_environment = dict(environment)
            if shim:
                child_environment.update(LD_PRELOAD=str(shim),
                    FVWM_XIM_TRACE_FILE=str(out / 'xim-trace.jsonl'))
            if args.reference:
                stdout = (out / 'reference.jsonl').open('xb')
                stderr = (out / 'reference.log').open('xb')
                streams.extend((stdout, stderr))
                reference = subprocess.Popen([str(target)], stdin=subprocess.PIPE,
                    stdout=stdout, stderr=stderr, env=child_environment,
                    start_new_session=True)
                wait_for_predicate('reference ready', lambda: any(
                    r.get('event') == 'ready' for r in
                    json_records(out / 'reference.jsonl')), time.monotonic() + 3)
                title = 'XimReference'
            else:
                incoming, producer = os.pipe()
                consumer, outgoing = os.pipe()
                descriptors.extend((incoming, producer, consumer, outgoing))
                target_argv = [str(target), str(outgoing), str(incoming),
                    '/dev/null', '0', '0', 'FormImeIsolation']
                if proxy:
                    fake = next((f':{number}' for number in range(120, 200)
                        if not os.path.lexists(f'/tmp/.X11-unix/X{number}') and
                        not os.path.lexists(f'/tmp/.X{number}-lock')), None)
                    if fake is None:
                        raise RuntimeError('no free diagnostic proxy display')
                    # The proxy must not compete with Form for the shim's
                    # O_EXCL trace file. env applies preload only to Form,
                    # preserving the fake DISPLAY installed by xtrace.
                    target_argv = [str(proxy), '-n', '-s', '-d', display,
                        '-D', fake, '-o', str(out / 'xtrace.log'), '--',
                        '/usr/bin/env', 'LD_PRELOAD=' + str(shim),
                        'FVWM_XIM_TRACE_FILE=' + str(out / 'xim-trace.jsonl')
                        ] + target_argv
                    child_environment = dict(environment)
                    evidence['proxy_wrapper'] = {'path': str(proxy),
                        'real_display': display, 'fake_display': fake,
                        'argv': target_argv, 'wire_log_limit_bytes': WIRE_LIMIT,
                        'display_allocation': 'first absent socket/lock; '
                            'xtrace bind owns reservation, races fail'}
                form = runtime.start('form', target_argv,
                    'form.log', environment=child_environment,
                    pass_fds=(incoming, outgoing))
                for descriptor in (incoming, outgoing):
                    os.close(descriptor)
                    descriptors.remove(descriptor)
                transport = FormPipe(consumer)
                transport.receive(lambda: any('Send_ConfigInfo' in c
                                             for c in transport.commands))
                os.write(producer, packet(1 << 18, (0, 0, 0),
                                         '*FvwmFormDefaultRead y'))
                os.write(producer, packet(1 << 19))
                transport.receive(lambda: sum('Send_ConfigInfo' in c
                                              for c in transport.commands) >= 2)
                config = ['Position 0', 'InputFont fixed', 'Line left',
                    'Input first 12 ""', 'Line left', 'Input second 12 ""',
                    'Line left', 'Button restart "Restart" F11',
                    'Command Nop ime-restarted', 'Button continue "Observe" F12',
                    'Command Nop ime-values x$(first:Base64) x$(second:Base64)']
                for line in config:
                    os.write(producer, packet(1 << 18, (0, 0, 0),
                                             '*FormImeIsolation' + line))
                os.write(producer, packet(1 << 19))
                transport.receive(lambda: 'NOP FINISHED STARTUP'
                                  in transport.commands)
                title = 'FormImeIsolation'
            shown = wait_for_predicate(title, lambda:
                find_frame(x, connection, title), time.monotonic() + 3)
            attributes = WindowAttributes()
            wait_for_predicate('mapped target', lambda:
                x.XGetWindowAttributes(connection, shown, C.byref(attributes))
                and attributes.map_state == 2, time.monotonic() + 3)
            def focus(destination):
                x.XSetInputFocus(connection, destination, 1, 0)
                x.XSync(connection, 0)

                def focused():
                    window, revert = C.c_ulong(), C.c_int()
                    x.XGetInputFocus(connection, C.byref(window), C.byref(revert))
                    return window.value == destination

                wait_for_predicate('requested focus', focused,
                                   time.monotonic() + 3)

            focus(shown)

            def key(symbol):
                code = x.XKeysymToKeycode(connection, symbol)
                if not code:
                    raise RuntimeError(f'no keycode for keysym {symbol:x}')
                evidence['keys'].append({'keysym': symbol, 'keycode': code,
                    'monotonic': time.monotonic()})
                for down in (1, 0):
                    if not xt.XTestFakeKeyEvent(connection, code, down, 0):
                        raise RuntimeError('XTest key injection failed')
                x.XSync(connection, 0)
                if args.acceptance or args.withdraw_only:
                    time.sleep(0.15)
                trace_records()

            def barrier(hex_value, after=0):
                def found():
                    records = trace_records()
                    return next((r for r in records
                        if r.get('seq', 0) > after and
                        r.get('event') == 'lookup_exit' and
                        r.get('hex') == hex_value and r.get('status') in (2, 4)),
                        None)
                result = wait_for_predicate('nondestructive lookup ' + hex_value,
                    found, time.monotonic() + 3)
                evidence['observations'].append({'lookup_barrier': result})

            def snapshot(expected):
                if reference:
                    previous = sum(r.get('event') == 'snapshot' for r in
                                   json_records(out / 'reference.jsonl'))
                    reference.stdin.write(b'snapshot\n')
                    reference.stdin.flush()
                    records = wait_for_predicate('reference snapshot', lambda:
                        [r for r in json_records(out / 'reference.jsonl')
                         if r.get('event') == 'snapshot'][previous:],
                        time.monotonic() + 3)
                    values = [bytes.fromhex(records[-1]['valuehex']).decode()]
                else:
                    if args.acceptance or args.withdraw_only:
                        time.sleep(0.25)
                    previous = sum(c.startswith('Nop ime-values ')
                                   for c in transport.commands)
                    key(0xffc9)
                    transport.receive(lambda: sum(c.startswith('Nop ime-values ')
                        for c in transport.commands) > previous)
                    raw = [c for c in transport.commands
                           if c.startswith('Nop ime-values ')][-1]
                    values = [base64.urlsafe_b64decode(v[1:] + '===').decode()
                              for v in raw[len('Nop ime-values '):].split()]
                evidence['observations'].append({'expected': expected,
                    'actual': values, 'actual_hex': [v.encode().hex()
                    for v in values], 'case': evidence.get('current_case')})
                if values != expected:
                    raise RuntimeError(f'committed values {values} != {expected}')
                trace_records()

            def deactivate():
                remote(environment, ['-c'])
                wait_for_predicate('inactive provider', lambda:
                    remote(environment, []) == '1', time.monotonic() + 3,
                    process=provider)

            def activate():
                remote(environment, ['-s', 'hangul'])
                remote(environment, ['-o'])
                wait_for_predicate('focused Hangul engine', lambda:
                    remote(environment, []) == '2' and
                    remote(environment, ['-n']) == 'hangul',
                    time.monotonic() + 3, process=provider)
                evidence['provider_active'] = {'status': remote(environment, []),
                    'engine': remote(environment, ['-n'])}

            def restart():
                before = transport.commands.count('Nop ime-restarted')
                key(0xffc8)
                transport.receive(lambda: transport.commands.count(
                    'Nop ime-restarted') > before)

            def pending():
                key(ord('r'))
                key(ord('k'))

            def click_input(control):
                root_x, root_y, child = C.c_int(), C.c_int(), C.c_ulong()
                if not x.XTranslateCoordinates(connection, control['window'],
                    x.XDefaultRootWindow(connection), control['width'] // 2,
                    control['height'] // 2, C.byref(root_x), C.byref(root_y),
                    C.byref(child)):
                    raise RuntimeError('cannot translate pointer target')
                if not xt.XTestFakeMotionEvent(connection, 0,
                    root_x.value, root_y.value, 0):
                    raise RuntimeError('XTest pointer motion failed')
                for down in (1, 0):
                    if not xt.XTestFakeButtonEvent(connection, 1, down, 0):
                        raise RuntimeError('XTest pointer button failed')
                x.XSync(connection, 0)
                evidence.setdefault('pointer_events', []).append({
                    'control': control, 'root_x': root_x.value,
                    'root_y': root_y.value, 'monotonic': time.monotonic()})
                time.sleep(0.15)

            phase('ASCII control')
            deactivate()
            key(ord('a'))
            if not args.acceptance:
                barrier('61')
            snapshot(['a', ''] if form else ['a'])
            if form:
                restart()
            else:
                key(0xff08)
                wait_for_predicate('reference Backspace applied', lambda: any(
                    r.get('event') == 'backspace' and r.get('valuehex') == ''
                    for r in json_records(out / 'reference.jsonl')),
                    time.monotonic() + 3)
                snapshot([''])
            if args.withdraw_only:
                phase('hide discards pending Hangul')
                activate()
                pending()
                time.sleep(0.25)

                def withdrawal_phase(name):
                    evidence.setdefault('withdrawal_phases', []).append({
                        'phase': name, 'monotonic': time.monotonic(),
                        'last_trace_seq': max((r.get('seq', 0) for r in
                            trace_records()), default=0)})

                withdrawal_phase('before UnMap request')
                os.write(producer, packet(1 << 18, (0, 0, 0),
                    '*FormImeIsolationUnMap'))
                wait_for_predicate('hidden target', lambda:
                    x.XGetWindowAttributes(connection, shown,
                        C.byref(attributes)) and attributes.map_state == 0,
                    time.monotonic() + 3)
                withdrawal_phase('before Map request')
                os.write(producer, packet(1 << 18, (0, 0, 0),
                    '*FormImeIsolationMap'))
                wait_for_predicate('remapped target', lambda:
                    x.XGetWindowAttributes(connection, shown,
                        C.byref(attributes)) and attributes.map_state == 2,
                    time.monotonic() + 3)
                withdrawal_phase('after remap')
                focus(shown)
                deactivate()
                last = max((r.get('seq', 0) for r in
                    trace_records()), default=0)
                key(ord('z'))
                if shim:
                    barrier('7a', last)
                snapshot(['z', ''])
                evidence['status'] = passed_status
                return
            phase('Hangul Return commit')
            activate()
            last = max((r.get('seq', 0) for r in
                        trace_records()), default=0)
            pending()
            key(0xff0d)
            if not args.acceptance:
                barrier('가'.encode().hex(), last)
            snapshot(['가', ''] if form else ['가'])
            if args.acceptance:
                phase('Hangul after Tab owner transition')
                restart()
                deactivate()
                key(0xff09)
                activate()
                pending()
                key(0xff0d)
                snapshot(['', '가'])

                phase('Hangul after pointer owner transition')
                restart()
                deactivate()
                controls = input_controls(x, connection, shown)
                evidence['input_controls'] = controls
                click_input(controls[1])
                activate()
                pending()
                key(0xff0d)
                snapshot(['', '가'])

                phase('Backspace edits pending Hangul')
                restart()
                activate()
                pending()
                key(0xff08)
                key(0xff0d)
                snapshot(['ㄱ', ''])

                phase('restart discards pending Hangul')
                restart()
                activate()
                pending()
                restart()
                deactivate()
                key(ord('z'))
                snapshot(['z', ''])

                phase('focus loss discards pending Hangul')
                restart()
                activate()
                pending()
                focus(x.XDefaultRootWindow(connection))
                time.sleep(0.25)
                focus(shown)
                activate()
                deactivate()
                key(ord('z'))
                snapshot(['z', ''])

                phase('hide discards pending Hangul')
                restart()
                activate()
                pending()
                os.write(producer, packet(1 << 18, (0, 0, 0),
                    '*FormImeIsolationUnMap'))
                wait_for_predicate('hidden target', lambda:
                    x.XGetWindowAttributes(connection, shown,
                        C.byref(attributes)) and attributes.map_state == 0,
                    time.monotonic() + 3)
                os.write(producer, packet(1 << 18, (0, 0, 0),
                    '*FormImeIsolationMap'))
                wait_for_predicate('remapped target', lambda:
                    x.XGetWindowAttributes(connection, shown,
                        C.byref(attributes)) and attributes.map_state == 2,
                    time.monotonic() + 3)
                focus(shown)
                deactivate()
                key(ord('z'))
                snapshot(['z', ''])

                phase('long prefix and Hangul commit')
                restart()
                deactivate()
                prefix = 'abcdefghijklmnopqrstuvwx'
                for character in prefix:
                    key(ord(character))
                activate()
                pending()
                key(0xff0d)
                snapshot([prefix + '가', ''])

                phase('provider loss discards pending Hangul')
                restart()
                activate()
                pending()
                provider.close(time.monotonic() + 2)
                evidence['provider_teardown_returncode'] = provider.poll()
                time.sleep(0.25)
                if form.poll() is not None:
                    raise RuntimeError('Form exited with the input provider')
                key(ord('z'))
                snapshot(['z', ''])
            evidence['status'] = passed_status
        except BaseException as error:
            evidence['failure_monotonic'] = time.monotonic()
            evidence['error'] = f'{type(error).__name__}: {error}'
            evidence['stall_processes'] = {
                p.name: process_state(p.process) for p in runtime.processes}
            if reference:
                evidence['stall_processes']['reference'] = process_state(reference)
            raise
        finally:
            record_monitor_active = False
            evidence['process_status_before_cleanup'] = {
                p.name: p.poll() for p in runtime.processes}
            if reference:
                evidence['process_status_before_cleanup']['reference'] = reference.poll()
                try:
                    stop_reference(reference)
                except (OSError, subprocess.TimeoutExpired) as error:
                    evidence['reference_cleanup_error'] = str(error)
            # Retain the observed result and current logs before any Xlib
            # teardown, whose fatal I/O handler does not unwind Python.
            for p in runtime.processes:
                if p.log_path.exists():
                    shutil.copyfile(p.log_path, out / p.log_path.name)
            (out / 'evidence.json').write_text(
                json.dumps(evidence, indent=2, ensure_ascii=False) + '\n')
            # XCloseDisplay must precede destruction of the owned X server.
            # A dead server is recorded rather than entering Xlib's fatal I/O
            # handler before evidence can be retained.
            if connection and server and server.poll() is None:
                x.XCloseDisplay(connection)
                connection = None
            for p in reversed(runtime.processes):
                try:
                    p.close(time.monotonic() + 2)
                except BaseException as error:
                    evidence.setdefault('cleanup_errors', []).append(str(error))
                if p.log_path.exists():
                    shutil.copyfile(p.log_path, out / p.log_path.name)
            evidence['process_status_after_cleanup'] = {
                p.name: p.poll() for p in runtime.processes}
            exit_failed = False
            if form:
                code = form.poll()
                evidence['module_exit'] = {'returncode': code,
                    'forced_kill': code == -signal.SIGKILL,
                    'observed_process': 'xtrace' if proxy else 'Form',
                    'clean': None if proxy else code == 0,
                    'target_exit': 'not directly observed under proxy'
                        if proxy else 'directly observed'}
                intentional_proxy_stop = (proxy is not None and
                    evidence['process_status_before_cleanup'].get('form') is None
                    and code == -signal.SIGTERM)
                evidence['module_exit']['intentional_proxy_sigterm'] = \
                    intentional_proxy_stop
                if args.acceptance and evidence['status'] == passed_status \
                        and code != 0 and not intentional_proxy_stop:
                    evidence['status'] = 'failed'
                    evidence['error'] = ('xtrace wrapper did not exit cleanly'
                        if proxy else 'Form did not exit cleanly after acceptance')
                    exit_failed = True
            if reference:
                evidence['process_status_after_cleanup']['reference'] = reference.poll()
            config = runtime.root / 'config' / 'fcitx5'
            for name, source in (('fcitx-profile', config / 'profile'),
                                 ('xim.conf', config / 'conf' / 'xim.conf')):
                if source.exists():
                    shutil.copyfile(source, out / name)
            for stream in streams:
                stream.close()
            for descriptor in descriptors:
                os.close(descriptor)
            trace_failed = False
            if proxy:
                wire = out / 'xtrace.log'
                evidence['wire_log'] = {'present': wire.exists(),
                    'bytes': wire.stat().st_size if wire.exists() else None,
                    'limit_bytes': WIRE_LIMIT}
            if recorder:
                path = out / 'xrecord.jsonl'
                evidence['record_log'] = {'present': path.exists(),
                    'bytes': path.stat().st_size if path.exists() else None,
                    'limit_bytes': WIRE_LIMIT,
                    'observer_returncode': record_process.poll()
                        if record_process else None}
            try:
                trace_records()
                if recorder and evidence.get('record_ready') and \
                        (record_process.poll() != 0 or not record_complete or
                         record_pending):
                    raise RuntimeError('XRecord observer did not exit with a '
                                       'complete EndOfData capture')
                if proxy and not (out / 'xtrace.log').exists() and \
                        evidence['status'] == passed_status:
                    raise RuntimeError('xtrace produced no wire log')
            except RuntimeError as error:
                trace_failed = True
                if 'error' in evidence:
                    evidence['prior_error'] = evidence['error']
                evidence.update(status='failed', error=str(error))
            if recorder:
                evidence['record_log']['complete_end_of_data'] = record_complete
            (out / 'evidence.json').write_text(
                json.dumps(evidence, indent=2, ensure_ascii=False) + '\n')
            if exit_failed or trace_failed:
                raise RuntimeError(evidence['error'])


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    target = parser.add_mutually_exclusive_group(required=True)
    target.add_argument('--module', type=Path)
    target.add_argument('--reference', type=Path)
    parser.add_argument('--shim', type=Path)
    parser.add_argument('--xtrace', type=Path,
        help='wrap Form in a wire observer; requires --module and --shim')
    parser.add_argument('--record-helper', type=Path,
        help='separate XRecord observer; accepts full --acceptance without shim')
    parser.add_argument('--acceptance', action='store_true',
        help='full Form sequence; adding --shim makes it diagnostic evidence')
    parser.add_argument('--artifacts-dir', type=Path, required=True)
    parser.add_argument('--locale', default='C.UTF-8')
    parser.add_argument('--withdraw-only', action='store_true',
        help='after ASCII control, isolate pending Hangul hide/remap only')
    options = parser.parse_args()
    if not options.acceptance and not options.shim:
        parser.error('provide --shim for diagnosis or --acceptance for full checks')
    if (options.acceptance or options.withdraw_only) and options.reference:
        parser.error('--acceptance and --withdraw-only require --module')
    if options.xtrace and (not options.module or not options.shim):
        parser.error('--xtrace requires --module and --shim')
    if options.record_helper and (not options.module or options.xtrace):
        parser.error('--record-helper requires --module and excludes --xtrace')
    run(options)
