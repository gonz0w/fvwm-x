#!/usr/bin/env python3
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License, version 2 or later.
"""Build only the isolated retained-layout candidate; install nothing."""
import argparse
import json
import os
from pathlib import Path
import shlex
import subprocess


HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
PACKAGES = ('pangoxft', 'pangoft2', 'x11', 'fontconfig')


def main():
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--sanitize', action='store_true')
    args = parser.parse_args()
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    (out / 'config.h').write_text('/* Isolated, non-installed candidate. */\n')
    versions = subprocess.check_output(
        ['pkg-config', '--modversion', *PACKAGES], text=True).splitlines()
    flags = shlex.split(subprocess.check_output(
        ['pkg-config', '--cflags', '--libs', *PACKAGES], text=True))
    command = [*shlex.split(os.environ.get('CC', 'cc')), '-std=c11',
        '-D_POSIX_C_SOURCE=200809L', '-D_DARWIN_C_SOURCE',
        '-Wall', '-Wextra', '-Werror', '-g', '-O1' if args.sanitize else '-O2',
        '-I' + str(out), '-I' + str(ROOT),
        *(['-fsanitize=address,undefined', '-fno-omit-frame-pointer']
          if args.sanitize else []),
        str(HERE / 'shaped_run.c'), str(HERE / 'shaped_run_x.c'),
        '-o', str(out / 'shaped-run-x'), *flags]
    print(json.dumps({'type': 'build', 'command': command, 'cwd': str(ROOT),
        'packages': dict(zip(PACKAGES, versions)),
        'sanitize': args.sanitize}), flush=True)
    subprocess.run(command, cwd=ROOT, check=True)


if __name__ == '__main__':
    main()
