#!/usr/bin/env python3
"""Opt-in Linux host measurement using the existing #81 published seed pair.
No seed compilation, acquisition, adoption, or publication. Native Debug
regression build timings are not representative of the Windows Release DLL.
"""
import hashlib
import json
import pathlib
import resource
import shutil
import sqlite3
import statistics
import subprocess
import sys
import tempfile
import zipfile
import urllib.request

BASE = "https://github.com/abeachco-git/alter_ego/releases/download/public-seed-v1"
FIXTURES = {
    "full": (19018123, "3b1e89c6e98fceddcb8e050affd5f814a6dd6b3425770820ef9d4f2224609cf5"),
    "standard": (12565171, "0946f6c85f0854c64b173d90780da04562ae39b0491d0c5229dfbab4bf53a2c4"),
}

def run_one(exe, mode, db):
    # Each wrapper has exactly one child, so RUSAGE_CHILDREN is per run.
    child = subprocess.run([exe, "reference_initialization", mode, db],
                           check=True, capture_output=True, text=True, timeout=180)
    print(child.stdout.strip(), flush=True)
    print(json.dumps({"peak_rss_kib": resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss}), flush=True)

def measure(exe, mode, db):
    p = subprocess.run([sys.executable, __file__, "--child", exe, mode, str(db)],
                       check=True, capture_output=True, text=True, timeout=200)
    print(p.stdout.strip(), flush=True)
    lines = p.stdout.strip().splitlines()
    fields = dict(field.split("=", 1) for field in lines[0].split()[1:])
    return {"projection_ms": float(fields["projection_ms"]),
            "rows": int(fields["rows"]), "name_index": int(fields["name_index"]),
            "settled_rss_kib": int(fields["settled_rss_kib"]),
            **json.loads(lines[-1])}

def main(exe):
    exe = str(pathlib.Path(exe).resolve())
    report = {}
    with tempfile.TemporaryDirectory(prefix="ae-reference-benchmark-") as temp:
        root = pathlib.Path(temp)
        for profile, (size, digest) in FIXTURES.items():
            name = f"public-seed-{profile}.zip"
            archive = root / name
            # The prepared runtime CI image has Python but not curl.
            # Stream the immutable fixture with a hard size bound.
            request = urllib.request.Request(f"{BASE}/{name}",
                                             headers={"User-Agent": "AlterEgo-offline-benchmark"})
            with urllib.request.urlopen(request, timeout=60) as response, archive.open("xb") as dest:
                total = 0
                while True:
                    chunk = response.read(1024*1024)
                    if not chunk:
                        break
                    total += len(chunk)
                    if total > size:
                        raise RuntimeError(f"Published fixture exceeded pinned size: {name}")
                    dest.write(chunk)
            if archive.stat().st_size != size or hashlib.sha256(archive.read_bytes()).hexdigest() != digest:
                raise RuntimeError(f"Published fixture changed: {name}")
            db = root / f"{profile}.db"
            with zipfile.ZipFile(archive) as z:
                entries = z.infolist()
                if len(entries) != 1 or entries[0].filename != "public.db" or not 0 < entries[0].file_size <= 256*1024*1024:
                    raise RuntimeError("Unexpected archive structure")
                with z.open(entries[0]) as source, db.open("xb") as dest:
                    shutil.copyfileobj(source, dest)
            counts = {}
            with sqlite3.connect(db.as_uri()+"?mode=ro", uri=True) as conn:
                for table in ("reference_items", "reference_skills", "reference_traits",
                              "reference_specializations", "reference_itemstats", "reference_dyes"):
                    counts[table] = conn.execute(f"SELECT count(*) FROM {table}").fetchone()[0]
                counts["complete_items"] = conn.execute("SELECT count(*) FROM reference_items WHERE complete=1").fetchone()[0]
            print(json.dumps({"profile": profile, "archive_sha256": digest,
                              "database_bytes": db.stat().st_size, "counts": counts}), flush=True)
            subprocess.run([exe, "reference_initialization", "parity", str(db)], check=True, timeout=180)
            # Warm-up parity precedes both modes; alternate order and isolate processes.
            samples = {"baseline": [], "prototype": []}
            for repeat in range(3):
                for mode in (("baseline", "prototype") if repeat % 2 == 0 else ("prototype", "baseline")):
                    samples[mode].append(measure(exe, mode, db))
            medians = {mode: {key: statistics.median(s[key] for s in values)
                              for key in ("projection_ms", "peak_rss_kib", "settled_rss_kib")}
                       for mode, values in samples.items()}
            report[profile] = {"database_bytes": db.stat().st_size, "counts": counts,
                               "sha256": digest, "samples": samples, "medians": medians}
            db.unlink()
            archive.unlink()
    print(json.dumps({"native_build": "Debug", "scope": "item projection only", "fixtures": report}, indent=2))

if __name__ == "__main__":
    if len(sys.argv) == 5 and sys.argv[1] == "--child":
        run_one(*sys.argv[2:])
    elif len(sys.argv) == 2:
        main(sys.argv[1])
    else:
        raise SystemExit("usage: benchmark_reference_initialization.py NATIVE_TEST_EXECUTABLE")
