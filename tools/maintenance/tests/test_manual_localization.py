# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; either version 2, or any later version.
"""Offline manual review inputs include generated bodies and publish atomically."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import manual_localization


class ManualLocalizationTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix='fvwm manual review ')
        self.root = Path(self.temp.name)
        self.source = self.root / 'source'
        self.doc = self.source / 'doc'
        self.doc.mkdir(parents=True)
        self.manifest = {
            'pages': ['FvwmIconMan', 'fvwm3'],
            'split_pages': ['fvwm3commands', 'fvwm3menus', 'fvwm3styles'],
            'sections': ['commands', 'menus', 'styles'],
        }
        self.original = {
            'FvwmIconMan.adoc': b'= ICONMAN(1)\n\n....\nModule FvwmIconMan\n....\n',
            'fvwm3.adoc': b'= FVWM3(1)\ninclude::fvwm3_manpage_source.adoc[]\n',
            'fvwm3commands.adoc': b'= COMMANDS(1)\ninclude::fvwm3_commands.ad[]\n',
            'fvwm3menus.adoc': b'= MENUS(1)\ninclude::fvwm3_menus.ad[]\n',
            'fvwm3styles.adoc': b'= STYLES(1)\ninclude::fvwm3_styles.ad[leveloffset=-1]\n',
            'fvwm3_manpage_source.adoc': (
                b"// BEGIN 'commands'\n"
                b'== Commands\n\n....\nAddToMenu Test "Close" Close\n....\n'
                b"// END 'commands'\n"
                b"// BEGIN 'menus'\n== Menus\n// END 'menus'\n"
                b"// BEGIN 'styles'\n== Styles\n// END 'styles'\n"
            ),
        }
        for name, content in self.original.items():
            (self.doc / name).write_bytes(content)
        self.output = self.root / 'review inputs'
        self.manifest_patch = patch('manual_localization.manual_manifest',
                                    return_value=self.manifest)
        self.manifest_patch.start()
        self.addCleanup(self.manifest_patch.stop)

    def tearDown(self):
        self.temp.cleanup()

    def inventory(self):
        return json.loads((self.output / 'inventory.json').read_text())

    def test_default_prepares_all_sources_and_generated_bodies_without_tool(self):
        with patch('manual_localization.subprocess.run') as run:
            manual_localization.prepare(self.source, self.output)
        run.assert_not_called()
        records = {row['id']: row for row in self.inventory()['sources']}
        self.assertEqual(len(records), 9)
        for name, content in self.original.items():
            self.assertEqual((self.output / 'sources' / name).read_bytes(), content)
            self.assertEqual((self.doc / name).read_bytes(), content)
        for name in self.manifest['sections']:
            record = records['doc/fvwm3_' + name + '.ad']
            self.assertEqual(record['source'], 'doc/fvwm3_manpage_source.adoc')
            self.assertEqual(record['section'], name)
            self.assertEqual(record['source_sha256'], hashlib.sha256(
                self.original['fvwm3_manpage_source.adoc']).hexdigest())
        self.assertIn(b'AddToMenu Test "Close" Close',
                      (self.output / 'sources/fvwm3_commands.ad').read_bytes())

    def test_split_subset_extracts_wrapper_and_complete_body(self):
        calls = []

        def extract(command, cwd, **kwargs):
            calls.append(command)
            self.assertEqual(kwargs, {'check': True, 'timeout': 120})
            self.assertTrue((Path(cwd) / 'sources/fvwm3commands.adoc').is_file())
            self.assertTrue((Path(cwd) / 'sources/fvwm3_commands.ad').is_file())
            template = Path(cwd) / command[command.index('-p') + 1]
            template.write_text('msgid "review"\nmsgstr ""\n')

        with patch('manual_localization.subprocess.run', side_effect=extract):
            manual_localization.prepare(self.source, self.output,
                                        ['fvwm3commands'], True, 'local-po4a')
        self.assertEqual(len(calls), 2)
        self.assertEqual({command[command.index('-m') + 1] for command in calls},
                         {'sources/fvwm3commands.adoc', 'sources/fvwm3_commands.ad'})
        self.assertTrue(all(command[0] == 'local-po4a' for command in calls))
        self.assertEqual(self.inventory()['pages'], ['fvwm3commands'])
        self.assertEqual(len(self.inventory()['sources']), 2)
        for record in self.inventory()['sources']:
            content = (self.output / record['template']).read_bytes()
            self.assertEqual(record['template_sha256'],
                             hashlib.sha256(content).hexdigest())

    def test_failed_extraction_discards_all_partial_output(self):
        calls = []

        def fail_second(command, cwd, **kwargs):
            calls.append(command)
            (Path(cwd) / command[command.index('-p') + 1]).write_text('partial')
            if len(calls) == 2:
                raise subprocess.CalledProcessError(1, command)

        with patch('manual_localization.subprocess.run', side_effect=fail_second):
            with self.assertRaises(subprocess.CalledProcessError):
                manual_localization.prepare(self.source, self.output,
                                            ['fvwm3commands'], True)
        self.assertFalse(self.output.exists())
        self.assertFalse(list(self.root.glob('.fvwm-maint-*')))
        for name, content in self.original.items():
            self.assertEqual((self.doc / name).read_bytes(), content)

    def test_successful_extractor_must_create_nonempty_template(self):
        with patch('manual_localization.subprocess.run'):
            with self.assertRaisesRegex(ValueError, 'no template'):
                manual_localization.prepare(self.source, self.output,
                                            ['FvwmIconMan'], True)
        self.assertFalse(self.output.exists())

    def test_invalid_selection_and_existing_output_are_preserved(self):
        for pages in ([], ['unknown'], ['FvwmIconMan', 'FvwmIconMan']):
            with self.assertRaises(ValueError):
                manual_localization.prepare(self.source, self.output, pages)
            self.assertFalse(self.output.exists())
        self.output.mkdir()
        evidence = self.output / 'previous evidence'
        evidence.write_text('preserve')
        with self.assertRaises(ValueError):
            manual_localization.prepare(self.source, self.output, ['FvwmIconMan'])
        self.assertEqual(evidence.read_text(), 'preserve')


if __name__ == '__main__':
    unittest.main()
