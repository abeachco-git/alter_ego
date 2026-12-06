#!/usr/bin/env python3
"""Admit the explicitly selected #433 pair without live ArenaNet acquisition.

This is a one-time pre-release promotion input, not a new generator or a
freshness authority. Native pair and import verification remain mandatory.
"""
import argparse
from datetime import datetime, timezone, timedelta
from pathlib import Path
import shutil
import tempfile
from zipfile import ZipFile

from seed_archive import DATABASE, MAX_DATABASE, hash_stream, verify

RUN_STARTED = datetime.fromisoformat('2026-12-06T16:40:34+00:00')
OUTER = {
    'archives': '042a004bf220731a695a700e0701a46f53886af6a0efa75c1a0f1d338f0cff6f',
    'manifests': 'c83a0eca7ef2c1441c2597c781078543a2d6f210d73ddce97178dde20716f697',
}
PINS = {
    'full': ('ebf0e2c43459bf60910f581464722808577984e4d55107d4c5d84a3db40ad195',
             'b51a0bb5da2205ea845af5ff2d29855e60cce72d743ae08dad15c5d88db4ad86',
             '1c5d876a2de988cfb7ba6fd958ee40cde883139107bb0274cc26e4ca81aee6bf'),
    'standard': ('73ef6a542261bda81ed2830fd7ed582922e82280f13c8395b3f50d21f64f26ad',
                 'a34515d09d47032dfd25873d3ac625e6b9c9cb1d8e28ae2230ae4e2c32727bc2',
                 'de0789eb1a65c414b4fb4a824419bc5e9b22c285c423b907e29abc8f50342bb2'),
}
MAX_OUTER = 64 * 1024 * 1024
MAX_MANIFEST = 32 * 1024 * 1024


def require(condition, message):
    if not condition:
        raise ValueError(message)


def check_age(now):
    # Conservatively measure from the original workflow start, not the
    # download, import or promotion timestamp. The original scan followed it.
    require(timedelta(0) <= now - RUN_STARTED < timedelta(days=7),
            'The approved #433 acquisition is outside the seven-day window')


def checked_digest(path, expected, limit):
    require(path.is_file() and not path.is_symlink(), 'Missing or nonregular input')
    with path.open('rb') as stream:
        digest, _ = hash_stream(stream, limit)
    require(digest == expected, f'Unexpected input digest: {path.name}')


def extract_pair(source, stage, names, pins, limit):
    with ZipFile(source) as archive:
        require(sorted(archive.namelist()) == sorted(names), 'Unexpected artifact members')
        for name, digest in zip(names, pins):
            member = archive.getinfo(name)
            require(0 < member.file_size <= limit, 'Oversized artifact member')
            target = stage / name
            with archive.open(member) as inp, target.open('xb') as out:
                shutil.copyfileobj(inp, out)
            checked_digest(target, digest, limit)


def prepare(archives, manifests, output, *, now=None):
    check_age(now or datetime.now(timezone.utc))
    require(not output.exists() and not output.is_symlink(), 'Candidate already exists')
    checked_digest(archives, OUTER['archives'], MAX_OUTER)
    checked_digest(manifests, OUTER['manifests'], MAX_OUTER)
    with tempfile.TemporaryDirectory(prefix='.ae-approved-pair-', dir=output.parent) as tmp:
        stage = Path(tmp) / 'candidate'
        for profile in PINS:
            (stage / profile).mkdir(parents=True)
        extract_pair(archives, stage, [f'{p}/public-seed-{p}.zip' for p in PINS],
                     [v[0] for v in PINS.values()], MAX_OUTER)
        extract_pair(manifests, stage, [f'{p}/manifest.json' for p in PINS],
                     [v[1] for v in PINS.values()], MAX_MANIFEST)
        for profile, pins in PINS.items():
            root = stage / profile
            archive = root / f'public-seed-{profile}.zip'
            digest, _ = verify(archive, DATABASE)
            require(digest == pins[2], 'Original database digest changed')
            with ZipFile(archive) as zipped, zipped.open(DATABASE) as inp, (root / DATABASE).open('xb') as out:
                shutil.copyfileobj(inp, out)
            checked_digest(root / DATABASE, pins[2], MAX_DATABASE)
        stage.rename(output)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('archives', type=Path, nargs='?')
    parser.add_argument('manifests', type=Path, nargs='?')
    parser.add_argument('output', type=Path, nargs='?')
    parser.add_argument('--check-age', action='store_true')
    args = parser.parse_args()
    if args.check_age:
        check_age(datetime.now(timezone.utc))
    else:
        require(all((args.archives, args.manifests, args.output)), 'Missing approved pair inputs')
        prepare(args.archives, args.manifests, args.output)


if __name__ == '__main__':
    main()
