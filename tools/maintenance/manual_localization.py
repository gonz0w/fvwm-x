#!/usr/bin/env python3
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; either version 2, or any later version.
"""Prepare offline manual review sources and optional po4a templates."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys

from common import ROOT, fresh_output, source_file
from docs import manual_manifest, section


def prepare(source, output, pages=None, extract=False,
            executable='po4a-updatepo'):
    source = Path(source).resolve()
    manifest = manual_manifest()
    available = manifest['pages'] + manifest['split_pages']
    if pages is not None:
        if not pages or len(pages) != len(set(pages)):
            raise ValueError('select distinct manual page names')
        unknown = set(pages) - set(available)
        if unknown:
            raise ValueError('unknown manual pages: ' + ', '.join(sorted(unknown)))
        selected = [name for name in available if name in pages]
    else:
        selected = available

    contents = {}
    origins = {}
    source_hashes = {}
    for name in selected:
        filename = name + '.adoc'
        contents[filename] = source_file(source, 'doc/' + filename).read_bytes()
        origins[filename] = filename
        source_hashes[filename] = hashlib.sha256(contents[filename]).hexdigest()

    main_name = 'fvwm3_manpage_source.adoc'
    generated = {}
    for name in manifest['sections']:
        filename = 'fvwm3_' + name + '.ad'
        marker = ('include::' + filename + '[').encode('ascii')
        if any(marker in content for content in contents.values()):
            generated[filename] = name
    main_marker = ('include::' + main_name + '[').encode('ascii')
    needs_main = any(main_marker in content for content in contents.values())
    if generated or needs_main:
        main = source_file(source, 'doc/' + main_name).read_bytes()
        source_hashes[main_name] = hashlib.sha256(main).hexdigest()
        if needs_main:
            contents[main_name] = main
            origins[main_name] = main_name
        for filename, name in generated.items():
            contents[filename] = section(main.decode('utf-8'), name).encode('utf-8')
            origins[filename] = main_name

    with fresh_output(output, source) as stage:
        inputs = stage / 'sources'
        inputs.mkdir()
        for filename, content in contents.items():
            (inputs / filename).write_bytes(content)
        if extract:
            (stage / 'templates').mkdir()
        inventory = []
        for filename, content in sorted(contents.items()):
            prepared = 'sources/' + filename
            origin = 'doc/' + origins[filename]
            record = {
                'id': 'doc/' + filename,
                'source': origin,
                'source_sha256': source_hashes[origins[filename]],
                'prepared': prepared,
                'prepared_sha256': hashlib.sha256(content).hexdigest(),
            }
            if filename in generated:
                record['section'] = generated[filename]
            if extract:
                template = 'templates/' + Path(filename).with_suffix('.pot').name
                subprocess.run([
                    executable, '-f', 'asciidoc', '-m', prepared,
                    '-M', 'UTF-8', '-p', template,
                ], cwd=stage, check=True, timeout=120)
                target = stage / template
                if not target.is_file() or target.stat().st_size == 0:
                    raise ValueError('extractor produced no template: ' + filename)
                if (stage / prepared).read_bytes() != content:
                    raise ValueError('extractor changed review source: ' + filename)
                record['template'] = template
                record['template_sha256'] = hashlib.sha256(
                    target.read_bytes()).hexdigest()
            inventory.append(record)
        (stage / 'inventory.json').write_text(json.dumps({
            'schema_version': 1,
            'pages': selected,
            'extraction': 'po4a-updatepo' if extract else 'not requested',
            'sources': inventory,
        }, indent=2) + '\n')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source', type=Path, default=ROOT)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--page', action='append', dest='pages',
                        help='manifest page name; repeat to select a subset')
    parser.add_argument('--extract', action='store_true',
                        help='extract POT templates with optional po4a tooling')
    parser.add_argument('--po4a-updatepo', default='po4a-updatepo',
                        help='optional extractor executable')
    args = parser.parse_args()
    prepare(args.source, args.output, args.pages, args.extract,
            args.po4a_updatepo)


if __name__ == '__main__':
    try:
        main()
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        print(str(error), file=sys.stderr)
        sys.exit(1)
