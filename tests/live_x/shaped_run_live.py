#!/usr/bin/env python3
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License, version 2 or later.
"""Qualify the isolated retained PangoXft candidate, not a shipped widget."""
import argparse
import hashlib
import json
from pathlib import Path
import resource
import time

from live_x_harness import HarnessRuntime, start_display_server


ROOT = Path(__file__).resolve().parents[2]
SOURCES = ('tests/text_eval/shaped_run.c', 'tests/text_eval/shaped_run.h',
           'tests/text_eval/shaped_run_x.c',
           'tests/text_eval/build_shaped_run.py',
           'tests/live_x/shaped_run_live.py')
EDIT_ORACLES = {
    'combining-backspace': ('65cc81', ''),
    'zwj-backspace': ('f09f91a9e2808df09f92bb', ''),
    'flag-backspace': ('f09f87baf09f87b8', ''),
    'literal-insert': ('61cc8162', '61cc81f09f91a9e2808df09f92bb62'),
    'mixed-bidi-backspace': ('61626320d790d791d79220313233',
                             '61626320d790d791d792203132'),
    'visual-ascii-insert': ('616263', '61625a63'),
    'context-merge-insert': ('cc8162', '61cc8162'),
    'context-merge-backspace': ('f09f87ba78f09f87b8',
                               'f09f87baf09f87b8'),
}
PROFILES = {'slate-dark': ('dark', 16), 'dune-light': ('light', 16),
            'classic-large': ('classic', 32)}


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def run(args):
    if (len(args.profiles) > 3 or len(set(args.profiles)) !=
            len(args.profiles)):
        raise RuntimeError('select at most three distinct profiles')
    if not args.font or len(args.font.encode()) > 128 or '\0' in args.font:
        raise RuntimeError('font family exceeds bound')
    out = args.artifacts_dir.resolve()
    out.mkdir(parents=True, exist_ok=True)
    if any(out.iterdir()):
        raise RuntimeError('use a new empty evidence directory')
    probe = args.probe.resolve(strict=True)
    workload = args.workload.resolve(strict=True)
    if workload.stat().st_size > 65536:
        raise RuntimeError('workload exceeds source bound')
    expected = []
    for line in workload.read_text().splitlines():
        if line and not line.startswith('#'):
            fields = line.split('\t')
            expected.append({'id': fields[0],
                'bytes': bytes.fromhex(fields[1]) * int(fields[2]),
                'scalars': int(fields[3]), 'valid': bool(int(fields[5])),
                'boundaries': None if fields[6] == '-' else
                    [int(v) for v in fields[6].split(',')]})
    if len(expected) != 18:
        raise RuntimeError('this candidate uses the frozen 18-case workload')
    evidence = {'status': 'running', 'scope': 'noninstalled PangoXft candidate; '
        'programmatic literal-byte edits using retained layout geometry; '
        'not native Form/XIM input or production adoption',
        'execution_profile': args.execution_profile,
        'probe_sha256': digest(probe), 'workload_sha256': digest(workload),
        'source_sha256': {n: digest(ROOT / n) for n in SOURCES},
        'limits': {'profiles': len(args.profiles), 'seconds_per_probe': 30,
            'atlas_bytes_each': 8 * 1024 * 1024, 'log_bytes_each': 1024 * 1024,
            'core_bytes': 0}, 'jobs': []}
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))

    def save():
        (out / 'evidence.json').write_text(
            json.dumps(evidence, indent=2, ensure_ascii=False) + '\n')

    save()
    try:
        with HarnessRuntime(prefix='fvwm-shaped-run-') as runtime:
            _, display = start_display_server(runtime, 'Xvfb',
                ['Xvfb', '-screen', '0', '1280x2048x24', '-noreset'],
                'xserver.log', time.monotonic() + 10)
            for profile in args.profiles:
                theme, size = PROFILES[profile]
                atlas = out / (profile + '.ppm')
                command = [str(probe), '--workload', str(workload),
                    '--out', str(atlas), '--font', args.font,
                    '--size', str(size), '--width', '240', '--theme', theme]
                process = runtime.start(profile, command, profile + '.log',
                    environment=runtime.environment({'DISPLAY': display,
                        'LC_ALL': 'C.UTF-8', 'LANG': 'C.UTF-8'}))
                status = process.wait_until_exit(time.monotonic() + 30)
                log = process.log_path.read_bytes()
                job = {'profile': profile, 'command': command,
                    'returncode': status, 'log_sha256': digest(process.log_path)}
                evidence['jobs'].append(job)
                save()
                assert status == 0, (profile, status, log[-3000:])
                assert len(log) <= 1024 * 1024
                records = [json.loads(line) for line in log.decode().splitlines()
                           if line.startswith('{')]
                cases = [r for r in records if r['type'] == 'case']
                edits = [r for r in records if r['type'] == 'edit']
                summary, = [r for r in records if r['type'] == 'summary']
                protocol, = [r for r in records if r['type'] == 'protocol']
                for field in ('malformed_nul_control_oversize',
                        'invalid_cursor', 'failed_edit_preserves_bytes',
                        'passed'):
                    assert protocol[field]
                assert len(cases) == len(expected)
                for actual, oracle in zip(cases, expected):
                    assert actual['id'] == oracle['id']
                    assert actual['input_hex'] == oracle['bytes'].hex()
                    assert actual['bytes'] == len(oracle['bytes'])
                    assert actual['valid'] == oracle['valid']
                    assert actual['drawn'] == oracle['valid']
                    if oracle['valid']:
                        assert actual['scalars'] == oracle['scalars']
                        assert actual['boundaries'] == oracle['boundaries']
                        assert actual['carets'] == len(oracle['boundaries'])
                        assert actual['unknown_glyphs'] >= 0
                        if actual['id'] == 'combining':
                            assert actual['combining_hit_oracle']
                            hit = actual['combining_hit']
                            assert (hit['byte_index'], hit['trailing_chars'],
                                    hit['byte_offset']) == (0, 2, 3)
                        if actual['id'] == 'bidi':
                            assert actual['bidi_rtl_cursor_oracle']
                            assert actual['bidi_visual_decrease_oracle']
                            x6, x8 = actual['bidi_internal_x']
                            assert x8 < x6
                        if actual['id'] == 'ascii':
                            assert actual['unknown_glyphs'] == 0
                            assert actual['natural_width'] > 0
                assert {r['name'] for r in edits} == set(EDIT_ORACLES)
                for edit in edits:
                    assert (edit['before_hex'], edit['after_hex']) == (
                        EDIT_ORACLES[edit['name']])
                    assert edit['passed']
                    if edit['name'] == 'context-merge-insert':
                        assert edit['after_byte'] == 3
                    if edit['name'] == 'context-merge-backspace':
                        assert edit['after_byte'] == 8
                assert summary['cases'] == 18
                assert summary['edits'] == len(edits)
                assert summary['x_errors'] == 0 and summary['ink_pixels'] > 0
                assert summary['theme'] == theme and summary['size'] == size
                assert summary['clean_teardown'] and summary['passed']
                assert 0 < atlas.stat().st_size < 8 * 1024 * 1024
                with atlas.open('rb') as stream:
                    assert stream.readline() == b'P6\n'
                    width, height = map(int, stream.readline().split())
                    assert (width, height) == (1024, 2048)
                    assert stream.readline() == b'255\n'
                    rgb = stream.read()
                assert len(rgb) == width * height * 3
                background = bytes.fromhex(summary['background'][1:])
                assert rgb[:3] == background, 'capture background mismatch'
                assert any(rgb[i:i + 3] != background
                           for i in range(0, len(rgb), 3)), 'blank capture'
                job.update(summary=summary, cases=cases, edits=edits,
                    protocol=protocol,
                    atlas=atlas.name, atlas_sha256=digest(atlas))
                save()
        evidence['status'] = 'passed'
    except BaseException as error:
        evidence.update(status='failed', error=repr(error))
        raise
    finally:
        save()


def parser():
    result = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    result.add_argument('--probe', type=Path, required=True)
    result.add_argument('--workload', type=Path,
        default=ROOT / 'tests/text_eval/workload.tsv')
    result.add_argument('--font', default='DejaVu Sans')
    result.add_argument('--profiles', nargs='+', choices=PROFILES,
        default=list(PROFILES))
    result.add_argument('--execution-profile', required=True)
    result.add_argument('--artifacts-dir', type=Path, required=True)
    return result


if __name__ == '__main__':
    run(parser().parse_args())
