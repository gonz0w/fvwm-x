#!/usr/bin/env python3
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License, version 2 or later.
"""Observe whole-process costs through a small fork/exec launcher."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tests/live_x'))
from live_x_harness import HarnessRuntime, start_display_server

BACKENDS = ('scalar', 'utf8proc', 'libgrapheme', 'xtext', 'xft-scalar',
            'harfbuzz', 'pangoxft', 'pangocairo')


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def run(args):
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=False)
    records = []
    evidence = dict(status='failed', samples=records,
        workload_sha256=digest(args.workload), launcher_sha256=digest(args.launcher),
        binaries={n: digest(args.binaries / n) for n in BACKENDS},
        limits=['whole process including loader and teardown; not startup-only',
            'different backend operations; not equivalent widget rankings',
            'no allocation or idle-event-loop measurement'])
    with HarnessRuntime(prefix='fvwm-text-cost-') as runtime:
        try:
            _, display = start_display_server(runtime, 'Xvfb',
                ['Xvfb', '-screen', '0', '800x600x24', '-noreset'],
                'xserver.log', time.monotonic() + 10)
            env = runtime.environment(dict(DISPLAY=display, LC_ALL='C.UTF-8'))

            def measured(name, command):
                metrics = out / (name + '.metrics.json')
                job = runtime.start(name, [str(args.launcher.resolve()),
                    '--metrics', str(metrics), '--', *command], name + '.jsonl',
                    environment=env)
                status = job.wait_until_exit(time.monotonic() + 35)
                shutil.copyfile(job.log_path, out / (name + '.jsonl'))
                data = json.loads(metrics.read_text())
                assert status == 0 and data['measurement_complete']
                assert data['exit_status'] == 0 and data['signal'] is None
                return data

            evidence['true_control'] = measured('true-control', ['/bin/true'])
            # A controlled large-parent launch tests the suspected inherited
            # measurement floor without rewriting historical observations.
            ballast = bytearray(32 * 1024 * 1024)
            for offset in range(0, len(ballast), 4096):
                ballast[offset] = 1
            control = [str((args.binaries / 'scalar').resolve()), '--workload',
                       str(args.workload.resolve()), '--iterations', '1']
            direct = subprocess.run(control, env=env, capture_output=True,
                                    text=True, timeout=10, check=True)
            (out / 'large-parent-direct.jsonl').write_text(direct.stdout)
            evidence['large_parent_direct_summary'] = [json.loads(line)
                for line in direct.stdout.splitlines()
                if json.loads(line).get('type') == 'summary'][-1]
            evidence['large_parent_isolated'] = measured('large-parent-isolated', control)
            del ballast
            for ordinal in range(args.rounds):
                names = BACKENDS if ordinal % 2 == 0 else reversed(BACKENDS)
                for name in names:
                    label = f'{ordinal}-{name}'
                    command = [str((args.binaries / name).resolve()), '--workload',
                        str(args.workload.resolve()), '--iterations', str(args.iterations)]
                    metrics = measured(label, command)
                    rows = [json.loads(line) for line in
                        (out / (label + '.jsonl')).read_text().splitlines()
                        if line.startswith('{')]
                    summary = next(r for r in rows if r.get('type') == 'summary')
                    records.append(dict(ordinal=ordinal, backend=name,
                        command=command, metrics=metrics, summary=summary))
            evidence['status'] = 'passed observation'
        except BaseException as error:
            evidence['error'] = repr(error)
            raise
        finally:
            failures = []
            for p in reversed(runtime.processes):
                try:
                    p.close(time.monotonic() + 3)
                except BaseException as error:
                    failures.append(repr(error))
            if failures:
                evidence.update(status='failed', cleanup_failures=failures)
            (out / 'evidence.json').write_text(json.dumps(evidence, indent=2) + '\n')
            if failures:
                raise RuntimeError('cost fixture cleanup failed')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    parser.add_argument('--binaries', type=Path, required=True)
    parser.add_argument('--launcher', type=Path, required=True)
    parser.add_argument('--workload', type=Path, default=ROOT / 'tests/text_eval/workload.tsv')
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--rounds', type=int, choices=range(1, 8), default=5)
    def iterations(text):
        value = int(text)
        if not 1 <= value <= 100000:
            raise argparse.ArgumentTypeError('iterations must be in 1..100000')
        return value
    parser.add_argument('--iterations', type=iterations, default=500)
    run(parser.parse_args())
