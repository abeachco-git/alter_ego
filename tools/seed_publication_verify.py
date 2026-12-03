#!/usr/bin/env python3
"""Verify an exact paired seed generation and the actual downloaded release payloads."""
import argparse
import json
from pathlib import Path
import shutil
import sqlite3
import subprocess
import tempfile
import zipfile

from seed_archive import verify, DATABASE

PROFILES = ('full', 'standard')


def require(condition, message):
    if not condition:
        raise ValueError(message)


def run_json(args):
    return json.loads(subprocess.check_output([str(a) for a in args], text=True))


def read_manifest(path):
    return json.loads(Path(path).read_text())


def pair_contract(tool, root):
    full, standard = (read_manifest(root / p / 'manifest.json') for p in PROFILES)
    require(full['scope'] == 'public-reference-catalogs', 'Wrong Full profile')
    require(standard['scope'] == 'public-reference-catalogs-standard', 'Wrong Standard profile')
    require(full['observations_sha256'] == standard['observations_sha256'], 'Different acquisitions')
    excluded = {d['kind'] for d in run_json([tool, '--acquisition-plan'])['additional']}
    require(bool(excluded), 'Missing generator profile contract')
    require(full['coverage'].keys() == standard['coverage'].keys(), 'Coverage key drift')
    require(all(standard['coverage'][key] == ({'excluded': True} if key in excluded else value)
                for key, value in full['coverage'].items()), 'Unexpected Standard coverage difference')
    print('Standard excluded catalog groups:', ', '.join(sorted(excluded)), flush=True)
    full_uri = (root / 'full' / DATABASE).resolve().as_uri() + '?mode=ro'
    standard_uri = (root / 'standard' / DATABASE).resolve().as_uri() + '?mode=ro'
    # Compare entire base tables, not merely row counts. The verified generator
    # derives Standard from Full by deleting additional snapshots and cascading
    # children, then VACUUM. Other data and timestamps must remain identical.
    with sqlite3.connect(full_uri, uri=True) as db:
        db.execute('ATTACH DATABASE ? AS standard', (standard_uri,))
        db.execute('PRAGMA query_only=ON')
        for (table,) in db.execute("SELECT name FROM main.sqlite_schema WHERE type='table' ORDER BY name"):
            if table.startswith('public_additional_'):
                continue
            quoted = '"' + table.replace('"', '""') + '"'
            for a, b in (('main', 'standard'), ('standard', 'main')):
                difference = db.execute(
                    f'SELECT EXISTS(SELECT * FROM {a}.{quoted} EXCEPT SELECT * FROM {b}.{quoted})'
                ).fetchone()[0]
                require(not difference, f'Base data changed in {table}')
            count = db.execute(f'SELECT count(*) FROM main.{quoted}').fetchone()[0]
            print(f'Profile parity {table}: {count} rows', flush=True)
        for table in ('public_additional_snapshots', 'public_additional_definitions', 'public_additional_values'):
            require(db.execute(f'SELECT count(*) FROM standard.{table}').fetchone()[0] == 0,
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
    digest, size = verify(archive)
    meta = read_manifest(manifest)
    expected_scope = 'public-reference-catalogs' + ('-standard' if profile == 'standard' else '')
    require(meta['scope'] == expected_scope, 'Published profile mismatch')
    require(meta['sha256'] == digest and meta['bytes'] == size, 'Published database differs from candidate manifest')
    print(f'VERIFIED {profile}: database_sha256={digest} database_bytes={size} '
          f'archive_bytes={Path(archive).stat().st_size}', flush=True)
    with tempfile.TemporaryDirectory(prefix='ae-seed-release-') as directory:
        root = Path(directory)
        source = root / DATABASE
        with zipfile.ZipFile(archive) as z, z.open(DATABASE) as inp, source.open('xb') as out:
            shutil.copyfileobj(inp, out)
        subprocess.run([str(tool), '--verify', str(source), str(manifest)], check=True)
        home = root / 'clean'
        first = measured_import(tool, source, home, f'{profile}-first', report_dir)
        require(any(row['inserted'] for row in first['datasets'].values()), 'Empty first-install result')
        if benchmark:
            repeat = measured_import(tool, source, home, f'{profile}-repeat', report_dir)
            require(not repeat['datasets']['item_details']['inserted'] and not repeat['datasets']['item_details']['updated'],
                    'Repeated import changed qualified item observations')
            installed = home / 'cache' / DATABASE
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
                with sqlite3.connect(mixed / 'cache' / DATABASE) as dest:
                    require(dest.execute("SELECT count(*) FROM reference_items WHERE name='Mixed fixture newer local'").fetchone()[0] == 1000,
                            'Newer local items overwritten')
                    require(dest.execute("SELECT count(*) FROM reference_items WHERE name='Mixed fixture local-only'").fetchone()[0] == 1,
                            'Local-only item lost')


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
    check.add_argument('profile', choices=PROFILES)
    check.add_argument('report_dir', type=Path)
    check.add_argument('--benchmark', action='store_true')
    args = parser.parse_args()
    if args.command == 'pair':
        pair_contract(args.tool, args.root)
    else:
        verify_download(args.tool, args.archive, args.manifest, args.profile, args.report_dir, args.benchmark)


if __name__ == '__main__':
    main()
