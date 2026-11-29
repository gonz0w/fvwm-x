#!/usr/bin/env python3
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License, version 2 or later.
"""Observe configured production Flocale drawing on the frozen text workload."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import time

from live_x_harness import HarnessRuntime, start_display_server


ROOT = Path(__file__).resolve().parents[2]


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def run(args):
    out = args.artifacts_dir.resolve()
    out.mkdir(parents=True, exist_ok=True)
    if any(out.iterdir()):
        raise RuntimeError('use a new empty evidence directory')
    probe = args.probe.resolve()
    workload = args.workload.resolve()
    expected = []
    for line in workload.read_text().splitlines():
        if line and not line.startswith('#'):
            fields = line.split('\t')
            expected.append((fields[0], len(bytes.fromhex(fields[1])) *
                int(fields[2]), int(fields[3]), bool(int(fields[5]))))
    evidence = {'status': 'running', 'probe_sha256': digest(probe),
        'workload_sha256': digest(workload), 'requested_font': args.font,
        'locale': 'C.UTF-8', 'execution_profile': args.execution_profile,
        'source_sha256': {p: digest(ROOT / p) for p in
            ('tests/text_eval/flocale_x.c',
             'tests/live_x/text_flocale_live.py')},
        'limits': {'source_bytes': 65536, 'decoded_bytes': 65536,
            'cases': 64, 'atlas_width': 1024, 'atlas_height': 2048},
        'scope': 'exact Flocale width/draw and scalar-delete prefix model; '
            'not actual editor, grapheme support or equivalent layout timing',
        'jobs': []}
    with HarnessRuntime(prefix='fvwm-text-flocale-') as runtime:
        try:
            _, display = start_display_server(runtime, 'Xvfb',
                ['Xvfb', '-screen', '0', '1280x2048x24', '-noreset'],
                'xserver.log', time.monotonic() + 10)
            for scale in (100, 200):
                atlas = out / f'flocale-{scale}.ppm'
                command = [str(probe), '--workload', str(workload),
                    '--font', args.font, '--scale', str(scale),
                    '--out', str(atlas)]
                process = runtime.start(f'flocale-{scale}', command,
                    f'flocale-{scale}.log', environment=runtime.environment({
                        'DISPLAY': display, 'LC_ALL': 'C.UTF-8',
                        'LANG': 'C.UTF-8', 'XMODIFIERS': '@im=none'}))
                status = process.wait_until_exit(time.monotonic() + 20)
                assert status == 0, (
                    scale, status, process.log_path.read_text())
                rows = [json.loads(line) for line in
                    process.log_path.read_text().splitlines()
                    if line.startswith('{')]
                assert len(rows) == len(expected) + 1, (scale, rows)
                cases, summary = rows[:-1], rows[-1]
                assert summary['type'] == 'summary'
                assert summary['scale'] == scale and summary['x_errors'] == 0
                assert summary['cases'] == len(expected)
                assert summary['backend'] in ('xft', 'fontset', 'core')
                assert 0 < summary['atlas_height'] <= 2048
                for row, (name, size, scalars, valid) in zip(cases, expected):
                    assert (row['type'], row['id'], row['bytes'],
                        row['scalars'], row['valid_utf8'], row['drawn']) == (
                        'case', name, size, scalars, valid, valid)
                    assert row['graphemes'] is None
                    assert row['missing_glyphs'] is None
                    if name == 'ascii':
                        assert row['ink_pixels'] > 0
                    if valid:
                        assert row['width_wall_ns'] >= 0
                        assert row['draw_sync_wall_ns'] > 0
                        assert 0 <= row['scalar_delete_byte'] < size
                    else:
                        assert row['width_px'] is None
                assert atlas.stat().st_size < 8 * 1024 * 1024
                evidence['jobs'].append({'scale': scale, 'command': command,
                    'returncode': status, 'summary': summary, 'cases': cases,
                    'atlas': atlas.name, 'atlas_sha256': digest(atlas)})
            evidence['status'] = 'passed'
        except BaseException as error:
            evidence.update(status='failed', error=repr(error))
            raise
        finally:
            cleanup_failures = []
            for process in reversed(runtime.processes):
                try:
                    process.close(time.monotonic() + 3)
                except BaseException as error:
                    cleanup_failures.append(repr(error))
                if process.log_path.exists():
                    shutil.copyfile(
                        process.log_path, out / process.log_path.name)
            if cleanup_failures:
                evidence.update(status='failed',
                    cleanup_failures=cleanup_failures)
            (out / 'evidence.json').write_text(
                json.dumps(evidence, indent=2, ensure_ascii=False) + '\n')
            if cleanup_failures:
                raise RuntimeError('owned Flocale fixture cleanup failed')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    parser.add_argument('--probe', type=Path, required=True)
    parser.add_argument('--workload', type=Path,
        default=ROOT / 'tests/text_eval/workload.tsv')
    parser.add_argument('--artifacts-dir', type=Path, required=True)
    parser.add_argument('--font', default='xft:DejaVu Sans:size=12')
    parser.add_argument('--execution-profile', default='unspecified')
    run(parser.parse_args())
