#!/usr/bin/env python3
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License, version 2 or later.
"""Pure synthetic package records; these are not native collection evidence."""
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import platform_costs as collector


def database(rows='shared\t1.0\t100\nextra\t2.0\t50\n',
             deps='extra\tshared\n', licenses='shared\tBSD2CLAUSE\n'):
    db = collector.FreeBSD.__new__(collector.FreeBSD)
    db.packages = collector.parse_freebsd(rows, deps, licenses)
    db.owners = {}
    db.runner = None
    db.identifiers = {n + '-' + p['version']: n
                      for n, p in db.packages.items()}
    return db


class PackageRecords(unittest.TestCase):
    def test_cycle_and_shared_increment(self):
        db = database(deps='extra\tshared\nshared\textra\n')
        value = collector.closure(db, ['extra'])
        self.assertEqual(value['packages'], ['extra', 'shared'])
        self.assertEqual(value['installed_size_bytes'], 150)
        self.assertEqual(len(value['edges']), 2)
        db = database()
        baseline = dict(binary='Form', binary_bytes=30,
            runtime_package_closure=collector.closure(db, ['shared']),
            runtime_files=[dict(path='/shared', bytes=10,
                                host_file_identity=[1, 1])])
        candidate = dict(binary='candidate', binary_bytes=45,
            runtime_package_closure=collector.closure(db, ['extra']),
            runtime_files=baseline['runtime_files'] + [dict(path='/extra',
                bytes=7, host_file_identity=[1, 2])])
        value = collector.compare(candidate, baseline, db)
        self.assertEqual(value['incremental_packages'], ['extra'])
        self.assertEqual(value['incremental_package_bytes'], 50)
        self.assertEqual(value['full_candidate_package_bytes'], 150)
        self.assertEqual(value['incremental_runtime_file_bytes'], 7)
        self.assertEqual(value['binary_bytes_delta'], 15)

    def test_unresolved_is_not_complete_or_zero(self):
        db = database(deps='extra\tmissing\n')
        value = collector.closure(db, ['extra', 'unknown-root'])
        self.assertEqual(value['status'], 'partial')
        self.assertEqual(value['installed_size_bytes'], None)
        self.assertEqual(value['unresolved'], ['missing', 'unknown-root'])
        self.assertEqual(value['observed_package_bytes'], 50)

    def test_owner_uses_whole_name_version(self):
        db = database('lib-with-hyphens\t1.2_3\t50\n', '', '')
        with tempfile.TemporaryDirectory() as directory:
            file = Path(directory) / 'library.so'
            file.write_bytes(b'synthetic fixture')
            with patch.object(collector, 'command', return_value=dict(
                    returncode=0, stdout='lib-with-hyphens-1.2_3\n')):
                self.assertEqual(db.owner(file)['packages'],
                                 ['lib-with-hyphens'])
            db.owners.clear()
            with patch.object(collector, 'command', return_value=dict(
                    returncode=0, stdout='lib-with-hyphens-unknown\n')):
                with self.assertRaises(RuntimeError):
                    db.owner(file)

    def test_license_rows_and_invalid_framing(self):
        db = database(licenses='shared\tBSD2CLAUSE\nshared\tMIT\n')
        self.assertEqual(db.packages['shared']['licenses'],
                         ['BSD2CLAUSE', 'MIT'])
        for rows, deps in [('bad\t1\t-1\n', ''),
                           ('bad\t1\t1\nbad\t1\t2\n', ''),
                           ('bad\t1\t1\n', 'absent\tbad\n')]:
            with self.subTest(rows=rows, deps=deps):
                with self.assertRaises(RuntimeError):
                    collector.parse_freebsd(rows, deps, '')

    def test_output_guard_and_file_limit(self):
        with tempfile.TemporaryDirectory() as directory:
            out = Path(directory)
            with patch.object(collector, 'LIMIT', 128):
                with self.assertRaises(RuntimeError):
                    collector.write(out, 'oversize.json', 'x' * 129)
            file = out / 'file'
            file.write_bytes(b'12345')
            with patch.object(collector, 'FILE_LIMIT', 4):
                with self.assertRaises(RuntimeError):
                    collector.checked_file(file)


def debian(providers):
    db = collector.Debian.__new__(collector.Debian)
    db.native_arch, db.provided_versions = 'arm64', {}
    db.packages, db.names, db.provides, db.versions = {}, {}, {}, {}
    for name, architecture, version, provides in providers:
        db.packages[name] = dict(architecture=architecture, version=version,
                                 provides=provides)
        db.names[name] = [name]
        for entry in provides.split(','):
            alias = entry.strip().split()[0].split(':')[0]
            db.provides.setdefault(alias, []).append(name)
    return db


class VirtualProviders(unittest.TestCase):
    def test_unique_unversioned_and_direct_precedence(self):
        db = debian([('replacement', 'arm64', '9', 'virtual')])
        self.assertEqual(db.resolve('virtual')['chosen'], 'replacement')
        self.assertEqual(db.resolve('virtual:arm64')['chosen'], 'replacement')
        db = debian([('replacement', 'all', '9', 'virtual')])
        self.assertEqual(db.resolve('virtual:native')['chosen'], 'replacement')
        db = debian([('replacement', 'all', '9', 'virtual'),
                     ('virtual', 'arm64', '1', 'unrelated')])
        self.assertEqual(db.resolve('virtual')['chosen'], 'virtual')
        self.assertEqual(db.resolve('absent | virtual')['chosen'], 'virtual')

    def test_compares_provided_version_not_package_version(self):
        db = debian([('replacement', 'arm64', '99', 'virtual (= 2.0)')])
        with patch.object(collector.costs, 'command',
                          return_value={'returncode': 0}) as run:
            self.assertEqual(db.resolve('virtual (>= 1.0)')['chosen'],
                             'replacement')
            run.assert_called_once_with(['dpkg', '--compare-versions',
                                         '2.0', '>=', '1.0'])
        with patch.object(collector.costs, 'command',
                          return_value={'returncode': 1}) as run:
            self.assertIsNone(db.resolve('virtual (>= 3.0)')['chosen'])
            run.assert_called_once_with(['dpkg', '--compare-versions',
                                         '2.0', '>=', '3.0'])

    def test_ambiguous_providers_remain_unresolved(self):
        db = debian([('first', 'arm64', '1', 'virtual'),
                     ('second', 'arm64', '2', 'virtual')])
        value = db.resolve('virtual')
        self.assertIsNone(value['chosen'])
        self.assertEqual(value['virtual_unresolved'][0]['reason'], 'ambiguous')

    def test_unversioned_architecture_and_syntax_rejections(self):
        for provided, arch, requested in (
                ('virtual', 'arm64', 'virtual (>= 1.0)'),
                ('virtual (= 1.0)', 'amd64', 'virtual'),
                ('virtual:amd64', 'arm64', 'virtual:arm64'),
                ('virtual (>= 1.0)', 'arm64', 'virtual'),
                ('virtual', 'arm64', 'virtual:any')):
            with self.subTest(provided=provided, arch=arch,
                              requested=requested):
                db = debian([('replacement', arch, '99', provided)])
                with patch.object(collector.costs, 'command') as run:
                    self.assertIsNone(db.resolve(requested)['chosen'])
                    run.assert_not_called()


if __name__ == '__main__':
    unittest.main()
