#!/usr/bin/env python3
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; either version 2, or any later version.
"""Qualify native Input/Choice composition ownership with external Hangul.

Run once in the owner-selected Linux provider environment with --module and a
new --artifacts-dir. --provider-prefix checks the exact staged executable/addon
symlink targets and their private Core/Utils/Config build-library closure.
Hangul must remain the system addon. PATH and FCITX_ADDON_DIRS/FCITX_DATA_DIRS
are inherited unchanged. There is no provider fallback or acceptance retry.

Only initial, test-owned focus follows the actual Form map. All subsequent
ownership changes use native Tab/Shift+Tab, and F12 observes actual configured
Form substitutions. External XIM filtering precedes Form reset: forward Tab
commits Hangul before Choice owns Space. Reverse Shift+Tab may discard pending
text at reset or commit it before forwarding; record that exact branch. Choice
Space must only toggle Remember, and reentry must reacquire composition. This
is not caller-focus, preedit-paint or full IME-profile qualification; use
form_ime_isolation_live.py for the existing ten-case profile.
"""
import argparse
import base64
import ctypes as C
import hashlib
import json
import os
from pathlib import Path
import re
import resource
import time
from types import SimpleNamespace

from colorset_live import WindowAttributes
from form_ime_isolation_live import (FormPipe, LIMIT, external_hangul,
                                     find_frame, process_state, remote, xlib)
from live_x_harness import (HarnessRuntime, start_display_server,
                            wait_for_predicate)
from script_transport_live import packet
from session_x_errors import SessionXErrors


ALIAS = 'FormImeChoice'
PREFIX = 'Nop ime-choice-values '
PROVIDER_ENV = ('PATH', 'FCITX_ADDON_DIRS', 'FCITX_DATA_DIRS')
CONFIG = ['Position 0', 'InputFont fixed', 'Line left', 'Input first 12 ""',
    'Line left', 'Selection options multiple',
    'Choice remember remember off "Remember"', 'Line left',
    'Input second 12 ""', 'Line left', 'Button continue "Observe" F12',
    'Command ' + PREFIX +
    'x$(first:Base64) x$(second:Base64) x$(options:Base64)']


def sha256(path):
    digest = hashlib.sha256()
    with path.open('rb') as stream:
        for chunk in iter(lambda: stream.read(65536), b''):
            digest.update(chunk)
    return digest.hexdigest()


def provider_identity(provider, out, prefix, stage, require_hangul=True):
    """Prove the running provider closure, rather than trusting its version."""
    pid = provider.process.pid
    executable = Path(os.readlink(f'/proc/{pid}/exe')).resolve(strict=True)
    with Path(f'/proc/{pid}/maps').open('rb') as stream:
        maps = stream.read(LIMIT + 1)
    if len(maps) > LIMIT:
        raise RuntimeError('provider maps exceed bound')
    maps_name = f'provider-{stage}.maps'
    (out / maps_name).write_bytes(maps)
    paths = set()
    for line in maps.decode().splitlines():
        fields = line.split(None, 5)
        if len(fields) == 6 and fields[5].startswith('/'):
            paths.add(fields[5])
    required = {
        'xcb': lambda n: n == 'libxcb.so',
        'xim': lambda n: n == 'libxim.so',
        'hangul': lambda n: n == 'libhangul.so',
        'core': lambda n: n.startswith('libFcitx5Core.so'),
        'utils': lambda n: n.startswith('libFcitx5Utils.so'),
        'config': lambda n: n.startswith('libFcitx5Config.so'),
    }
    closure = {}
    for name, matches in required.items():
        candidates = [Path(p).resolve(strict=True) for p in sorted(paths)
                      if matches(Path(p).name)]
        if name == 'hangul' and not require_hangul and not candidates:
            continue  # Fcitx loads the system Hangul addon lazily.
        if len(candidates) != 1:
            raise RuntimeError(f'provider maps need one {name}: {candidates}')
        path = candidates[0]
        closure[name] = {'path': str(path), 'sha256': sha256(path)}
    staged_names = {p.name for p in (prefix / 'addons').iterdir()} \
        if prefix else set()
    modules = {p: sha256(Path(p)) for p in sorted(paths)
               if ('fcitx5' in Path(p).parts and Path(p).name.endswith('.so'))
               or Path(p).name in staged_names
               or Path(p).name.startswith('libFcitx5')
               or p in [v['path'] for v in closure.values()]}
    identity = {'pid': pid, 'executable': str(executable),
        'executable_sha256': sha256(executable),
        'maps_file': maps_name, 'maps_sha256': hashlib.sha256(maps).hexdigest(),
        'closure': closure, 'modules_sha256': modules,
        'required_prefix': str(prefix) if prefix else None,
        'require_hangul': require_hangul}
    # Persist the observed closure even when a required private path is wrong.
    (out / f'provider-{stage}-identity.json').write_text(
        json.dumps(identity, indent=2) + '\n')
    if prefix:
        staged_executable = (prefix / 'bin' / 'fcitx5').resolve(strict=True)
        if executable != staged_executable:
            raise RuntimeError('provider executable differs from staged target')
        # The selected staging prefix points into one exact private build.
        # Do not admit other /tmp providers or a system fallback module.
        if executable.is_relative_to(prefix):
            library_root = prefix
        elif executable.parent.parts[-2:] == ('src', 'server'):
            library_root = executable.parents[2] / 'src' / 'lib'
        else:
            raise RuntimeError('unrecognized staged provider build layout')
        identity.update(expected_executable=str(staged_executable),
                        private_library_root=str(library_root),
                        staged_addons={})
        for name in ('core', 'utils', 'config'):
            if not Path(closure[name]['path']).is_relative_to(library_root):
                raise RuntimeError(
                    f'{name} library escaped exact private build')
        libraries = {closure[n]['path'] for n in ('core', 'utils', 'config')}
        for mapped in modules:
            path = Path(mapped)
            if mapped in libraries:
                continue
            if path.name.startswith('libFcitx5'):
                if not path.is_relative_to(library_root):
                    raise RuntimeError('Fcitx library escaped private build')
            else:
                staged = (prefix / 'addons' / path.name).resolve(strict=True)
                identity['staged_addons'][path.name] = str(staged)
                if path != staged:
                    raise RuntimeError(
                        f'addon differs from staged target: {path}')
    if 'hangul' in closure:
        hangul = Path(closure['hangul']['path'])
        if not any(hangul.is_relative_to(Path(root))
                   for root in ('/usr', '/lib')):
            raise RuntimeError('Hangul addon is not from system library tree')
        if prefix and hangul.is_relative_to(prefix):
            raise RuntimeError('Hangul unexpectedly came from private prefix')
    (out / f'provider-{stage}-identity.json').write_text(
        json.dumps(identity, indent=2) + '\n')
    return identity


def decode_values(command):
    if not command.startswith(PREFIX):
        raise RuntimeError('unexpected observation command')
    fields = command[len(PREFIX):].split()
    if len(fields) != 3 or any(not re.fullmatch(r'x[A-Za-z0-9_-]*', f)
                               for f in fields):
        raise RuntimeError(f'invalid encoded Form values: {command}')
    return [base64.b64decode(f[1:] + '=' * (-len(f[1:]) % 4),
                            altchars=b'-_', validate=True).decode('utf-8')
            for f in fields]


def run(args):
    out = args.artifacts_dir.resolve()
    out.mkdir(parents=True, exist_ok=True)
    if any(out.iterdir()):
        raise RuntimeError('use a new empty fixture evidence directory')
    target = args.module.resolve(strict=True)
    prefix = args.provider_prefix.resolve(strict=True) \
        if args.provider_prefix else None
    evidence = {'status': 'initial', 'profile': 'native-choice-hangul',
        'target': str(target), 'target_sha256': sha256(target),
        'locale': 'C.UTF-8', 'input_method': '@im=fcitx',
        'provider_environment': {n: os.environ.get(n) for n in PROVIDER_ENV},
        'key_cadence_seconds': 0.15, 'observer_settle_seconds': 0.25,
        'timing_assumption': 'human cadence and settling permit asynchronous '
            'delivery; neither is a protocol completion barrier',
        'initial_focus': 'test-owned bare Form, after actual map',
        'preedit_paint': 'not verified', 'attempts': 1,
        'source_sha256': {name: sha256(Path(__file__).with_name(name))
            for name in (Path(__file__).name, 'form_ime_isolation_live.py',
                         'live_x_harness.py', 'script_transport_live.py',
                         'session_x_errors.py', 'colorset_live.py')},
        'config': CONFIG, 'keys': [], 'observations': [],
        'cleanup': {'status': 'initial'},
        'limits': {'log_bytes_each': LIMIT, 'transport_bytes': LIMIT,
                   'keys': 64, 'core_bytes': 0}}

    def save():
        (out / 'evidence.json').write_text(
            json.dumps(evidence, indent=2, ensure_ascii=False) + '\n')

    save()
    form = provider = server = connection = errors = transport = None
    descriptors = []
    failure = None
    # This standalone fixture and its owned children must not create core files.
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    with HarnessRuntime(prefix='fvwm-ime-choice-') as runtime:
        def guard():
            if errors and errors.unexpected:
                raise RuntimeError('observer received unexpected X errors')
            for process in runtime.processes:
                if process.poll() is not None:
                    raise RuntimeError(
                        f'{process.name} exited: {process.poll()}')
                if process.log_path.stat().st_size > LIMIT:
                    raise RuntimeError(f'{process.name} log exceeded bound')
            if transport and (len(transport.buffer) + sum(
                    len(c.encode()) for c in transport.commands) > LIMIT):
                raise RuntimeError('cumulative Form transport exceeded bound')

        def receive(predicate):
            def checked():
                guard()
                return predicate()
            transport.receive(checked)

        try:
            server, display = start_display_server(runtime, 'Xvfb',
                ['Xvfb', '-screen', '0', '800x600x24', '-noreset'],
                'xserver.log', time.monotonic() + 3)
            evidence['display'] = display
            environment = runtime.environment({'DISPLAY': display,
                'LC_ALL': 'C.UTF-8', 'LANG': 'C.UTF-8'})
            provider = external_hangul(runtime, environment)
            if any(environment.get(n) != evidence['provider_environment'][n]
                   for n in PROVIDER_ENV):
                raise RuntimeError('provider selection environment changed')
            evidence['provider_startup'] = provider_identity(
                provider, out, prefix, 'startup', require_hangul=False)
            x, xt, connection = xlib(display)
            client = SimpleNamespace(x=x, display=connection,
                root=x.XDefaultRootWindow(connection),
                close=lambda: x.XCloseDisplay(connection))
            errors = SessionXErrors(client, evidence).install()
            atom = x.XInternAtom(connection, b'@server=fcitx', 0)
            wait_for_predicate('XIM selection owner', lambda:
                x.XGetSelectionOwner(connection, atom),
                time.monotonic() + 3, process=provider)

            incoming, producer = os.pipe()
            consumer, outgoing = os.pipe()
            descriptors.extend((incoming, producer, consumer, outgoing))
            form = runtime.start('form', [str(target), str(outgoing),
                str(incoming), '/dev/null', '0', '0', ALIAS], 'form.log',
                environment=environment, pass_fds=(incoming, outgoing))
            for descriptor in (incoming, outgoing):
                os.close(descriptor)
                descriptors.remove(descriptor)
            transport = FormPipe(consumer)
            receive(lambda: any('Send_ConfigInfo' in c
                                for c in transport.commands))
            os.write(producer, packet(1 << 18, (0, 0, 0),
                                     '*FvwmFormDefaultRead y'))
            os.write(producer, packet(1 << 19))
            receive(lambda: sum('Send_ConfigInfo' in c
                                 for c in transport.commands) >= 2)
            for line in CONFIG:
                os.write(producer, packet(1 << 18, (0, 0, 0),
                                         '*' + ALIAS + line))
            os.write(producer, packet(1 << 19))
            receive(lambda: 'NOP FINISHED STARTUP' in transport.commands)
            shown = wait_for_predicate(ALIAS, lambda:
                find_frame(x, connection, ALIAS), time.monotonic() + 3,
                process=form)
            attributes = WindowAttributes()
            wait_for_predicate('mapped Form', lambda:
                x.XGetWindowAttributes(connection, shown, C.byref(attributes))
                and attributes.map_state == 2, time.monotonic() + 3,
                process=form)
            x.XSetInputFocus(connection, shown, 1, 0)
            x.XSync(connection, 0)

            def focused():
                window, revert = C.c_ulong(), C.c_int()
                x.XGetInputFocus(connection, C.byref(window), C.byref(revert))
                return window.value == shown

            wait_for_predicate('initial test-owned Form focus', focused,
                               time.monotonic() + 3, process=form)
            evidence['initial_focus_window'] = shown

            def key(symbol, shifted=False):
                guard()
                if len(evidence['keys']) >= 64:
                    raise RuntimeError('key count exceeded bound')
                codes = [x.XKeysymToKeycode(connection, symbol)]
                if shifted:
                    codes.insert(0, x.XKeysymToKeycode(connection, 0xffe1))
                if not all(codes):
                    raise RuntimeError(f'no native keycode for {symbol:x}')
                evidence['keys'].append({'keysym': symbol, 'shifted': shifted,
                    'keycodes': codes, 'monotonic': time.monotonic()})
                for down, ordered in ((1, codes), (0, list(reversed(codes)))):
                    for code in ordered:
                        if not xt.XTestFakeKeyEvent(connection, code, down, 0):
                            raise RuntimeError('native key injection failed')
                x.XSync(connection, 0)
                time.sleep(0.15)
                guard()

            def observe(label, allowed):
                evidence['current_case'] = label
                time.sleep(0.25)
                before = sum(c.startswith(PREFIX) for c in transport.commands)
                key(0xffc9)  # Configured F12, including while Choice owns keys.
                receive(lambda: sum(c.startswith(PREFIX)
                                     for c in transport.commands) > before)
                command = [c for c in transport.commands
                           if c.startswith(PREFIX)][-1]
                actual = decode_values(command)
                evidence['observations'].append({'case': label,
                    'command': command, 'allowed_expected': allowed,
                    'actual': actual,
                    'actual_hex': [v.encode().hex() for v in actual]})
                save()
                if actual not in allowed:
                    raise RuntimeError(
                        f'{label}: {actual!r} not in {allowed!r}')
                return actual

            def activate():
                remote(environment, ['-s', 'hangul'])
                remote(environment, ['-o'])
                wait_for_predicate('active Hangul', lambda:
                    remote(environment, []) == '2' and
                    remote(environment, ['-n']) == 'hangul',
                    time.monotonic() + 3, process=provider)
                evidence.setdefault('provider_active', []).append({
                    'status': remote(environment, []),
                    'engine': remote(environment, ['-n']),
                    'monotonic': time.monotonic()})

            def pending():
                key(ord('r'))
                key(ord('k'))

            observe('initial empty controls', [['', '', '']])
            evidence['current_case'] = 'forward pending composition to Choice'
            activate()
            evidence['provider_active_identity'] = provider_identity(
                provider, out, prefix, 'active')
            pending()
            key(0xff09)  # Provider commits before forwarding Tab to Remember.
            key(0x20)
            observe('forward Tab commits before Choice Space selects',
                    [['가', '', 'remember']])
            evidence['current_case'] = 'forward Choice to composing Input'
            key(0xff09)  # Remember -> second Input reacquires composition.
            activate()
            pending()
            key(0xff0d)
            observe('forward Input reacquires and commits Hangul',
                    [['가', '가', 'remember']])
            evidence['current_case'] = 'reverse pending composition to Choice'
            # This pinned provider forwards Return: native Form wraps the last
            # Input to the first. Traverse first -> Choice -> second before
            # testing reverse ownership; value observation does not set focus.
            evidence['reverse_focus_precondition'] = (
                'provider forwards Return; native wrap then two forward Tabs')
            key(0xff09)
            key(0xff09)
            pending()
            key(0xff09, shifted=True)  # Second Input -> Remember.
            key(0x20)
            # Filtering may commit before forwarding Shift+Tab; reset can only
            # discard text still pending, never undo a completed commit.
            reverse = observe('reverse pending outcome; Choice Space clears',
                              [['가', '가', ''], ['가', '가가', '']])
            second = reverse[1]
            evidence['reverse_transition'] = {
                'branch': 'pending-discarded-at-reset' if second == '가' else
                    'provider-committed-before-forwarding',
                'second_value': second, 'second_hex': second.encode().hex()}
            save()
            evidence['current_case'] = 'reverse Choice to composing Input'
            key(0xff09, shifted=True)  # Remember -> first Input.
            activate()
            pending()
            key(0xff0d)
            observe('reverse Input reacquires and commits Hangul',
                    [['가가', second, '']])
            evidence['provider_final'] = provider_identity(
                provider, out, prefix, 'final')
            guard()
            # EOF is the native module transport shutdown, not a synthetic UI
            # action or a success response supplied to the module.
            os.close(producer)
            descriptors.remove(producer)
            evidence['module_exit'] = form.wait_until_exit(time.monotonic() + 3)
            if evidence['module_exit'] != 0:
                raise RuntimeError('Form failed clean exit after transport EOF')
            evidence['status'] = 'passed'
        except BaseException as error:
            failure = error
            evidence.update(status='failed',
                error=f'{type(error).__name__}: {error}',
                process_states={p.name: process_state(p.process)
                                for p in runtime.processes})
        finally:
            evidence['cleanup']['status'] = 'started'
            save()  # Retain outcome before Xlib teardown, which may be fatal.
            cleanup_errors = []
            if connection:
                if server and server.poll() is None:
                    try:
                        errors.close_display() if errors else \
                            x.XCloseDisplay(connection)
                    except BaseException as error:
                        cleanup_errors.append(str(error))
                else:
                    cleanup_errors.append(
                        'dead X server; skipped fatal Xlib close')
            for process in reversed(runtime.processes):
                try:
                    process.close(time.monotonic() + 2)
                except BaseException as error:
                    cleanup_errors.append(f'{process.name}: {error}')
                if process.poll() in (-6, -9, -11):
                    cleanup_errors.append(
                        f'{process.name}: crash/forced kill {process.poll()}')
                if process.log_path.exists():
                    with process.log_path.open('rb') as stream:
                        data = stream.read(LIMIT + 1)
                    if len(data) > LIMIT:
                        cleanup_errors.append(
                            f'{process.name}: log exceeded bound')
                    (out / process.log_path.name).write_bytes(data[:LIMIT])
                    if re.search(rb'X Error|XIO:|AddressSanitizer|'
                                 rb'runtime error:|core dumped', data):
                        cleanup_errors.append(f'{process.name}: error in log')
            for descriptor in descriptors:
                try:
                    os.close(descriptor)
                except OSError as error:
                    cleanup_errors.append(str(error))
            if errors and errors.unexpected:
                cleanup_errors.append('unexpected observer X errors')
            evidence['cleanup'].update(
                status='failed' if cleanup_errors else 'passed',
                errors=cleanup_errors,
                processes={p.name: p.poll() for p in runtime.processes})
            if cleanup_errors:
                evidence['status'] = 'failed'
                failure = failure or RuntimeError('; '.join(cleanup_errors))
            save()
    if failure:
        raise failure


def build_parser():
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    parser.add_argument('--module', type=Path, required=True)
    parser.add_argument('--artifacts-dir', type=Path, required=True)
    parser.add_argument('--provider-prefix', type=Path)
    return parser


if __name__ == '__main__':
    run(build_parser().parse_args())
