#!/usr/bin/env python3
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License, version 2 or later.
"""Observe Debian text-evaluation costs, without making adoption decisions."""
import argparse
import ctypes
import ctypes.util
import hashlib
import json
from pathlib import Path
import platform
import re
import subprocess


BACKENDS = ('scalar', 'utf8proc', 'libgrapheme', 'xtext', 'xft-scalar',
            'harfbuzz', 'pangoxft', 'pangocairo')
DEVEL = {
    'scalar': [], 'utf8proc': ['libutf8proc-dev'], 'libgrapheme': [],
    'xtext': [], 'xft-scalar': ['libxft-dev', 'libfribidi-dev',
        'libfontconfig-dev'],
    'harfbuzz': ['libharfbuzz-dev', 'libfreetype-dev', 'libfontconfig-dev'],
    'pangoxft': ['libpango1.0-dev', 'libxft-dev', 'libfontconfig-dev'],
    'pangocairo': ['libpango1.0-dev', 'libcairo2-dev', 'libfontconfig-dev'],
}
PKGCONFIG = ('libutf8proc', 'libgrapheme', 'harfbuzz', 'pangoxft',
             'pangocairo', 'xft', 'fribidi', 'fontconfig', 'freetype2')
MAX_DATABASE = 2 * 1024 * 1024
MAX_LICENSES = 4 * 1024 * 1024
MAX_TOTAL = 5 * 1024 * 1024
MAX_COPYRIGHT = 256 * 1024


def command(argv):
    result = subprocess.run(argv, capture_output=True, text=True, timeout=30)
    if len(result.stdout) + len(result.stderr) > MAX_DATABASE:
        raise RuntimeError('tool output exceeds 2 MiB: ' + argv[0])
    return {'argv': argv, 'returncode': result.returncode,
            'stdout': result.stdout, 'stderr': result.stderr}


def sha(path):
    digest = hashlib.sha256()
    with path.open('rb') as stream:
        while block := stream.read(65536):
            digest.update(block)
    return digest.hexdigest()


class Debian:
    def __init__(self, out):
        fields = ('binary:Package', 'Package', 'Architecture', 'Version',
                  'Installed-Size', 'Depends', 'Pre-Depends', 'Provides',
                  'db:Status-Status')
        run = command(['dpkg-query', '-W', '-f=' + '\t'.join(
            '${' + name + '}' for name in fields) + '\n'])
        if run['returncode'] != 0:
            raise RuntimeError('installed Debian database unavailable')
        (out / 'installed-packages.tsv').write_text(run['stdout'])
        self.packages, self.names, self.provides = {}, {}, {}
        self.owners, self.versions = {}, {}
        for line in run['stdout'].splitlines():
            row = line.split('\t')
            if len(row) != len(fields):
                raise RuntimeError('unexpected package database framing')
            if row[8] != 'installed':
                continue
            name, base, arch, version, size, deps, predeps, provides, _ = row
            item = dict(name=name, package=base, architecture=arch,
                version=version, installed_size_kib=int(size) if size else None,
                depends=deps, pre_depends=predeps, provides=provides)
            self.packages[name] = item
            self.names.setdefault(base, []).append(name)
            for provision in provides.split(','):
                match = re.match(r'\s*([a-z0-9][a-z0-9+.-]*)', provision)
                if match:
                    self.provides.setdefault(match[1], []).append(name)

    def candidates(self, token):
        if ':' in token:
            base, qualifier = token.rsplit(':', 1)
            if qualifier not in ('any', 'native'):
                return [n for n in self.names.get(base, [])
                    if self.packages[n]['architecture'] == qualifier]
            token = base
        return self.names.get(token, [])

    def satisfies(self, package, relation, version):
        if not relation:
            return True
        key = (package, relation, version)
        if key not in self.versions:
            run = command(['dpkg', '--compare-versions',
                self.packages[package]['version'], relation, version])
            self.versions[key] = run['returncode'] == 0
        return self.versions[key]

    def resolve(self, group):
        choices, reasons = [], []
        for alternative in group.split('|'):
            text = alternative.strip()
            match = re.fullmatch(r'([a-z0-9][a-z0-9+.-]*(?::[a-z0-9-]+)?)'
                r'(?:\s*\((>=|<=|=|<<|>>)\s*([^()\s]+)\))?', text)
            if not match:
                reasons.append({'alternative': text, 'reason': 'syntax'})
                continue
            token, relation, version = match.groups()
            candidates = [p for p in self.candidates(token)
                          if self.satisfies(p, relation, version)]
            if len(candidates) == 1:
                choices.append(candidates[0])
                return {'requested': group, 'chosen': candidates[0],
                    'rule': 'first uniquely matching installed alternative',
                    'earlier_unresolved': reasons}
            reasons.append({'alternative': text,
                'reason': ('ambiguous' if candidates else
                           'not directly installed'),
                'candidates': candidates,
                'virtual_providers': self.provides.get(
                    token.split(':')[0], [])})
        return {'requested': group, 'chosen': None, 'unresolved': reasons}

    def closure(self, roots):
        pending, seen, edges, unresolved = list(roots), set(), [], []
        while pending:
            requested = pending.pop(0)
            resolved = self.resolve(requested)
            chosen = resolved['chosen']
            if chosen is None:
                unresolved.append(resolved)
                continue
            if chosen in seen:
                continue
            seen.add(chosen)
            if len(seen) > 2048:
                raise RuntimeError('package closure exceeds 2048 records')
            item = self.packages[chosen]
            for field in ('depends', 'pre_depends'):
                for group in item[field].split(','):
                    if not group.strip():
                        continue
                    edge = self.resolve(group.strip())
                    edge.update(parent=chosen, field=field)
                    if len(edges) >= 16384:
                        raise RuntimeError('dependency edges exceed bound')
                    edges.append(edge)
                    if edge['chosen'] is None:
                        unresolved.append(edge)
                    else:
                        pending.append(edge['chosen'])
        sizes = [self.packages[p]['installed_size_kib'] for p in seen]
        return {'status': 'partial' if unresolved or None in sizes else
                'complete for specified installed package roots',
            'roots': roots, 'packages': sorted(seen), 'edges': edges,
            'unresolved': unresolved,
            'installed_size_kib': None if None in sizes else sum(sizes),
            'size_scope': 'whole distribution packages, not RSS or ELF bytes'}

    def owner(self, path):
        canonical = path.resolve()
        if str(canonical) in self.owners:
            return self.owners[str(canonical)]
        paths = {str(path), str(canonical)}
        for value in list(paths):
            if value.startswith('/usr/lib/'):
                paths.add(value[4:])
            elif value.startswith('/lib/'):
                paths.add('/usr' + value)
        found, raw = set(), []
        for value in sorted(paths):
            run = command(['dpkg-query', '-S', value])
            raw.append(run)
            for line in run['stdout'].splitlines():
                if ': ' not in line or line.startswith('diversion '):
                    continue
                for name in line.split(': ', 1)[0].split(', '):
                    if name in self.packages:
                        found.add(name)
                    elif len(self.names.get(name, [])) == 1:
                        found.update(self.names[name])
        result = {'packages': sorted(found), 'queries': raw,
            'status': 'owned' if found else 'package ownership unresolved'}
        self.owners[str(canonical)] = result
        return result


def inventory(path, db):
    if not path.is_file() or path.stat().st_size > 512 * 1024 * 1024:
        raise RuntimeError('missing/oversized binary: ' + str(path))
    elf = command(['readelf', '-d', str(path)])
    loader = command(['ldd', str(path)])
    needed = re.findall(r'\(NEEDED\).*\[(.*?)\]', elf['stdout'])
    paths = sorted(set(re.findall(r'(?:=>\s+)?(/[^\s()]+)', loader['stdout'])))
    if len(paths) > 1024:
        raise RuntimeError('runtime file count exceeds bound')
    files, unique, unresolved = [], set(), []
    for text in paths:
        candidate = Path(text)
        resolved = candidate.resolve()
        if not resolved.is_file():
            unresolved.append(text)
            continue
        identity = (resolved.stat().st_dev, resolved.stat().st_ino)
        if identity in unique:
            continue
        unique.add(identity)
        item = {'loader_path': text, 'path': str(resolved),
            'bytes': resolved.stat().st_size, 'sha256': sha(resolved),
            'host_file_identity': list(identity),
            'owner': db.owner(candidate)}
        files.append(item)
    missing = 'not found' in loader['stdout']
    static = 'statically linked' in loader['stdout'] or \
        'not a dynamic executable' in loader['stdout'] + loader['stderr']
    roots = sorted({p for f in files for p in f['owner']['packages']})
    unowned = [f['path'] for f in files if not f['owner']['packages']]
    closure = db.closure(roots)
    return {'binary': str(path), 'binary_bytes': path.stat().st_size,
        'binary_sha256': sha(path), 'needed': needed, 'readelf': elf,
        'loader': loader, 'static_loader_observation': static,
        'runtime_files': files,
        'runtime_file_bytes': sum(f['bytes'] for f in files),
        'runtime_package_closure': closure, 'unowned_runtime_files': unowned,
        'unresolved_runtime_paths': unresolved,
        'runtime_status': 'partial' if elf['returncode'] != 0 or missing or
            unresolved or unowned or
            (loader['returncode'] != 0 and not static) else
            'resolved ELF file closure observed; package status separate'}


def private_grapheme():
    patterns = ('include/grapheme.h', 'lib/libgrapheme*',
                'lib/pkgconfig/libgrapheme.pc', 'share/man/man3/grapheme*')
    files = {}
    for pattern in patterns:
        for path in Path('/usr/local').glob(pattern):
            if path.is_file():
                real = path.resolve()
                files[str(real)] = {'path': str(real),
                    'bytes': real.stat().st_size,
                    'sha256': sha(real)}
    return {'status': 'explicit prefix subset; not complete private install',
        'patterns': list(patterns), 'files': list(files.values()),
        'bytes': sum(f['bytes'] for f in files.values()),
        'package_owner': None, 'license_source': 'not inferred from filenames'}


def copy_licenses(out, db, packages, budget):
    result, used = {}, 0
    for name in sorted(packages):
        item = db.packages[name]
        base = item['package']
        path = Path('/usr/share/doc') / base / 'copyright'
        if not path.is_file():
            result[name] = {'status': 'distribution copyright unavailable'}
            continue
        size = path.stat().st_size
        if size > MAX_COPYRIGHT or used + size > budget:
            result[name] = {'status': 'copy budget exceeded',
                            'source_bytes': size}
            continue
        target = out / 'licenses' / (name.replace(':', '_') + '.copyright')
        target.parent.mkdir(exist_ok=True)
        target.write_bytes(path.read_bytes())
        used += size
        result[name] = {'status': 'copied distribution copyright verbatim',
            'source': str(path), 'file': str(target.relative_to(out)),
            'bytes': size, 'sha256': sha(target)}
    return result


def sample_fonts(directory, db):
    if directory is None:
        return {'status': 'not collected; no samples selected', 'files': []}
    paths = []
    for path in directory.rglob('*'):
        if path.is_file() and path.suffix in ('.json', '.jsonl'):
            paths.append(path)
            if len(paths) > 128:
                raise RuntimeError('sample file count exceeds 128')
    paths.sort()
    names, samples, problems = set(), [], []
    total = 0

    def walk(value):
        if isinstance(value, dict):
            fonts = value.get('font_files')
            if isinstance(fonts, str):
                for name in fonts.split(';'):
                    if name.startswith('/'):
                        names.add(name)
                    elif name:
                        problems.append(
                            'non-path or truncated font list: ' + name)
            for child in value.values():
                walk(child)
        elif isinstance(value, list):
            for child in value:
                walk(child)

    for path in paths:
        size = path.stat().st_size
        total += size
        if size > MAX_DATABASE or total > 8 * 1024 * 1024:
            raise RuntimeError('sample bytes exceed bound')
        try:
            text = path.read_text()
            records = ([json.loads(line) for line in text.splitlines() if line]
                       if path.suffix == '.jsonl' else [json.loads(text)])
            for record in records:
                walk(record)
        except (ValueError, UnicodeError, RecursionError) as error:
            problems.append(str(path) + ': ' + str(error))
        samples.append({'path': str(path), 'bytes': size, 'sha256': sha(path)})
    if len(names) > 256:
        raise RuntimeError('font file count exceeds 256')
    files = []
    for name in sorted(names):
        path = Path(name)
        if not path.is_file():
            problems.append('font sample path unavailable: ' + name)
            continue
        files.append({'path': str(path.resolve()), 'bytes': path.stat().st_size,
            'sha256': sha(path), 'owner': db.owner(path)})
    roots = sorted({p for f in files for p in f['owner']['packages']})
    return {'status': 'partial' if problems else 'observed sample font subset',
        'samples': samples, 'files': files, 'problems': problems,
        'package_closure': db.closure(roots),
        'limits': 'semicolon font lists are the retained prototype format; '
            'not all fonts, all fallback, or a production install closure'}


def run(args):
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    if any(out.iterdir()):
        raise RuntimeError('use a new empty cost output directory')
    result = {'status': 'partial', 'platform': platform.uname()._asdict(),
        'collector_sha256': sha(Path(__file__)), 'backends': {},
        'limits': ['Linux/Debian collector only; other targets not run',
            'Installed-Size is KiB for whole packages; not RSS or shared RAM',
            'build closure covers named roots only; Meson/Python/Go SDK '
            'and complete build/install/toolchain costs remain unmeasured',
            'no adoption or universal package/backport/security assessment'],
        'font_samples_argument': str(args.samples) if args.samples else None}
    try:
        if platform.system() != 'Linux':
            raise RuntimeError('unsupported collector platform; target '
                'availability not assessed')
        db = Debian(out)
        result['tools'] = {n: command([n, '--version']) for n in
            ('readelf', 'ldd', 'dpkg-query', 'pkg-config', 'gcc')}
        targets = {n: args.binaries / n for n in BACKENDS}
        targets['Form'] = args.form
        if args.flocale:
            targets['flocale'] = args.flocale
        for name, path in targets.items():
            result['backends'][name] = inventory(path.resolve(), db)
            (out / 'costs.json').write_text(json.dumps(result, indent=2) + '\n')
        baseline = set(result['backends']['scalar'][
            'runtime_package_closure']['packages'])
        baseline_files = {tuple(f['host_file_identity']) for f in
            result['backends']['scalar']['runtime_files']}
        all_packages = set()
        for name, item in result['backends'].items():
            packages = set(item['runtime_package_closure']['packages'])
            additional = packages - baseline
            item['runtime_increment_vs_scalar'] = {
                'packages': sorted(additional),
                'installed_size_kib': None if any(
                    db.packages[p]['installed_size_kib'] is None
                    for p in additional) else sum(
                    db.packages[p]['installed_size_kib'] for p in additional),
                'limits': 'observed closure only; see unresolved items'}
            added_files = [f for f in item['runtime_files'] if
                tuple(f['host_file_identity']) not in baseline_files]
            item['runtime_file_increment_vs_scalar'] = {
                'files': [f['path'] for f in added_files],
                'bytes': sum(f['bytes'] for f in added_files)}
            roots = ['gcc', 'pkgconf'] + DEVEL.get(name, [])
            item['build_package_closure'] = db.closure(roots)
            item['build_status'] = 'partial complete-toolchain accounting'
            if name in ('Form', 'flocale'):
                item['build_status'] += '; project devel roots not enumerated'
            all_packages.update(packages)
            all_packages.update(item['build_package_closure']['packages'])
        build_base = set(result['backends']['scalar'][
            'build_package_closure']['packages'])
        for item in result['backends'].values():
            added = set(item['build_package_closure']['packages']) - build_base
            sizes = [db.packages[p]['installed_size_kib'] for p in added]
            item['specified_build_increment_vs_scalar'] = {
                'packages': sorted(added), 'installed_size_kib':
                    None if None in sizes else sum(sizes),
                'limits': 'named package roots only, not complete toolchain'}
        result['sample_fonts'] = sample_fonts(args.samples, db)
        all_packages.update(result['sample_fonts'].get(
            'package_closure', {}).get('packages', []))
        result['package_records'] = {p: db.packages[p] for p in
                                     sorted(all_packages)}
        # Reserve JSON/metadata space before copying distribution documents.
        license_budget = max(0, min(MAX_LICENSES, MAX_TOTAL -
            (out / 'installed-packages.tsv').stat().st_size -
            len(json.dumps(result, indent=2).encode()) - 512 * 1024))
        result['license_copy_budget_bytes'] = license_budget
        result['licenses'] = copy_licenses(
            out, db, all_packages, license_budget)
        result['pkg_config'] = {p: {'version': command(
            ['pkg-config', '--modversion', p]), 'static_flags': command(
            ['pkg-config', '--libs', '--static', p])} for p in PKGCONFIG}
        result['private_libgrapheme'] = private_grapheme()
        try:
            library = ctypes.CDLL(ctypes.util.find_library('utf8proc'))
            library.utf8proc_version.restype = ctypes.c_char_p
            library.utf8proc_unicode_version.restype = ctypes.c_char_p
            result['utf8proc_runtime'] = {
                'version': library.utf8proc_version().decode(),
                'unicode_version': library.utf8proc_unicode_version().decode()}
        except (OSError, AttributeError, TypeError) as error:
            result['utf8proc_runtime'] = {
                'status': 'unavailable', 'error': str(error)}
        result['status'] = 'collected with explicit closure/measurement limits'
    except BaseException as error:
        result.update(status='failed; partial evidence retained',
                      error=repr(error))
        raise
    finally:
        existing = sum(p.stat().st_size for p in out.rglob('*')
            if p.is_file() and p.name != 'costs.json')
        result['output_budget'] = {'goal_bytes': MAX_TOTAL,
            'retention': 'unique evidence retained even if goal exceeded'}
        estimate = existing + len(json.dumps(result, indent=2).encode()) + 128
        result['output_budget']['estimated_total_bytes'] = estimate
        result['output_budget']['goal_exceeded'] = estimate > MAX_TOTAL
        (out / 'costs.json').write_text(json.dumps(result, indent=2) + '\n')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    parser.add_argument('--binaries', type=Path, required=True)
    parser.add_argument('--form', type=Path, required=True)
    parser.add_argument('--flocale', type=Path)
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--samples', type=Path)
    run(parser.parse_args())
