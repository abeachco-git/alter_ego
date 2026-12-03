#!/usr/bin/env python3
"""Package and verify the production public seed transport (not SQLite admission)."""
import argparse
import hashlib
import os
from pathlib import Path
import re
import stat
import tempfile
import zipfile

MAX_ARCHIVE = 64 * 1024 * 1024
MAX_DATABASE = 256 * 1024 * 1024
DATABASE = 'public.db'
CHECKSUM = 'public.db.sha256'


def hash_stream(stream, limit):
    digest = hashlib.sha256()
    count = 0
    while chunk := stream.read(1024 * 1024):
        count += len(chunk)
        if count > limit:
            raise ValueError('Database exceeds size limit')
        digest.update(chunk)
    if not count:
        raise ValueError('Empty database')
    return digest.hexdigest(), count


def verify(archive):
    """Require the exact two-file distribution layout and matching database bytes."""
    archive = Path(archive)
    if not 0 < archive.stat().st_size <= MAX_ARCHIVE:
        raise ValueError('Invalid compressed archive size')
    with zipfile.ZipFile(archive) as z:
        entries = z.infolist()
        if len(entries) != 2 or {e.filename for e in entries} != {DATABASE, CHECKSUM}:
            raise ValueError('Unexpected, missing or duplicate archive entries')
        for entry in entries:
            mode = entry.external_attr >> 16
            if (entry.orig_filename != entry.filename or entry.is_dir()
                    or stat.S_IFMT(mode) not in (0, stat.S_IFREG)
                    or entry.flag_bits & 1
                    or entry.compress_type not in (zipfile.ZIP_STORED, zipfile.ZIP_DEFLATED)):
                raise ValueError('Unsupported archive entry')
        db = z.getinfo(DATABASE)
        check = z.getinfo(CHECKSUM)
        if not 0 < db.file_size <= MAX_DATABASE or check.file_size != 75:
            raise ValueError('Invalid payload size')
        with z.open(check) as source:
            checksum = source.read(76)
        match = re.fullmatch(rb'([0-9a-f]{64}) public\.db\n', checksum)
        if match is None:
            raise ValueError('Invalid checksum format')
        with z.open(db) as source:
            digest, count = hash_stream(source, MAX_DATABASE)
        if count != db.file_size or digest.encode('ascii') != match[1]:
            raise ValueError('Database checksum mismatch')
        return digest, count


def pack(database, archive):
    """Publish a local archive only after verifying its final payload bytes."""
    database, archive = Path(database), Path(archive)
    if database.resolve() == archive.resolve():
        raise ValueError('Database and archive must be different files')
    if not database.is_file() or not 0 < database.stat().st_size <= MAX_DATABASE:
        raise ValueError('Invalid database size')
    archive.parent.mkdir(parents=True, exist_ok=True)
    fd, temp_name = tempfile.mkstemp(prefix='.seed-', suffix='.zip', dir=archive.parent)
    os.close(fd)
    temp = Path(temp_name)
    try:
        with database.open('rb') as source:
            digest, count = hash_stream(source, MAX_DATABASE)
        with zipfile.ZipFile(temp, 'w', compression=zipfile.ZIP_DEFLATED, compresslevel=9) as z:
            z.write(database, DATABASE)
            z.writestr(CHECKSUM, f'{digest} {DATABASE}\n')
        if verify(temp) != (digest, count):
            raise ValueError('Packaged database changed')
        os.replace(temp, archive)
        return digest, count
    finally:
        temp.unlink(missing_ok=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest='command', required=True)
    p = sub.add_parser('pack')
    p.add_argument('database', type=Path)
    p.add_argument('archive', type=Path)
    v = sub.add_parser('verify')
    v.add_argument('archive', type=Path)
    args = parser.parse_args()
    result = pack(args.database, args.archive) if args.command == 'pack' else verify(args.archive)
    print(f'{args.archive}: SHA-256={result[0]} database_bytes={result[1]} archive_bytes={args.archive.stat().st_size}')


if __name__ == '__main__':
    main()
