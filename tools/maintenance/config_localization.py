#!/usr/bin/env python3
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; either version 2, or any later version.
"""Extract and export selected full-line config comments into fresh directories."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import sys

from common import ROOT, fresh_output, source_file


MANIFEST = 'tools/maintenance/config_comments.json'
CONFIGS = ('default-config/config', 'default-config/desktop.fvwm')
MAX_BYTES = 1024 * 1024


def digest(data):
    return hashlib.sha256(data).hexdigest()


def unique_fields(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f'duplicate JSON field: {key}')
        result[key] = value
    return result


def read_bytes(path):
    with Path(path).open('rb') as stream:
        data = stream.read(MAX_BYTES + 1)
    if len(data) > MAX_BYTES:
        raise ValueError(f'input exceeds {MAX_BYTES} bytes: {path}')
    return data


def read_json(path):
    data = read_bytes(path)
    return json.loads(data.decode('utf-8'), object_pairs_hook=unique_fields), digest(data)


def line_ending(line):
    if line.endswith(b'\r\n'):
        return b'\r\n'
    if line.endswith(b'\n'):
        return b'\n'
    if line.endswith(b'\r'):
        return b'\r'
    return b''


def check_language(language):
    if not isinstance(language, str) or not re.fullmatch(r'[A-Za-z][A-Za-z0-9_@.-]*', language):
        raise ValueError('invalid language identifier')


def check_translation(text):
    if not isinstance(text, str) or len(text.encode('utf-8')) > 4096:
        raise ValueError('comment translation must be a bounded UTF-8 string')
    if any(ord(character) < 0x20 or ord(character) == 0x7f or
           character in '\x85\u2028\u2029' for character in text):
        raise ValueError('comment translation must be one physical line')
    if text.rstrip().endswith('\\'):
        raise ValueError('comment translation must not introduce a continuation')


def inventory(source, manifest=None):
    source = Path(source).resolve()
    manifest_path = Path(manifest) if manifest else source_file(source, MANIFEST)
    record, manifest_digest = read_json(manifest_path)
    if not isinstance(record, dict) or set(record) != {'schema_version', 'files'} or \
            type(record['schema_version']) is not int or record['schema_version'] != 1:
        raise ValueError('unsupported comment manifest')
    if not isinstance(record['files'], list) or len(record['files']) != len(CONFIGS):
        raise ValueError('comment manifest must select the two shipped configs')
    files, comments = {}, {}
    for entry in record['files']:
        if not isinstance(entry, dict) or set(entry) != {'path', 'sha256', 'comments'}:
            raise ValueError('invalid config manifest entry')
        name = entry['path']
        if name not in CONFIGS or name in files:
            raise ValueError('invalid or duplicate config source')
        data = read_bytes(source_file(source, name))
        if digest(data) != entry['sha256']:
            raise ValueError(f'config source changed; review its manifest: {name}')
        lines = data.splitlines(keepends=True)
        if not isinstance(entry['comments'], list) or len(entry['comments']) > 256:
            raise ValueError('invalid config comment selection')
        selected = {}
        for comment in entry['comments']:
            if not isinstance(comment, dict) or set(comment) != {'id', 'line', 'sha256', 'text'}:
                raise ValueError('invalid comment manifest entry')
            identity, number = comment['id'], comment['line']
            if not isinstance(identity, str) or not re.fullmatch(r'[a-z][a-z0-9_.-]*', identity) or \
                    identity in comments:
                raise ValueError('invalid or duplicate comment ID')
            if type(number) is not int or not 1 <= number <= len(lines) or number in selected:
                raise ValueError('invalid or duplicate comment line')
            check_translation(comment['text'])
            raw = lines[number - 1]
            if digest(raw) != comment['sha256'] or raw != \
                    b'# ' + comment['text'].encode('utf-8') + line_ending(raw):
                raise ValueError(f'comment source changed: {identity}')
            selected[number] = comment
            comments[identity] = comment
        continued = False
        for number, line in enumerate(lines, 1):
            if number in selected and continued:
                raise ValueError(f'comment occurs inside a continued command: {name}:{number}')
            stripped = line.strip()
            if stripped and not stripped.startswith(b'#'):
                continued = stripped.endswith(b'\\')
        files[name] = {'data': data, 'lines': lines, 'selected': selected}
    return files, comments, manifest_digest


def translations(catalog, comments):
    record, catalog_digest = read_json(catalog)
    if not isinstance(record, dict) or set(record) != {'schema_version', 'language', 'comments'} or \
            type(record['schema_version']) is not int or record['schema_version'] != 1:
        raise ValueError('unsupported comment catalog')
    check_language(record['language'])
    if not isinstance(record['comments'], list) or len(record['comments']) > len(comments):
        raise ValueError('invalid comment catalog entries')
    replacements = {}
    for entry in record['comments']:
        if not isinstance(entry, dict) or set(entry) != {'id', 'source_sha256', 'source', 'translation'}:
            raise ValueError('invalid comment translation entry')
        identity = entry['id']
        if not isinstance(identity, str) or identity not in comments or identity in replacements:
            raise ValueError('unknown or duplicate comment ID')
        original = comments[identity]
        if entry['source_sha256'] != original['sha256'] or entry['source'] != original['text']:
            raise ValueError(f'translation source changed: {identity}')
        check_translation(entry['translation'])
        replacements[identity] = entry['translation']
    return record['language'], replacements, catalog_digest


def maintain(source, output, action, language=None, catalog=None, manifest=None):
    files, comments, manifest_digest = inventory(source, manifest)
    replacements, catalog_digest = {}, None
    if action == 'extract':
        check_language(language)
        if catalog is not None:
            raise ValueError('extract does not consume a catalog')
    elif action == 'export':
        if language is not None or catalog is None:
            raise ValueError('export takes its language from the required catalog')
        language, replacements, catalog_digest = translations(catalog, comments)
    else:
        raise ValueError('unknown config localization operation')
    with fresh_output(output, source) as stage:
        if action == 'extract':
            document = {'schema_version': 1, 'language': language,
                'comments': [{'id': identity, 'source_sha256': entry['sha256'],
                              'source': entry['text'], 'translation': ''}
                             for identity, entry in comments.items()]}
            (stage / 'catalog.json').write_text(json.dumps(document,
                ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
        outputs = {}
        translated = []
        if action == 'export':
            for name, entry in files.items():
                lines = entry['lines'].copy()
                for number, comment in entry['selected'].items():
                    replacement = replacements.get(comment['id'], '')
                    if replacement:
                        lines[number - 1] = b'# ' + replacement.encode('utf-8') + line_ending(lines[number - 1])
                        translated.append(comment['id'])
                data = b''.join(lines)
                destination = stage / name
                destination.parent.mkdir(parents=True, exist_ok=True)
                destination.write_bytes(data)
                outputs[name] = digest(data)
        operation = {'action': action, 'language': language,
            'manifest_sha256': manifest_digest, 'catalog_sha256': catalog_digest,
            'source_sha256': {name: digest(entry['data']) for name, entry in files.items()},
            'selected_comments': len(comments), 'translated_ids': translated,
            'fallback_comments': len(comments) - len(translated), 'output_sha256': outputs}
        (stage / 'operation.json').write_text(json.dumps(operation, indent=2) + '\n', encoding='utf-8')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=('extract', 'export'))
    parser.add_argument('--source', type=Path, default=ROOT)
    parser.add_argument('--manifest', type=Path)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--language')
    parser.add_argument('--catalog', type=Path)
    args = parser.parse_args()
    try:
        maintain(args.source, args.output, args.action, args.language,
                 args.catalog, args.manifest)
    except (OSError, ValueError) as error:
        print(f'config localization: {error}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
