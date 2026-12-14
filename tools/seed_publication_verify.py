#!/usr/bin/env python3
"""Verify an exact paired seed generation and the actual downloaded release payloads."""
import argparse
import json
from pathlib import Path
import re
import shutil
import sqlite3
import subprocess
import tempfile
import zipfile

from seed_archive import verify, DATABASE, MAX_DATABASE, hash_stream

PROFILES = ('full', 'standard')


def baseline_assets(release, *, prefix='public-seed', profiles=PROFILES, primary='full'):
    """Resolve the last committed baseline, including an interrupted swap."""
    generations = re.findall(r'Seed generation: ([0-9]+-[0-9]+)\.', release['body'])
    require(len(generations) == 1, 'No unique committed seed generation; explicit initial generation required')
    generation, = generations
    names = [asset['name'] for asset in release['assets']]
    require(len(names) == len(set(names)), 'Ambiguous seed assets')
    archives = {profile: f'{prefix}-{profile}.zip' for profile in profiles}
    archive_pattern = '|'.join(map(re.escape, archives.values()))
    backups = {match[1] for name in names
               if (match := re.fullmatch(rf'(?:{archive_pattern})\.previous-([0-9]+-[0-9]+)', name))}
    require(len(backups) <= 1, 'Ambiguous interrupted seed publication')
    interrupted = next(iter(backups), None)
    committed = {}
    for profile, current in archives.items():
        backup = f'{current}.previous-{interrupted}'
        pending = f'{current}.staged-{interrupted}'
        restore = interrupted is not None and interrupted != generation and backup in names
        require(not restore or current not in names or pending not in names, 'Conflicting seed publication assets')
        committed[profile] = backup if restore else current
        require(committed[profile] in names, f'Missing committed {profile} seed')
    manifest = f'{prefix}-{primary}.manifest-{generation}.json'
    require(manifest in names, 'No durable baseline manifest; explicit initial generation required')
    return generation, committed[primary], manifest


def require(condition, message):
    if not condition:
        raise ValueError(message)


def run_json(args):
    return json.loads(subprocess.check_output([str(a) for a in args], text=True))


def read_manifest(path):
    path = Path(path)
    require(0 < path.stat().st_size <= 32 * 1024 * 1024, 'Invalid verification manifest size')
    return json.loads(path.read_text())


def verified_payload(tool, archive, manifest, output, expected_scope, database=DATABASE):
    """Qualify an acquired immutable ZIP and its distribution manifest together."""
    digest, size = verify(archive, database)
    meta = read_manifest(manifest)
    require(meta['scope'] == expected_scope, 'Published profile mismatch')
    require(meta['sha256'] == digest and meta['bytes'] == size, 'Published database differs from candidate manifest')
    source = output / database
    with zipfile.ZipFile(archive) as z, z.open(database) as inp, source.open('xb') as out:
        require(z.getinfo(database).file_size == size, 'Archive changed during extraction')
        shutil.copyfileobj(inp, out)
    with source.open('rb') as payload:
        require(hash_stream(payload, MAX_DATABASE) == (digest, size), 'Archive changed during extraction')
    subprocess.run([str(tool), '--verify', str(source), str(manifest)], check=True)
    return digest, size


def prepare_baseline(tool, archive, manifest, output):
    """Leave a complete verified baseline directory or no installation."""
    output = output.absolute()
    require(not output.exists() and not output.is_symlink(), 'Baseline output already exists')
    with tempfile.TemporaryDirectory(prefix='.ae-seed-baseline-', dir=output.parent) as scratch:
        stage = Path(scratch) / 'verified'
        stage.mkdir()
        require(0 < manifest.stat().st_size <= 32 * 1024 * 1024, 'Invalid baseline manifest size')
        staged_manifest = stage / 'manifest.json'
        shutil.copyfile(manifest, staged_manifest)
        contract = run_json([tool, '--seed-contract'])
        verified_payload(tool, archive, staged_manifest, stage, contract['profiles']['full'], contract['database'])
        stage.rename(output)


def pair_contract(tool, root):
    contract = run_json([tool, '--seed-contract'])
    database = contract['database']
    full, standard = (read_manifest(root / p / 'manifest.json') for p in PROFILES)
    require(full['scope'] == contract['profiles']['full'], 'Wrong Full profile')
    require(standard['scope'] == contract['profiles']['standard'], 'Wrong Standard profile')
    require(full['observations_sha256'] == standard['observations_sha256'], 'Different acquisitions')
    for evidence in ('format', 'baseline_sha256', 'observation_database_sha256'):
        require(full.get(evidence) == standard.get(evidence), f'Profile provenance differs: {evidence}')
    excluded = {d['kind'] for d in run_json([tool, '--acquisition-plan'])['additional'] if not d['standard']}
    require(bool(excluded), 'Missing generator profile contract')
    require(full['coverage'].keys() == standard['coverage'].keys(), 'Coverage key drift')
    require(all(standard['coverage'][key] == ({'excluded': True} if key in excluded else value)
                for key, value in full['coverage'].items()), 'Unexpected Standard coverage difference')
    print('Standard excluded catalog groups:', ', '.join(sorted(excluded)), flush=True)
    full_uri = (root / 'full' / database).resolve().as_uri() + '?mode=ro'
    standard_uri = (root / 'standard' / database).resolve().as_uri() + '?mode=ro'
    # Compare entire base tables, not merely row counts. The verified generator
    # derives Standard from Full by deleting inactive additional snapshots and
    # cascading children, then VACUUM. Materials and base data must remain identical.
    with sqlite3.connect(full_uri, uri=True) as db:
        db.execute('ATTACH DATABASE ? AS standard', (standard_uri,))
        db.execute('PRAGMA query_only=ON')
        for (table,) in db.execute("SELECT name FROM main.sqlite_schema WHERE type='table' ORDER BY name"):
            quoted = '"' + table.replace('"', '""') + '"'
            if table.startswith('public_additional_'):
                where = " WHERE dataset='materials'"
            elif table == 'reference_metadata_snapshots':
                where = " WHERE dataset NOT GLOB 'seed_additional_coverage:*' OR dataset='seed_additional_coverage:materials'"
            else:
                where = ''
            for a, b in (('main', 'standard'), ('standard', 'main')):
                difference = db.execute(
                    f'SELECT EXISTS(SELECT * FROM {a}.{quoted}{where} EXCEPT SELECT * FROM {b}.{quoted}{where})'
                ).fetchone()[0]
                require(not difference, f'Base data changed in {table}')
            count = db.execute(f'SELECT count(*) FROM main.{quoted}').fetchone()[0]
            print(f'Profile parity {table}: {count} rows', flush=True)
        for table in ('public_additional_snapshots', 'public_additional_definitions', 'public_additional_values'):
            require(db.execute(f"SELECT count(*) FROM standard.{table} WHERE dataset<>'materials'").fetchone()[0] == 0,
                    f'Standard unexpectedly retains {table}')
    return excluded


def measured_import(tool, source, home, label, report_dir):
    report_dir.mkdir(parents=True, exist_ok=True)
    result_file = report_dir / f'{label}.json'
    metrics = report_dir / f'{label}.time'
    with result_file.open('w') as stream:
        subprocess.run(['/usr/bin/time', '-v', '-o', str(metrics), str(tool),
                        '--import-db', str(source), str(home)], stdout=stream, check=True)
    data = read_manifest(result_file)
    rss = next(line.rsplit(':', 1)[-1].strip() for line in metrics.read_text().splitlines()
               if 'Maximum resident set size' in line)
    print(f'IMPORT {label}: {data["seconds"]:.3f}s peak_RSS_KiB={rss} '
          f'final_DB_bytes={data["database_bytes"]}', flush=True)
    print(json.dumps(data, sort_keys=True), flush=True)
    return data


def verify_download(tool, archive, manifest, profile, report_dir, benchmark):
    contract = run_json([tool, '--seed-contract'])
    database = contract['database']
    expected_scope = contract['profiles'][profile]
    with tempfile.TemporaryDirectory(prefix='ae-seed-release-') as directory:
        root = Path(directory)
        digest, size = verified_payload(tool, archive, manifest, root, expected_scope, database)
        print(f'VERIFIED {profile}: database_sha256={digest} database_bytes={size} '
              f'archive_bytes={Path(archive).stat().st_size}', flush=True)
        source = root / database
        home = root / 'clean'
        first = measured_import(tool, source, home, f'{profile}-first', report_dir)
        require(any(row['inserted'] for row in first['datasets'].values()), 'Empty first-install result')
        if benchmark:
            repeat = measured_import(tool, source, home, f'{profile}-repeat', report_dir)
            require(not repeat['datasets']['item_details']['inserted'] and not repeat['datasets']['item_details']['updated'],
                    'Repeated import changed qualified item observations')
            installed = home / 'cache' / database
            with sqlite3.connect(source) as src, sqlite3.connect(installed) as dest:
                require(src.execute('SELECT id,verified_at FROM reference_items ORDER BY id').fetchall() ==
                        dest.execute('SELECT id,verified_at FROM reference_items ORDER BY id').fetchall(),
                        'Item identity or source timestamp changed')
                require(src.execute('SELECT dataset,id,request_at FROM reference_record_watermarks ORDER BY dataset,id').fetchall() ==
                        dest.execute('SELECT dataset,id,request_at FROM reference_record_watermarks ORDER BY dataset,id').fetchall(),
                        'Record timestamps changed')
                count = src.execute('SELECT count(*) FROM reference_items').fetchone()[0]
            require(count > 1100, 'Insufficient item observations for mixed-cache qualification')
            if count >= 1100:
                mixed = root / 'mixed'
                subprocess.run([str(tool), '--prepare-mixed-import', str(installed), str(mixed)], check=True)
                result = measured_import(tool, source, mixed, f'{profile}-mixed', report_dir)['datasets']['item_details']
                require(result['inserted'] == count - 1100 and result['updated'] == 100 and result['retained'] == 1000,
                        'Mixed freshness import lost newer or older evidence')
                with sqlite3.connect(mixed / 'cache' / database) as dest:
                    require(dest.execute("SELECT count(*) FROM reference_items WHERE name='Mixed fixture newer local'").fetchone()[0] == 1000,
                            'Newer local items overwritten')
                    require(dest.execute("SELECT count(*) FROM reference_items WHERE name='Mixed fixture local-only'").fetchone()[0] == 1,
                            'Local-only item lost')


def verify_wiki_download(tool, archive, manifest, report_dir, benchmark):
    """Use the native typed Wiki verifier/importer on the served ZIP bytes."""
    report_dir.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='ae-wiki-release-') as directory:
        root = Path(directory)
        digest, size = verified_payload(tool, archive, manifest, root, 'wiki-reference', 'public_wiki.db')
        print(f'VERIFIED reference: database_sha256={digest} database_bytes={size} '
              f'archive_bytes={archive.stat().st_size}', flush=True)
        target = root / 'installed.db'
        first = None
        for trial in ('first', 'repeat') if benchmark else ('first',):
            log = report_dir / f'reference-{trial}.log'
            metrics = report_dir / f'reference-{trial}.time'
            with log.open('w') as stream:
                subprocess.run(['/usr/bin/time', '-v', '-o', str(metrics), str(tool),
                                '--measure-import', str(root / 'public_wiki.db'), str(target)],
                               stdout=stream, check=True)
            data = json.loads(log.read_text().splitlines()[0])
            require(data['relationships'] > 0, 'Empty Wiki reference import')
            if first is None:
                first = data
            else:
                require(data == first, 'Repeat Wiki import changed coverage')
            print(log.read_text(), end='', flush=True)
        with sqlite3.connect(target) as installed:
            require(installed.execute('PRAGMA application_id').fetchone()[0] == 0x4145314B
                    and installed.execute('PRAGMA user_version').fetchone()[0] == 1,
                    'Wrong installed Wiki owner')
            require(installed.execute('PRAGMA integrity_check').fetchall() == [('ok',)],
                    'Installed Wiki integrity failure')
            require(not installed.execute('PRAGMA foreign_key_check').fetchall(),
                    'Installed Wiki foreign-key failure')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest='command', required=True)
    pair = sub.add_parser('pair')
    pair.add_argument('tool', type=Path)
    pair.add_argument('root', type=Path)
    check = sub.add_parser('download')
    check.add_argument('tool', type=Path)
    check.add_argument('archive', type=Path)
    check.add_argument('manifest', type=Path)
    check.add_argument('profile', choices=(*PROFILES, 'reference'))
    check.add_argument('report_dir', type=Path)
    check.add_argument('--benchmark', action='store_true')
    baseline = sub.add_parser('baseline')
    baseline.add_argument('tool', type=Path)
    baseline.add_argument('archive', type=Path)
    baseline.add_argument('manifest', type=Path)
    baseline.add_argument('output', type=Path)
    assets = sub.add_parser('baseline-assets')
    assets.add_argument('release', type=Path)
    args = parser.parse_args()
    if args.command == 'pair':
        pair_contract(args.tool, args.root)
    elif args.command == 'baseline':
        prepare_baseline(args.tool, args.archive, args.manifest, args.output)
    elif args.command == 'baseline-assets':
        print(*baseline_assets(read_manifest(args.release)), sep='\n')
    elif args.profile == 'reference':
        verify_wiki_download(args.tool, args.archive, args.manifest, args.report_dir, args.benchmark)
    else:
        verify_download(args.tool, args.archive, args.manifest, args.profile, args.report_dir, args.benchmark)


if __name__ == '__main__':
    main()
