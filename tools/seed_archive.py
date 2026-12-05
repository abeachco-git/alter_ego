#!/usr/bin/env python3
"""Package and verify the production public seed transport (not SQLite admission)."""
import argparse
import hashlib
import os
from pathlib import Path
import stat
import tempfile
import zipfile

MAX_ARCHIVE = 64 * 1024 * 1024
MAX_DATABASE = 256 * 1024 * 1024
DATABASE = 'public_anet.db'
CHECKSUM = DATABASE + '.sha256'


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


def verify(archive, database=DATABASE):
    """Require the exact two-file distribution layout and matching database bytes."""
    archive = Path(archive)
    if not 0 < archive.stat().st_size <= MAX_ARCHIVE:
        raise ValueError('Invalid compressed archive size')
    checksum_name = database + '.sha256'
    with zipfile.ZipFile(archive) as z:
        entries = z.infolist()
        if len(entries) != 2 or {e.filename for e in entries} != {database, checksum_name}:
            raise ValueError('Unexpected, missing or duplicate archive entries')
        for entry in entries:
            mode = entry.external_attr >> 16
            if (entry.orig_filename != entry.filename or entry.is_dir()
                    or stat.S_IFMT(mode) not in (0, stat.S_IFREG)
                    or entry.flag_bits & 1
                    or entry.compress_type not in (zipfile.ZIP_STORED, zipfile.ZIP_DEFLATED)):
                raise ValueError('Unsupported archive entry')
        db = z.getinfo(database)
        check = z.getinfo(checksum_name)
        checksum_size = 64 + len(database.encode('ascii')) + 2
        if not 0 < db.file_size <= MAX_DATABASE or check.file_size != checksum_size:
            raise ValueError('Invalid payload size')
        with z.open(check) as source:
            checksum = source.read(checksum_size + 1)
        with z.open(db) as source:
            digest, count = hash_stream(source, MAX_DATABASE)
        if count != db.file_size or checksum != f'{digest} {database}\n'.encode('ascii'):
            raise ValueError('Database checksum mismatch')
        return digest, count


def pack(database, archive, filename=DATABASE):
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
            z.write(database, filename)
            z.writestr(filename + '.sha256', f'{digest} {filename}\n')
        if verify(temp, filename) != (digest, count):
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
    p.add_argument('--database-name', default=DATABASE, choices=(DATABASE, 'public_wiki.db'))
    v = sub.add_parser('verify')
    v.add_argument('archive', type=Path)
    v.add_argument('--database-name', default=DATABASE, choices=(DATABASE, 'public_wiki.db'))
    args = parser.parse_args()
    result = (pack(args.database, args.archive, args.database_name) if args.command == 'pack'
              else verify(args.archive, args.database_name))
    print(f'{args.archive}: SHA-256={result[0]} database_bytes={result[1]} archive_bytes={args.archive.stat().st_size}')


if __name__ == '__main__':
    main()
