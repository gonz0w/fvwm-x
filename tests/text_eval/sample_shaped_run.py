#!/usr/bin/env python3
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License, version 2 or later.
"""Repeat one unchanged retained-layout workload, not an engine ranking."""
import argparse
import hashlib
import json
from pathlib import Path
import platform
import shutil
import statistics
import time

from live_x_harness import HarnessRuntime, start_display_server


ROOT = Path(__file__).resolve().parents[2]
SOURCE = ('tests/text_eval/shaped_run.c', 'tests/text_eval/shaped_run.h',
          'tests/text_eval/shaped_run_x.c', 'tests/text_eval/measure.c',
          'tests/text_eval/sample_shaped_run.py')


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def run(args):
    probe = args.probe.resolve(strict=True)
    launcher = args.launcher.resolve(strict=True)
    workload = args.workload.resolve(strict=True)
    control = shutil.which('true')
    if control is None:
        raise RuntimeError('external true launch control unavailable')
    control = Path(control).resolve(strict=True)
    if workload.stat().st_size > 65536:
        raise RuntimeError('workload exceeds source bound')
    expected_ids = [line.split('\t')[0] for line in
        workload.read_text().splitlines() if line and not line.startswith('#')]
    if len(expected_ids) != 18:
        raise RuntimeError('expected frozen18 workload')
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=False)
    evidence = {'status': 'running', 'samples': [],
        'observed_platform': platform.platform(),
        'execution_profile': args.execution_profile,
        'source_sha256': {n: digest(ROOT / n) for n in SOURCE},
        'probe_sha256': digest(probe), 'launcher_sha256': digest(launcher),
        'workload_sha256': digest(workload),
        'true_control_command': [str(control)],
        'true_control_sha256': digest(control),
        'limits': {'rounds': args.rounds, 'seconds_each': 35,
            'log_bytes_each': 2 * 1024 * 1024,
            'atlas_bytes_each': 8 * 1024 * 1024},
        'scope': 'whole process including loader, fixed18 layouts/eight edits, '
            'Xft paint/sync/readback, PPM serialization/output and teardown; '
            'not startup-only, interactive latency, idle or allocation cost',
        'fonts': {}}

    def save():
        (out / 'evidence.json').write_text(
            json.dumps(evidence, indent=2, ensure_ascii=False) + '\n')

    save()
    try:
        with HarnessRuntime(prefix='fvwm-shaped-cost-') as runtime:
            _, display = start_display_server(runtime, 'Xvfb',
                ['Xvfb', '-screen', '0', '1280x2048x24', '-noreset'],
                'xserver.log', time.monotonic() + 10)
            environment = runtime.environment({'DISPLAY': display,
                'LC_ALL': 'C.UTF-8', 'LANG': 'C.UTF-8'})

            def measured(name, command):
                metrics = out / (name + '.metrics.json')
                process = runtime.start(name, [str(launcher), '--metrics',
                    str(metrics), '--', *command], name + '.jsonl',
                    environment=environment)
                status = process.wait_until_exit(time.monotonic() + 35)
                if process.log_path.stat().st_size > 2 * 1024 * 1024:
                    raise RuntimeError('candidate output exceeds bound')
                shutil.copyfile(process.log_path, out / (name + '.jsonl'))
                if metrics.stat().st_size > 4096:
                    raise RuntimeError('metrics exceed launcher bound')
                data = json.loads(metrics.read_text())
                assert status == 0 and data['measurement_complete']
                assert data['exit_status'] == 0 and data['signal'] is None
                assert data['wall_s'] > 0 and data['child_usage_available']
                return data

            evidence['true_control'] = measured('true-control', [str(control)])
            for ordinal in range(args.rounds):
                label = f'sample-{ordinal}'
                atlas = out / (label + '.ppm')
                command = [str(probe), '--workload', str(workload),
                    '--out', str(atlas), '--font', 'DejaVu Sans',
                    '--size', '16', '--width', '240', '--theme', 'dark']
                metrics = measured(label, command)
                rows = [json.loads(line) for line in
                    (out / (label + '.jsonl')).read_text().splitlines()
                    if line.startswith('{')]
                cases = [r for r in rows if r['type'] == 'case']
                edits = [r for r in rows if r['type'] == 'edit']
                summary, = [r for r in rows if r['type'] == 'summary']
                protocol, = [r for r in rows if r['type'] == 'protocol']
                assert [r['id'] for r in cases] == expected_ids
                assert len(edits) == 8 and all(r['passed'] for r in edits)
                assert protocol['passed'] and summary['passed']
                assert summary['x_errors'] == 0 and summary['clean_teardown']
                assert summary['size'] == 16 and summary['width'] == 240
                assert summary['theme'] == 'dark'
                assert 0 < atlas.stat().st_size < 8 * 1024 * 1024
                for case in cases:
                    for name in case.get('font_files', []):
                        if name not in evidence['fonts']:
                            path = Path(name)
                            if (len(evidence['fonts']) >= 32 or
                                    path.stat().st_size > 64 * 1024 * 1024):
                                raise RuntimeError('observed font exceeds bound')
                            evidence['fonts'][name] = {
                                'sha256': digest(path),
                                'bytes': path.stat().st_size}
                evidence['samples'].append({'ordinal': ordinal,
                    'command': command, 'metrics': metrics, 'summary': summary,
                    'atlas_sha256': digest(atlas),
                    'unknown_glyphs': {r['id']: r.get('unknown_glyphs')
                        for r in cases if r.get('unknown_glyphs', 0) > 0},
                    'operation_seconds': {n: sum(r.get(n, 0) for r in rows)
                        for n in ('prepare_seconds', 'hit_seconds',
                                  'edit_seconds', 'draw_sync_seconds')}})
                save()
        evidence['distribution'] = {}
        for key in ('wall_s', 'user_s', 'system_s', 'peak_rss_bytes'):
            values = [s['metrics'][key] for s in evidence['samples']]
            evidence['distribution'][key] = {'min': min(values),
                'median': statistics.median(values), 'max': max(values)}
        evidence['rss_observation'] = (
            'OS ru_maxrss; zero does not establish zero resident memory')
        evidence['status'] = 'passed observation'
    except BaseException as error:
        evidence.update(status='failed', error=repr(error))
        raise
    finally:
        save()


def parser():
    result = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    result.add_argument('--probe', type=Path, required=True)
    result.add_argument('--launcher', type=Path, required=True)
    result.add_argument('--workload', type=Path,
        default=ROOT / 'tests/text_eval/workload.tsv')
    result.add_argument('--out', type=Path, required=True)
    result.add_argument('--rounds', type=int, choices=range(1, 8), default=5)
    result.add_argument('--execution-profile', required=True)
    return result


if __name__ == '__main__':
    run(parser().parse_args())
