"""Synthetic flat rewrite vs SQLite index. No live requests; Linux process I/O.
Run: python3 tools/benchmark_artwork_index.py
"""
import os
import sqlite3
import tempfile
import time
from pathlib import Path

N, UPDATES = 10000, 100

def io():
    try:
        return int(dict(line.split(':', 1) for line in Path('/proc/self/io').read_text().splitlines())['write_bytes'])
    except (OSError, KeyError, ValueError):
        return None

def measure(label, fn):
    before = io()
    start = time.perf_counter()
    logical = fn()
    elapsed = time.perf_counter() - start
    after = io()
    print(f'{label}: {elapsed*1000:.2f} ms; logical bytes={logical}; process filesystem write_bytes={None if before is None or after is None else after-before}')

def key(i, digit='a'):
    return f'{i}_{digit*64}'

def main():
    with tempfile.TemporaryDirectory(prefix='ae-artwork-bench-') as tmp:
        root = Path(tmp)
        latest = {i: key(i) for i in range(1, N+1)}
        failures = {key(i, 'b'): 2000000 for i in range(1, N//10+1)}
        flat = root/'artwork_state.txt'
        def rewrite():
            data = ''.join(f'L {k} {i}\n' for i,k in latest.items()) + ''.join(f'F {k} {stamp}\n' for k,stamp in failures.items())
            part = flat.with_suffix('.part')
            with part.open('wb') as out:
                out.write(data.encode());out.flush();os.fsync(out.fileno())
            os.replace(part,flat)
            if os.name == 'posix':
                fd=os.open(root,os.O_RDONLY)
                try: os.fsync(fd)
                finally: os.close(fd)
            return len(data)
        rewrite()
        db=sqlite3.connect(root/'artwork.db')
        assert db.execute('PRAGMA journal_mode=WAL').fetchone()[0]=='wal'
        db.execute('PRAGMA synchronous=NORMAL')
        db.executescript('CREATE TABLE icon_files(key TEXT PRIMARY KEY,owner INTEGER,extension TEXT); CREATE INDEX icon_files_owner ON icon_files(owner); CREATE TABLE icon_latest(owner INTEGER PRIMARY KEY,key TEXT); CREATE TABLE icon_failures(key TEXT PRIMARY KEY,failed_at INTEGER);')
        db.executemany('INSERT INTO icon_files VALUES(?,?,?)',[(k,i,'.png') for i,k in latest.items()]);db.executemany('INSERT INTO icon_latest VALUES(?,?)',latest.items());db.executemany('INSERT INTO icon_failures VALUES(?,?)',failures.items());db.commit();db.execute('PRAGMA wal_checkpoint(TRUNCATE)')
        def flat_updates():
            count=0
            for i in range(1,UPDATES+1):
                latest[i]=key(i,'c');count+=rewrite()
            return count
        def sql_updates():
            count=0
            for i in range(1,UPDATES+1):
                k=key(i,'c')
                with db:
                    db.execute('INSERT INTO icon_files VALUES(?,?,?)',(k,i,'.png'))
                    db.execute('UPDATE icon_latest SET key=? WHERE owner=?',(k,i))
                    db.execute('DELETE FROM icon_failures WHERE key=?',(k,))
                count+=len(k)*2+4+2*8
            db.execute('PRAGMA wal_checkpoint(TRUNCATE)')
            return count
        print(f'{N} latest records, {len(failures)} failures, {UPDATES} updates; logical SQL estimate counts key/owner/extension values, not pages.')
        measure('flat: 100 atomic full rewrites',flat_updates)
        measure('SQLite: 100 transactions + checkpoint',sql_updates)
        db.close()
        start=time.perf_counter();db=sqlite3.connect(root/'artwork.db');rows=dict(db.execute('SELECT owner,key FROM icon_latest'));neg=dict(db.execute('SELECT key,failed_at FROM icon_failures'));print(f'healthy projection: {(time.perf_counter()-start)*1000:.2f} ms; {len(rows)} latest, {len(neg)} failures, zero artwork directory enumerations')
        start=time.perf_counter()
        for _ in range(100):
            for i in range(1,N+1): rows.get(i)
        print(f'1,000,000 in-memory indexed lookups: {(time.perf_counter()-start)*1000:.2f} ms; no filesystem calls in loop')
        db.close()
if __name__=='__main__': main()
