# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; either version 2, or any later version.
"""Optional config-comment exports preserve all executable source bytes."""
import copy
import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from common import ROOT
import config_localization as localization


class ConfigLocalizationTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory(prefix='fvwm config comments ')
        self.root = Path(self.temporary.name)
        self.source = self.root / 'source'
        (self.source / 'default-config').mkdir(parents=True)
        self.originals = {
            'default-config/config':
                b'# Intro.\r\nColorset 0 fg #ffffff\r\nRead "name#literal"\r\n',
            'default-config/desktop.fvwm':
                b'# Desktop.\nStyle * BorderWidth 1, \\\n    HandleWidth 4\n# Final.'}
        for name, data in self.originals.items():
            (self.source / name).write_bytes(data)
        self.manifest = self.root / 'manifest.json'
        self.write_manifest()
        self.catalog = self.root / 'catalog.json'

    def tearDown(self):
        self.temporary.cleanup()

    def write_manifest(self):
        files = []
        for name in localization.CONFIGS:
            data = (self.source / name).read_bytes()
            comments = []
            for number, line in enumerate(data.splitlines(keepends=True), 1):
                if line.startswith(b'# '):
                    comments.append({'id': name.rsplit('/', 1)[-1] + '.comment-' + str(number),
                        'line': number, 'sha256': hashlib.sha256(line).hexdigest(),
                        'text': line.rstrip(b'\r\n')[2:].decode()})
            files.append({'path': name, 'sha256': hashlib.sha256(data).hexdigest(),
                          'comments': comments})
        self.manifest.write_text(json.dumps({'schema_version': 1, 'files': files}))

    def extract(self):
        output = self.root / 'extracted'
        localization.maintain(self.source, output, 'extract', language='fr', manifest=self.manifest)
        return json.loads((output / 'catalog.json').read_text())

    def export(self, catalog, name='exported'):
        self.catalog.write_text(json.dumps(catalog))
        output = self.root / name
        localization.maintain(self.source, output, 'export', catalog=self.catalog, manifest=self.manifest)
        return output

    def test_extract_carries_exact_source_hashes_and_stable_ids(self):
        catalog = self.extract()
        self.assertEqual(catalog['language'], 'fr')
        self.assertEqual([entry['id'] for entry in catalog['comments']],
                         ['config.comment-1', 'desktop.fvwm.comment-1', 'desktop.fvwm.comment-4'])
        self.assertTrue(all(entry['translation'] == '' for entry in catalog['comments']))
        self.assertEqual(catalog['comments'][0]['source_sha256'],
                         hashlib.sha256(b'# Intro.\r\n').hexdigest())
        self.assertEqual(self.originals, {name: (self.source / name).read_bytes()
                                         for name in self.originals})

    def test_export_changes_only_selected_comment_bytes_and_keeps_line_endings(self):
        catalog = self.extract()
        catalog['comments'][0]['translation'] = 'Présentation de la configuration.'
        catalog['comments'][2]['translation'] = 'Dernier commentaire.'
        # Omitted entries retain the exact English bytes.
        del catalog['comments'][1]
        output = self.export(catalog)
        self.assertEqual((output / 'default-config/config').read_bytes(),
                         self.originals['default-config/config'].replace(b'# Intro.',
                             '# Présentation de la configuration.'.encode()))
        self.assertEqual((output / 'default-config/desktop.fvwm').read_bytes(),
                         self.originals['default-config/desktop.fvwm'].replace(b'# Final.',
                             b'# Dernier commentaire.'))
        operation = json.loads((output / 'operation.json').read_text())
        self.assertEqual(operation['translated_ids'], ['config.comment-1', 'desktop.fvwm.comment-4'])
        self.assertEqual(operation['fallback_comments'], 1)
        self.assertEqual(self.originals, {name: (self.source / name).read_bytes()
                                         for name in self.originals})

    def test_empty_or_missing_translations_reproduce_all_source_bytes(self):
        catalog = self.extract()
        for number, entries in enumerate((catalog['comments'], [])):
            catalog['comments'] = entries
            output = self.export(catalog, 'fallback-' + str(number))
            self.assertEqual(self.originals, {name: (output / name).read_bytes()
                                             for name in self.originals})

    def test_edited_source_or_comment_hash_drift_produces_no_output(self):
        catalog = self.extract()
        for name in self.originals:
            path = self.source / name
            path.write_bytes(self.originals[name] + b'\n# Edited source.\n')
            with self.assertRaisesRegex(ValueError, 'source changed'):
                self.export(catalog)
            self.assertFalse((self.root / 'exported').exists())
            path.write_bytes(self.originals[name])
        manifest = json.loads(self.manifest.read_text())
        manifest['files'][0]['comments'][0]['sha256'] = '0' * 64
        self.manifest.write_text(json.dumps(manifest))
        with self.assertRaisesRegex(ValueError, 'comment source changed'):
            self.export(catalog)
        self.assertFalse((self.root / 'exported').exists())

    def test_manifest_rejects_comments_inside_a_continued_command(self):
        path = self.source / 'default-config/config'
        path.write_bytes(b'Style * Font \\\n# Intro.\n  fixed\n')
        self.write_manifest()
        with self.assertRaisesRegex(ValueError, 'continued command'):
            localization.maintain(self.source, self.root / 'bad', 'extract',
                                  language='fr', manifest=self.manifest)
        self.assertFalse((self.root / 'bad').exists())

    def test_invalid_translation_or_catalog_identity_is_rejected_atomically(self):
        catalog = self.extract()
        for text in ('First\nExec bad', 'First\rExec bad', 'bad\x00text',
                     'trailing \\', 'line\u2028break', ['not text']):
            candidate = copy.deepcopy(catalog)
            candidate['comments'][0]['translation'] = text
            with self.subTest(text=text), self.assertRaises(ValueError):
                self.export(candidate)
            self.assertFalse((self.root / 'exported').exists())
        for field, value in (('id', 'unknown'), ('source_sha256', '0' * 64),
                             ('source', 'Edited English')):
            candidate = copy.deepcopy(catalog)
            candidate['comments'][0][field] = value
            with self.subTest(field=field), self.assertRaises(ValueError):
                self.export(candidate)
            self.assertFalse((self.root / 'exported').exists())
        candidate = copy.deepcopy(catalog)
        candidate['comments'] = [candidate['comments'][0], candidate['comments'][0]]
        with self.assertRaisesRegex(ValueError, 'duplicate comment ID'):
            self.export(candidate)

    def test_fresh_output_and_source_boundaries_remain_in_force(self):
        catalog = self.extract()
        output = self.export(catalog)
        before = (output / 'operation.json').read_bytes()
        with self.assertRaisesRegex(ValueError, 'already exists'):
            self.export(catalog)
        self.assertEqual((output / 'operation.json').read_bytes(), before)
        with self.assertRaisesRegex(ValueError, 'outside source components'):
            self.export(catalog, 'source/default-config/new-export')
        self.assertFalse((self.source / 'default-config/new-export').exists())

    def test_repository_manifest_is_current_and_selects_only_approved_comments(self):
        files, comments, _ = localization.inventory(ROOT)
        self.assertEqual(set(files), set(localization.CONFIGS))
        self.assertEqual(len(comments), 28)
        self.assertEqual(comments['baseline.summary']['line'], 1)
        self.assertEqual(comments['baseline.personal-overrides']['line'], 2)
        self.assertEqual(comments['baseline.toolkit-themes']['line'], 3)


if __name__ == '__main__':
    unittest.main()
