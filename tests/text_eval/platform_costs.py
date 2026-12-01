#!/usr/bin/env python3
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License, version 2 or later.
"""Bounded Debian/FreeBSD installed-cost observations for two named ELF files.

No installation, network, candidate execution or complete-toolchain inference.
FreeBSD pkg-query(8): %sb installed bytes, %dn dependency name, %L license.
"""
import argparse
import json
import os
from pathlib import Path
import platform
import re
import selectors
import shutil
import signal
import subprocess
import time

import costs


LIMIT = 2 * 1024 * 1024
TOTAL = 16 * 1024 * 1024
PACKAGE_LIMIT = 4096
FILE_LIMIT = 512 * 1024 * 1024
NAME = re.compile(r'[A-Za-z0-9][A-Za-z0-9+_.-]*')


def command(argv, budget=LIMIT):
    """Drain both pipes with a hard byte cap and one 30-second deadline."""
    chunks = {'stdout': bytearray(), 'stderr': bytearray()}
    if budget <= 0:
        raise RuntimeError('total tool output cap exhausted')
    with subprocess.Popen(argv, stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE,
                          start_new_session=True) as process:
        deadline = time.monotonic() + 30
        try:
            with selectors.DefaultSelector() as ready:
                for name in chunks:
                    stream = getattr(process, name)
                    os.set_blocking(stream.fileno(), False)
                    ready.register(stream, selectors.EVENT_READ, name)
                while ready.get_map():
                    left = deadline - time.monotonic()
                    if left <= 0:
                        raise RuntimeError('tool deadline: ' + argv[0])
                    for key, _ in ready.select(left):
                        block = os.read(key.fd, 65536)
                        if not block:
                            ready.unregister(key.fileobj)
                            continue
                        chunks[key.data].extend(block)
                        if sum(map(len, chunks.values())) > min(LIMIT, budget):
                            raise RuntimeError('tool output cap: ' + argv[0])
            code = process.wait(timeout=max(0.001, deadline - time.monotonic()))
        except BaseException:
            try:
                os.killpg(process.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
            process.wait(timeout=2)
            raise
    return dict(argv=argv, returncode=code,
                **{name: value.decode('utf-8', errors='strict')
                   for name, value in chunks.items()})


def write(out, name, value):
    data = (json.dumps(value, indent=2) + '\n').encode()
    existing = sum(p.stat().st_size for p in out.rglob('*')
                   if p.is_file() and p != out / name)
    # Reserve one full record for final failure/status evidence on every path.
    budget = TOTAL if name == 'evidence.json' else TOTAL - LIMIT
    if len(data) > LIMIT or existing + len(data) > budget:
        raise RuntimeError('evidence output exceeds per-file/total bound')
    (out / name).write_bytes(data)


def checked_file(path):
    path = path.resolve(strict=True)
    if not path.is_file() or path.stat().st_size > FILE_LIMIT:
        raise RuntimeError('missing/oversized regular file: ' + str(path))
    return path


def parse_freebsd(packages, dependencies, licenses):
    result = {}
    for line in packages.splitlines():
        row = line.split('\t')
        if len(row) != 3:
            raise RuntimeError('invalid pkg installed-metadata framing')
        name, version, size = row
        if (not NAME.fullmatch(name) or len(name) > 256 or not version or
                len(version) > 256 or any(c.isspace() or ord(c) < 32
                for c in version) or not size.isascii() or
                not size.isdigit() or int(size) > (1 << 63) - 1 or
                name in result or len(result) >= PACKAGE_LIMIT):
            raise RuntimeError('invalid/duplicate/oversized pkg metadata')
        result[name] = dict(name=name, version=version,
            installed_size_bytes=int(size), dependencies=[], licenses=[])
    if not result:
        raise RuntimeError('empty installed package database')
    for source, field in ((dependencies, 'dependencies'),
                          (licenses, 'licenses')):
        for line in source.splitlines():
            row = line.split('\t')
            if len(row) != 2 or row[0] not in result:
                raise RuntimeError('invalid pkg relation framing/parent')
            if row[1] and (field != 'dependencies' or NAME.fullmatch(row[1])):
                if row[1] not in result[row[0]][field]:
                    result[row[0]][field].append(row[1])
            elif row[1]:
                raise RuntimeError('invalid pkg dependency name')
    return result


class Debian(costs.Debian):
    """Preserve direct policy; prove a unique installed virtual fallback."""
    def __init__(self, out):
        super().__init__(out)
        run = costs.command(['dpkg', '--print-architecture'])
        self.native_arch = run['stdout'].strip()
        if run['returncode'] or not re.fullmatch(r'[a-z0-9-]+',
                                                self.native_arch):
            raise RuntimeError('native Debian architecture unavailable')
        self.provided_versions = {}

    def resolve(self, group):
        direct = super().resolve(group)
        if direct['chosen'] is not None:
            return direct
        reasons = []
        for alternative, failed in zip(group.split('|'), direct['unresolved']):
            match = re.fullmatch(r'([a-z0-9][a-z0-9+.-]*)'
                r'(?::([a-z0-9-]+))?'
                r'(?:\s*\((>=|<=|=|<<|>>)\s*([^()\s]+)\))?',
                alternative.strip())
            if not match or failed['reason'] == 'ambiguous':
                continue
            name, qualifier, relation, requested = match.groups()
            # :any needs Multi-Arch metadata not retained by the shared query.
            if qualifier == 'any':
                reasons.append(dict(alternative=alternative,
                    reason='virtual :any requires uncollected Multi-Arch data'))
                continue
            arch = (self.native_arch if qualifier in (None, 'native')
                    else qualifier)
            matches = {}
            for package in sorted(set(self.provides.get(name, []))):
                item = self.packages[package]
                if item['architecture'] not in (arch, 'all'):
                    continue
                for entry in item['provides'].split(','):
                    provided = re.fullmatch(r'([a-z0-9][a-z0-9+.-]*)'
                        r'(?::([a-z0-9-]+))?'
                        r'(?:\s*\(=\s*([^()\s]+)\))?', entry.strip())
                    if not provided:
                        continue
                    alias, provided_arch, version = provided.groups()
                    if alias != name or provided_arch not in (None, arch):
                        continue
                    # Debian Policy 7.5: versioned requirements compare the
                    # Provides version; an unversioned Provides cannot match.
                    if relation:
                        if version is None:
                            continue
                        key = (version, relation, requested)
                        if key not in self.provided_versions:
                            run = costs.command(['dpkg', '--compare-versions',
                                version, relation, requested])
                            if run['returncode'] not in (0, 1):
                                raise RuntimeError('provided version check')
                            self.provided_versions[key] = run['returncode'] == 0
                        if not self.provided_versions[key]:
                            continue
                    matches[package] = dict(provides=entry.strip(),
                        provided_version=version,
                        architecture=item['architecture'])
            if len(matches) == 1:
                chosen = next(iter(matches))
                return dict(requested=group, chosen=chosen,
                    rule='unique compatible installed virtual provider',
                    provided=matches[chosen],
                    direct_unresolved=direct['unresolved'],
                    earlier_virtual_unresolved=reasons)
            reasons.append(dict(alternative=alternative,
                reason='ambiguous' if matches else 'no compatible provider',
                candidates=sorted(matches)))
        return dict(direct, virtual_unresolved=reasons)


class FreeBSD:
    def __init__(self, out, runner=None):
        rows = []
        self.runner = runner
        for name, query in (('packages', '%n\t%v\t%sb'),
                            ('dependencies', '%n\t%dn'),
                            ('licenses', '%n\t%L')):
            run = (runner or command)(['pkg', 'query', '-a', query])
            write(out, 'pkg-' + name + '.json', run)
            if run['returncode'] != 0:
                raise RuntimeError('pkg metadata unavailable: ' + name)
            rows.append(run['stdout'])
        self.packages = parse_freebsd(*rows)
        self.owners = {}
        self.identifiers = {n + '-' + p['version']: n
                            for n, p in self.packages.items()}
        if len(self.identifiers) != len(self.packages):
            raise RuntimeError('ambiguous pkg name-version identifiers')

    def closure(self, roots):
        pending, seen, edges, unresolved = list(roots), set(), [], []
        while pending:
            name = pending.pop()
            if name in seen:
                continue
            if name not in self.packages:
                unresolved.append(name)
                continue
            seen.add(name)
            for dependency in self.packages[name]['dependencies']:
                if len(edges) >= 16384:
                    raise RuntimeError('package edge bound exceeded')
                edges.append({'parent': name, 'dependency': dependency})
                pending.append(dependency)
        return dict(roots=roots, packages=sorted(seen), edges=edges,
                    unresolved=sorted(set(unresolved)),
                    status='partial' if unresolved else
                    'complete for specified installed package roots')

    def owner(self, path):
        path = checked_file(path)
        if str(path) not in self.owners:
            run = (self.runner or command)(['pkg', 'which', '-q', str(path)])
            lines = run['stdout'].splitlines()
            names = [self.identifiers[v] for v in lines
                     if v in self.identifiers]
            if (run['returncode'] not in (0, 1) or len(lines) > 1 or
                    (run['returncode'] == 0 and len(names) != 1) or
                    (run['returncode'] == 1 and lines)):
                raise RuntimeError('unresolved pkg which identity/framing')
            self.owners[str(path)] = dict(packages=names, queries=[run],
                status='owned' if names else 'unowned; base/private unknown')
        return self.owners[str(path)]


def package_bytes(db, names):
    sizes = [p.get('installed_size_bytes',
                   None if p.get('installed_size_kib') is None else
                   p['installed_size_kib'] * 1024)
             for p in (db.packages[n] for n in names)]
    return None if None in sizes else sum(sizes)


def closure(db, roots):
    value = db.closure(roots)
    value['observed_package_bytes'] = package_bytes(db, value['packages'])
    value['installed_size_bytes'] = (None if value['unresolved'] else
                                     value['observed_package_bytes'])
    value['size_scope'] = ('specified installed packages only; '
                           'excludes unowned files')
    return value


def inventory(path, db):
    value = costs.inventory(checked_file(path), db)
    header = str(path) + ':'
    if (platform.system() == 'FreeBSD' and
            value['loader']['stdout'].splitlines()[:1] == [header]):
        # FreeBSD ldd's main-file heading is not a failed library resolution.
        value['unresolved_runtime_paths'] = [p for p in
            value['unresolved_runtime_paths'] if p != header]
        value['ignored_loader_header'] = header
    value['runtime_resolution_complete'] = (
        value['readelf']['returncode'] == 0 and
        (value['loader']['returncode'] == 0 or
         value['static_loader_observation']) and
        'not found' not in value['loader']['stdout'] +
        value['loader']['stderr'] and not value['unresolved_runtime_paths'])
    value['binary_owner'] = db.owner(path)
    roots = sorted(set(value['runtime_package_closure']['roots']) |
                   set(value['binary_owner']['packages']))
    value['runtime_package_closure'] = closure(db, roots)
    value['unowned_files'] = [dict(path=f['path'], bytes=f['bytes'],
        status='unowned; base/private provenance not established')
        for f in value['runtime_files'] if not f['owner']['packages']]
    if not value['binary_owner']['packages']:
        value['unowned_files'].append(dict(path=str(path),
            bytes=value['binary_bytes'], status='unowned named executable'))
    value['unowned_file_bytes'] = sum(f['bytes']
                                      for f in value['unowned_files'])
    return value


def compare(candidate, baseline, db):
    current = candidate['runtime_package_closure']
    previous = baseline['runtime_package_closure']
    added = sorted(set(current['packages']) - set(previous['packages']))
    identities = {tuple(f['host_file_identity'])
                  for f in baseline['runtime_files']}
    files = [f for f in candidate['runtime_files']
             if tuple(f['host_file_identity']) not in identities]
    return dict(package_roots_basis='actual ELF/executable package owners',
        baseline_binary=baseline['binary'],
        candidate_binary=candidate['binary'],
        full_candidate_package_bytes=current['installed_size_bytes'],
        full_baseline_package_bytes=previous['installed_size_bytes'],
        incremental_packages=added,
        incremental_package_bytes=None if current['unresolved'] or
            previous['unresolved'] else package_bytes(db, added),
        incremental_runtime_files=[f['path'] for f in files],
        incremental_runtime_file_bytes=sum(f['bytes'] for f in files),
        binary_bytes_delta=candidate['binary_bytes'] - baseline['binary_bytes'],
        limits='package and ELF byte costs are separate, not additive; '
               'unowned files and full OS/toolchain costs remain separate')


def run(args):
    out = args.out.resolve()
    out.mkdir()  # Never write over a prior or shared evidence directory.
    result = dict(status='initial', platform=platform.uname()._asdict(),
        collector_sha256=costs.sha(Path(__file__)),
        shared_collector_sha256=costs.sha(Path(costs.__file__)),
        limits=['specified package closures, not complete OS/install costs',
                'base/private/unowned files retain actual ELF bytes separately',
                'named build roots exclude unenumerated toolchain/SDK costs',
                'package licenses are metadata/documents, not legal advice'])
    write(out, 'evidence.json', result)
    original_sha, original_command = costs.sha, costs.command
    queried_bytes = 0

    def bounded_command(argv):
        nonlocal queried_bytes
        value = command(argv, TOTAL - queried_bytes)
        queried_bytes += len(value['stdout'].encode()) + len(
            value['stderr'].encode())
        return value

    costs.command = bounded_command
    costs.sha = lambda path: original_sha(checked_file(path))
    try:
        if len(args.build_root) > PACKAGE_LIMIT:
            raise RuntimeError('specified build roots exceed 4096')
        system = platform.system()
        if system not in ('Linux', 'FreeBSD'):
            raise RuntimeError('requires Debian Linux or FreeBSD pkg metadata')
        db = Debian(out) if system == 'Linux' else FreeBSD(
            out, bounded_command)
        if len(db.packages) > PACKAGE_LIMIT:
            raise RuntimeError('installed package count exceeds 4096')
        baseline = inventory(args.baseline.resolve(strict=True), db)
        write(out, 'baseline.json', baseline)
        candidate = inventory(args.candidate.resolve(strict=True), db)
        write(out, 'candidate.json', candidate)
        write(out, 'comparison.json', compare(candidate, baseline, db))
        build = closure(db, args.build_root) if args.build_root else {
            'status': 'unavailable; no specified build roots',
            'packages': [], 'unresolved': [], 'installed_size_bytes': None}
        build['incremental_build_bytes'] = None
        build['incremental_build_status'] = (
            'unavailable; baseline build roots and full toolchain unspecified')
        write(out, 'build.json', build)
        names = sorted(set(build['packages']) |
            set(candidate['runtime_package_closure']['packages']) |
            set(baseline['runtime_package_closure']['packages']))
        write(out, 'packages.json', {n: db.packages[n] for n in names})
        if system == 'Linux':
            existing = sum(p.stat().st_size for p in out.rglob('*')
                           if p.is_file())
            budget = max(0, min(LIMIT, TOTAL - existing - 2 * LIMIT))
            licenses = costs.copy_licenses(out, db, names, budget)
        else:
            licenses = {n: dict(licenses=db.packages[n]['licenses'],
                status='installed pkg license metadata only') for n in names}
        write(out, 'licenses.json', licenses)
        compiler = shutil.which('cc')
        result['compiler'] = dict(status='unavailable') if not compiler else {
            'path': str(checked_file(Path(compiler))),
            'sha256': costs.sha(Path(compiler)),
            'owner': db.owner(Path(compiler)),
            'version': bounded_command([compiler, '--version']),
            'scope': 'one selected cc executable; not complete toolchain'}
        unresolved = any(c['unresolved'] for c in (
            candidate['runtime_package_closure'],
            baseline['runtime_package_closure'], build)) or not all(
                v['runtime_resolution_complete'] for v in (candidate, baseline))
        unresolved = unresolved or any(v['runtime_package_closure'][
            'installed_size_bytes'] is None for v in (candidate, baseline))
        unresolved = unresolved or bool(args.build_root and
            build['installed_size_bytes'] is None)
        result.update(status='partial; unresolved package/ELF observations' if
            unresolved else 'collected with explicit package/ELF cost limits',
            accepted_specified_closures=not unresolved)
        return 1 if unresolved else 0
    except BaseException as error:
        result.update(status='failed; partial receipts retained',
                      error=repr(error))
        raise
    finally:
        costs.sha, costs.command = original_sha, original_command
        result['queried_output_bytes'] = queried_bytes
        write(out, 'evidence.json', result)


def build_parser():
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    parser.add_argument('--candidate', type=Path, required=True)
    parser.add_argument('--baseline', type=Path, required=True)
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--build-root', action='append', default=[])
    return parser


if __name__ == '__main__':
    raise SystemExit(run(build_parser().parse_args()))
