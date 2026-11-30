#!/usr/bin/env python3
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License, version 2 or later.
"""Check actual Form editing on the frozen text-evaluation workload."""
import argparse
import base64
import ctypes as C
import hashlib
import json
import os
import resource
from pathlib import Path
import shutil
import time

from colorset_live import WindowAttributes
from form_ime_isolation_live import FormPipe, find_frame, xlib
from live_x_harness import HarnessRuntime, start_display_server, wait_for_predicate
from script_transport_live import packet


def workload(path):
    assert path.stat().st_size <= 65536
    rows = []
    for line in path.read_text().splitlines():
        if not line or line.startswith('#'):
            continue
        fields = line.split('\t')
        assert len(fields) == 7 and len(rows) < 64
        count = int(fields[2])
        assert 1 <= count <= 2048
        assert len(fields[1]) % 2 == 0 and len(fields[1]) // 2 * count <= 1000
        value = bytes.fromhex(fields[1]) * count
        assert len(value) <= 1000
        allowed = fields[5] == '1' and all(
            ord(c) >= 32 and not 127 <= ord(c) <= 159
            for c in value.decode('utf-8', errors='replace'))
        rows.append(dict(id=fields[0], value=value, allowed=allowed,
            boundaries=None if fields[6] == '-' else
            [int(v) for v in fields[6].split(',')]))
    assert rows and sum(len(r['value']) for r in rows) <= 65536
    return rows


def run(args):
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    out = args.artifacts_dir.resolve()
    out.mkdir(parents=True, exist_ok=False)
    rows = workload(args.workload)
    admitted = [r for r in rows if r['allowed']]
    evidence = dict(status='failed', module_sha256=hashlib.sha256(
        args.module.read_bytes()).hexdigest(), workload_sha256=hashlib.sha256(
        args.workload.read_bytes()).hexdigest(), observations=[],
        mode='graphemes' if args.graphemes else 'scalar-characterization',
        locale=args.locale,
        scope=('native grapheme navigation/deletion/insertion acceptance'
            if args.graphemes else
            'production scalar deletion characterization; not grapheme acceptance'))
    with HarnessRuntime(prefix='fvwm-text-workload-') as runtime:
        process = connection = None
        descriptors = []
        try:
            _, display = start_display_server(runtime, 'Xvfb',
                ['Xvfb', '-screen', '0', '1200x900x24', '-noreset'],
                'xserver.log', time.monotonic() + 10)
            environment = runtime.environment(dict(DISPLAY=display,
                LC_ALL=args.locale, LANG=args.locale, XMODIFIERS='@im=none'))
            x, xt, connection = xlib(display)
            incoming, producer = os.pipe()
            consumer, outgoing = os.pipe()
            descriptors = [incoming, producer, consumer, outgoing]
            process = runtime.start('form', [str(args.module.resolve()),
                str(outgoing), str(incoming), '/dev/null', '0', '0',
                'FormTextWorkload'], 'form.log', environment=environment,
                pass_fds=(incoming, outgoing))
            for fd in (incoming, outgoing):
                os.close(fd)
                descriptors.remove(fd)
            transport = FormPipe(consumer)
            transport.receive(lambda: any('Send_ConfigInfo' in c
                                         for c in transport.commands))
            os.write(producer, packet(1 << 18, (0, 0, 0),
                                     '*FvwmFormDefaultRead y'))
            os.write(producer, packet(1 << 19))
            transport.receive(lambda: sum('Send_ConfigInfo' in c
                                          for c in transport.commands) >= 2)
            config = ['Position 0', 'InputFont ' + args.font,
                'Fore ' + args.foreground, 'Back ' + args.background,
                'ItemFore ' + args.foreground, 'ItemBack ' + args.background]
            for i, row in enumerate(rows):
                config += ['Line left', 'InputHex t%d 24 x%s' %
                           (i, row['value'].hex())]
            names = ['t%d' % rows.index(r) for r in admitted]
            config += ['Line left', 'Button continue "Observe" F12',
                'Command Nop text-values ' + ' '.join(
                    'x$(' + name + ':Base64)' for name in names)]
            if args.graphemes:
                config += ['Button restart "Reset" F10']
            for line in config:
                os.write(producer, packet(1 << 18, (0, 0, 0),
                                         '*FormTextWorkload' + line))
            os.write(producer, packet(1 << 19))
            transport.receive(lambda: 'NOP FINISHED STARTUP' in transport.commands)
            shown = wait_for_predicate('text workload frame', lambda:
                find_frame(x, connection, 'FormTextWorkload'),
                time.monotonic() + 5, process=process)
            attributes = WindowAttributes()
            wait_for_predicate('mapped text workload', lambda:
                x.XGetWindowAttributes(connection, shown, C.byref(attributes)) and
                attributes.map_state == 2, time.monotonic() + 5, process=process)
            x.XSetInputFocus(connection, shown, 1, 0)
            x.XSync(connection, 0)

            def key(symbol):
                code = x.XKeysymToKeycode(connection, symbol)
                assert code
                for down in (1, 0):
                    assert xt.XTestFakeKeyEvent(connection, code, down, 0)
                x.XSync(connection, 0)

            def observe():
                previous = sum(c.startswith('Nop text-values ')
                               for c in transport.commands)
                key(0xffc9)
                transport.receive(lambda: sum(c.startswith('Nop text-values ')
                    for c in transport.commands) > previous)
                raw = [c for c in transport.commands
                       if c.startswith('Nop text-values ')][-1]
                return [base64.urlsafe_b64decode(v[1:] + '===')
                        for v in raw[len('Nop text-values '):].split()]

            expected = [r['value'] for r in admitted]
            assert observe() == expected
            for i, row in enumerate(admitted):
                key(0xff57)  # End
                key(0xff08)  # Backspace
                scalar = row['value'].decode('utf-8')[:-1].encode('utf-8')
                grapheme = row['value'][:row['boundaries'][-2]]
                expected[i] = grapheme if args.graphemes else scalar
                values = observe()
                assert values == expected, (row['id'], values, expected)
                evidence['observations'].append(dict(id=row['id'],
                    original_hex=row['value'].hex(), actual_hex=values[i].hex(),
                    scalar_expected_hex=scalar.hex(),
                    grapheme_expected_hex=grapheme.hex(),
                    matches_grapheme_deletion=values[i] == grapheme))
                key(0xff09)
            if args.graphemes:
                original = [r['value'] for r in admitted]
                evidence['native_operations'] = []

                def reset(index):
                    key(0xffc7)  # F10 restores configured bytes and first field.
                    assert observe() == original
                    for _ in range(index):
                        key(0xff09)

                def check_operation(index, label, keys, wanted):
                    reset(index)
                    for symbol in keys:
                        key(symbol)
                    values = observe()
                    expected_values = list(original)
                    expected_values[index] = wanted
                    value = dict(id=admitted[index]['id'], operation=label,
                        keysyms=keys, expected_hex=wanted.hex(),
                        actual_hex=values[index].hex())
                    evidence['native_operations'].append(value)
                    assert values == expected_values, value

                for index, row in enumerate(admitted):
                    value, bounds = row['value'], row['boundaries']
                    first, last = bounds[1], bounds[-2]
                    check_operation(index, 'Home Delete first cluster',
                        [0xff50, 0xffff], value[first:])
                    check_operation(index, 'Home Right Backspace first cluster',
                        [0xff50, 0xff53, 0xff08], value[first:])
                    check_operation(index, 'End Left Delete final cluster',
                        [0xff57, 0xff51, 0xffff], value[:last])
                    check_operation(index, 'End Left insert before final cluster',
                        [0xff57, 0xff51, ord('x')],
                        value[:last] + b'x' + value[last:])
                    check_operation(index, 'Home Right insert after first cluster',
                        [0xff50, 0xff53, ord('x')],
                        value[:first] + b'x' + value[first:])
                reset(0)
                evidence['resolved_grapheme_differences'] = [r['id']
                    for r in evidence['observations']
                    if r['scalar_expected_hex'] != r['grapheme_expected_hex']]
                assert len(evidence['resolved_grapheme_differences']) == 8
            refused = len(rows) - len(admitted)
            assert process.log_path.read_text().count(
                'invalid InputHex name width literal') == refused
            evidence['inputhex_refusals'] = [r['id'] for r in rows if not r['allowed']]
            evidence['status'] = ('passed grapheme editing' if args.graphemes
                                  else 'passed characterization')
        except BaseException as error:
            evidence['error'] = repr(error)
            raise
        finally:
            if connection:
                x.XCloseDisplay(connection)
            if process:
                process.close(time.monotonic() + 3)
                evidence['module_exit'] = process.poll()
            for p in runtime.processes:
                if p.log_path.exists():
                    shutil.copyfile(p.log_path, out / p.log_path.name)
            for fd in descriptors:
                os.close(fd)
            bad_exit = evidence['status'].startswith('passed') and evidence.get('module_exit') != 0
            if bad_exit:
                evidence.update(status='failed', error='Form did not exit cleanly')
            (out / 'evidence.json').write_text(json.dumps(evidence, indent=2) + '\n')
            if bad_exit:
                raise RuntimeError(evidence['error'])


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    parser.add_argument('--module', type=Path, required=True)
    parser.add_argument('--workload', type=Path,
                        default=Path('tests/text_eval/workload.tsv'))
    parser.add_argument('--artifacts-dir', type=Path, required=True)
    parser.add_argument('--graphemes', action='store_true',
        help='require whole-grapheme deletion and native navigation/insertion')
    parser.add_argument('--locale', default='C.UTF-8',
        help='locale for the native Form process (default: C.UTF-8)')
    parser.add_argument('--font', default='xft:DejaVu Sans:size=12')
    parser.add_argument('--foreground', default='black')
    parser.add_argument('--background', default='white')
    run(parser.parse_args())
