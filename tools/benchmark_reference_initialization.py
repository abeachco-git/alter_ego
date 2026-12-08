#!/usr/bin/env python3
"""Pinned Rev 1 production seed projection measurements, no live acquisition.
Native Debug test processes on Linux, warm filesystem cache; not DLL/Nexus timing.
"""
import argparse
from contextlib import closing
import hashlib
import json
import pathlib
import shutil
import sqlite3
import statistics
import subprocess
import sys
import tempfile
import time
import zipfile
import urllib.request

BASE = "https://github.com/abeachco-git/alter_ego/releases/download/"
FIXTURES = {
    "standard": ("public-seed-v1/public-seed-standard.zip", 14036519, "73ef6a542261bda81ed2830fd7ed582922e82280f13c8395b3f50d21f64f26ad", "public_anet.db", "de0789eb1a65c414b4fb4a824419bc5e9b22c285c423b907e29abc8f50342bb2", 0x4145314e),
    "full": ("public-seed-v1/public-seed-full.zip", 20388123, "ebf0e2c43459bf60910f581464722808577984e4d55107d4c5d84a3db40ad195", "public_anet.db", "1c5d876a2de988cfb7ba6fd958ee40cde883139107bb0274cc26e4ca81aee6bf", 0x4145314e),
    "wiki": ("wiki-reference-v2/wiki-reference.zip", 25096409, "4e09780ed65624f003bfa7a9dfe2a42cea1edca2e28f05f0d17e8c9d015c5a5d", "public_wiki.db", "74374ac18c83597937ea9239cfc81b44b467564c42ff32c1245d87647dcddabc", 0x4145314b),
}

def digest(path):
    h = hashlib.sha256()
    with path.open("rb") as source:
        for chunk in iter(lambda: source.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()

def fixture(root, profile, local):
    asset, size, sha, name, db_sha, application_id = FIXTURES[profile]
    archive = root / pathlib.Path(asset).name
    if local is not None:
        shutil.copyfile(local / archive.name, archive)
    else:
        req = urllib.request.Request(BASE + asset, headers={"User-Agent": "AlterEgo-offline-benchmark"})
        with urllib.request.urlopen(req, timeout=60) as source, archive.open("xb") as dest:
            total = 0
            while True:
                chunk = source.read(1024 * 1024)
                if not chunk:
                    break
                total += len(chunk)
                if total > size:
                    raise RuntimeError("Published fixture exceeded pinned size")
                dest.write(chunk)
    if archive.stat().st_size != size or digest(archive) != sha:
        raise RuntimeError(f"Published fixture changed: {asset}")
    db = root / f"{profile}.db"
    with zipfile.ZipFile(archive) as z:
        entries = z.infolist()
        if len(entries) != 2 or {e.filename for e in entries} != {name, name + ".sha256"}:
            raise RuntimeError("Unexpected archive structure")
        if not 0 < z.getinfo(name).file_size <= 512 * 1024 * 1024 or z.getinfo(name + ".sha256").file_size > 1024:
            raise RuntimeError("Unexpected member size")
        if z.read(name + ".sha256").decode().split() != [db_sha, name]:
            raise RuntimeError("Database checksum record mismatch")
        with z.open(name) as source, db.open("xb") as dest:
            shutil.copyfileobj(source, dest)
    if digest(db) != db_sha:
        raise RuntimeError("Database digest mismatch")
    with sqlite3.connect(db.as_uri() + "?mode=ro", uri=True) as conn:
        if conn.execute("PRAGMA application_id").fetchone()[0] != application_id or conn.execute("PRAGMA user_version").fetchone()[0] != 1:
            raise RuntimeError("Wrong owner or schema version")
        if conn.execute("PRAGMA quick_check").fetchall() != [("ok",)]:
            raise RuntimeError("SQLite quick check failed")
    return db, {"archive_sha256": sha, "database_sha256": db_sha, "database_bytes": db.stat().st_size}

def measure(exe, mode, db):
    child = subprocess.run([exe, "reference_initialization", mode, str(db)], check=True, capture_output=True, text=True, timeout=180)
    print(child.stdout.strip(), flush=True)
    fields = dict(field.split("=", 1) for field in child.stdout.strip().split()[1:])
    return {k: float(v) if k.endswith("_ms") else int(v) for k, v in fields.items()}

def tree_bytes(path):
    total = 0
    for p in path.rglob("*"):
        try:
            if p.is_file():
                total += p.stat().st_size
        except FileNotFoundError:
            pass
    return total

def measure_install(exe, home, arena, wiki, scenario):
    # Separate process per observation; copy/preparation outside timed scope.
    initial = tree_bytes(home)
    peak = initial
    with tempfile.TemporaryFile(mode="w+t") as out:
        with subprocess.Popen([exe, "reference_initialization", "seed_install",
                               str(home), str(arena), str(wiki), scenario],
                              stdout=out, stderr=subprocess.STDOUT, text=True) as proc:
            deadline = time.monotonic() + 600
            while proc.poll() is None:
                peak = max(peak, tree_bytes(home))
                if time.monotonic() >= deadline:
                    proc.kill()
                    proc.wait()
                    raise RuntimeError("Production seed install benchmark timed out")
                time.sleep(0.05)
            out.seek(0)
            result = out.read()
            if proc.returncode:
                raise RuntimeError(f"Seed install {scenario} failed: {result}")
    print(result.strip(), flush=True)
    line = next(line for line in result.splitlines() if line.startswith("seed_install "))
    fields = dict(field.split("=", 1) for field in line.split()[1:])
    values = {k: float(v) if k.endswith("_ms") else int(v) for k, v in fields.items()}
    values.update(initial_bytes=initial, sampled_peak_bytes=max(peak, tree_bytes(home)),
                  settled_bytes=tree_bytes(home))
    return values

def logical_tables(path):
    # Exact durable contents, independent of SQLite page/WAL allocation.
    # Use declared primary-key order for stable row identity, including NULLs.
    result = {}
    # The native subprocess has checkpointed and closed both owners.
    # A normal read-only WAL open can create -wal/-shm files even for a
    # fully settled database, polluting the independent missing-owner fixture.
    # Require a standalone, exclusively owned benchmark copy first; immutable
    # is for this closed local evidence copy only, never the runtime importer.
    if not path.is_file() or any(pathlib.Path(str(path) + suffix).exists()
                                for suffix in ("-wal", "-shm", "-journal")):
        raise RuntimeError(f"Expected closed, checkpointed benchmark database: {path.name}")
    with closing(sqlite3.connect(path.as_uri() + "?mode=ro&immutable=1", uri=True)) as conn:
        tables = conn.execute("SELECT name FROM sqlite_schema WHERE type='table' AND name NOT LIKE 'sqlite_%' ORDER BY name")
        for (table,) in tables.fetchall():
            ident = '"' + table.replace('"', '""') + '"'
            keys = sorted((row[5], row[1]) for row in conn.execute(f"PRAGMA table_info({ident})") if row[5])
            order = ",".join('"' + key.replace('"', '""') + '"' for _, key in keys) or "rowid"
            h = hashlib.sha256()
            for row in conn.execute(f"SELECT * FROM {ident} ORDER BY {order}"):
                h.update(repr(row).encode("utf-8") + b"\n")
            result[table] = h.hexdigest()
    return result

def seed_install_samples(exe, root, profile, arena_archive, wiki_archive):
    # Repeat samples always start with the same installed canonical bytes.
    # The first clean installation establishes this immutable fixture.
    samples = {name: [] for name in ("both_missing", "repeat", "arena_missing", "wiki_missing", "healthy")}
    baseline = root / f"{profile}-installed"
    baseline.mkdir()
    samples["both_missing"].append(measure_install(exe, baseline, arena_archive, wiki_archive, "both_missing"))
    original = {name: logical_tables(baseline / "cache" / name)
                for name in ("public_anet.db", "public_wiki.db")}
    for round_index in range(2):
        order = ("repeat", "both_missing") if round_index == 0 else ("both_missing", "repeat")
        for scenario in order:
            # Two repeat samples and two clean samples (the first is above).
            if scenario == "both_missing" and round_index == 1:
                continue
            home = root / f"{profile}-{scenario}-{round_index}"
            home.mkdir()
            if scenario == "repeat":
                shutil.copytree(baseline / "cache", home / "cache")
            sample = measure_install(exe, home, arena_archive, wiki_archive, scenario)
            if scenario == "repeat":
                for name, prior in original.items():
                    current = logical_tables(home / "cache" / name)
                    differences = sorted(k for k in prior.keys() | current.keys() if prior.get(k) != current.get(k))
                    sample[name + "_changed_tables"] = differences
                    print(f"repeat evidence {profile} {name}: {differences}", flush=True)
                if any(sample[k] for k in ("arena_rows_changed", "wiki_rows_changed",
                                           "inventory_invalidations", "acquisition_invalidations",
                                           "wiki_invalidations", "public_anet.db_changed_tables",
                                           "public_wiki.db_changed_tables")):
                    raise RuntimeError(f"Production canonical repeat was not a no-op: {sample}")
            samples[scenario].append(sample)
            shutil.rmtree(home)
    for scenario in ("arena_missing", "wiki_missing", "healthy"):
        home = root / f"{profile}-{scenario}"
        shutil.copytree(baseline / "cache", home / "cache")
        if scenario == "arena_missing":
            (home / "cache" / "public_anet.db").unlink()
        if scenario == "wiki_missing":
            (home / "cache" / "public_wiki.db").unlink()
        samples[scenario].append(measure_install(exe, home, arena_archive, wiki_archive, scenario))
        shutil.rmtree(home)
    shutil.rmtree(baseline)
    return {
        "samples": samples,
        "statistics": {
            scenario: {key: {"median": statistics.median(row[key] for row in rows),
                             "min": min(row[key] for row in rows), "max": max(row[key] for row in rows)}
                       for key in rows[0] if key.endswith(("_ms", "_kib", "_bytes"))}
            for scenario, rows in samples.items()
        },
    }

def main(exe, local=None, category_only=False, progressive=False):
    exe = str(pathlib.Path(exe).resolve())
    report = {}
    with tempfile.TemporaryDirectory(prefix="ae-reference-benchmark-") as temp:
        root = pathlib.Path(temp)
        # Wiki is pinned and validated independently; no Wiki projection timing is claimed.
        wiki, report["wiki"] = fixture(root, "wiki", local)
        for profile in ("standard", "full"):
            db, report[profile] = fixture(root, profile, local)
            with sqlite3.connect(db.as_uri() + "?mode=ro", uri=True) as conn:
                counts = {table: conn.execute(f"SELECT count(*) FROM {table}").fetchone()[0]
                          for table in ("reference_items", "reference_skills", "reference_traits", "skins", "commerce_skin_items", "commerce_item_name_ids")}
            report[profile]["counts"] = counts
            print(json.dumps({"profile": profile, **report[profile]}), flush=True)
            if progressive:
                staged_root = root / f"{profile}-personal"
                subprocess.run([exe, "reference_initialization", "progressive_prepare", str(staged_root), str(db), str(wiki)], check=True, timeout=180)
                samples = {mode: [] for mode in ("progressive_baseline", "progressive_staged")}
                for repeat in range(5):
                    order = tuple(samples)
                    for mode in (order if repeat % 2 == 0 else tuple(reversed(order))):
                        samples[mode].append(measure(exe, mode, staged_root))
                report[profile]["seed_install"] = seed_install_samples(exe, root, profile,
                    root / pathlib.Path(FIXTURES[profile][0]).name,
                    root / pathlib.Path(FIXTURES["wiki"][0]).name)
                report[profile]["progressive_samples"] = samples
                report[profile]["progressive_statistics"] = {
                    mode: {key: {"median": statistics.median(v[key] for v in values),
                                 "min": min(v[key] for v in values), "max": max(v[key] for v in values)}
                           for key in values[0] if key.endswith(("_ms", "_kib"))}
                    for mode, values in samples.items()}
                continue
            if category_only:
                child = subprocess.run([exe, "reference_initialization", "category_index", str(db)],
                                       check=True, capture_output=True, text=True, timeout=180)
                print(child.stdout, end="", flush=True)
                samples = [dict(field.split("=", 1) for field in line.split()[1:])
                           for line in child.stdout.splitlines() if line.startswith("category_index ")]
                if len(samples) != 5:
                    raise RuntimeError("Expected five production index measurements")
                report[profile]["index_samples"] = samples
                report[profile]["index_median_ms"] = {
                    key: statistics.median(float(sample[key]) for sample in samples)
                    for key in ("fresh_ms", "live_reuse_ms")}
                continue
            for mode in ("parity", "startup_parity"):
                subprocess.run([exe, "reference_initialization", mode, str(db)], check=True, timeout=180)
            samples = {mode: [] for mode in ("baseline", "prototype", "startup_baseline", "startup_typed")}
            for repeat in range(5):
                order = tuple(samples)
                for mode in (order if repeat % 2 == 0 else tuple(reversed(order))):
                    samples[mode].append(measure(exe, mode, db))
            stats = {}
            for mode, values in samples.items():
                stats[mode] = {key: {"median": statistics.median(v[key] for v in values),
                                     "min": min(v[key] for v in values), "max": max(v[key] for v in values)}
                               for key in values[0] if key.endswith(("_ms", "_kib"))}
            report[profile].update(samples=samples, statistics=stats)
    scope = ("native staged component sequence with synthetic private/library fixture and separately timed production seed installation; excludes host and transport" if progressive else "category index construction and bucket-reusing live rebuild; excludes catalog read and host" if category_only
             else "direct item, alias, Skinventory rows and Commerce mapping projections; excludes owners, indexes, host activation and Wiki import")
    print(json.dumps({"native_build": "Debug (CI)", "scope": scope, "filesystem_cache": "warm", "fixtures": report}, indent=2))

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable")
    parser.add_argument("archives", nargs="?", type=pathlib.Path)
    parser.add_argument("--category-only", action="store_true")
    parser.add_argument("--progressive", action="store_true")
    args = parser.parse_args()
    main(args.executable, args.archives, args.category_only, args.progressive)
