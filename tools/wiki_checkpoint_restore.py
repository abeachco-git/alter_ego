"""Restore verified incremental journal ranges onto a pinned baseline."""
import argparse
import hashlib
import json
import pathlib
import shutil
import tempfile

def digest(data):
    return hashlib.sha256(data).hexdigest()

def read(path, limit):
    if path.is_symlink() or not path.is_file() or path.stat().st_size > limit:
        raise ValueError(f"invalid checkpoint file: {path}")
    return path.read_bytes()

def recover(baseline, output, base, chunks):
    baseline, output = pathlib.Path(baseline), pathlib.Path(output)
    if output.exists():
        raise ValueError("restore destination exists")
    header = read(baseline / "header.json", 4096)
    pages = baseline / "pages"
    entries = sorted(p for p in pages.iterdir() if not p.name.startswith(".public-seed-"))
    def validate_record(parent, i):
        folder = parent / f"{i:08d}"
        if folder.is_symlink():
            raise ValueError("symlink checkpoint directory")
        body = read(folder / "record.json", 5 * 1024 * 1024)
        checksum = read(folder / "record.sha256", 128).decode()
        if digest(body) != checksum:
            raise ValueError("record checksum mismatch")
        return checksum, len(body)
    total = 0
    for i, p in enumerate(entries):
        if p.name != f"{i:08d}":
            raise ValueError("baseline sequence gap")
        _, size = validate_record(pages, i)
        total += size
    chain = []
    for directory in map(pathlib.Path, chunks):
        raw = read(directory / "checkpoint.json", 512 * 1024)
        sha = digest(raw)
        if read(directory / "checkpoint.sha256", 128).decode() != sha:
            raise ValueError("checkpoint manifest checksum mismatch")
        m = json.loads(raw)
        if (m["format"] != 1 or m["base"] != base or m["header_sha256"] != digest(header)
                or read(directory / "header.json", 4096) != header):
            raise ValueError("checkpoint baseline mismatch")
        chain.append((m, sha, directory))
    chain.sort(key=lambda x: x[0]["start"])
    cursor, previous, run = len(entries), None, None
    for m, sha, directory in chain:
        if run is None:
            run = m["run"]
        if (m["start"] != cursor or m["previous"] != previous or m["run"] != run
                or not cursor < m["end"] <= 4096 or len(m["records"]) != m["end"] - cursor):
            raise ValueError("checkpoint chain gap, overlap or wrong run")
        for i, expected in enumerate(m["records"], cursor):
            actual, size = validate_record(directory / "pages", i)
            if actual != expected:
                raise ValueError("checkpoint record not in manifest")
            total += size
        cursor, previous = m["end"], sha
    if cursor > 4096 or total > 512 * 1024 * 1024:
        raise ValueError("journal resource limit")
    with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
        stage = pathlib.Path(tmp) / "journal"
        (stage / "pages").mkdir(parents=True)
        (stage / "header.json").write_bytes(header)
        def copy_record(src, i):
            name = f"{i:08d}"
            dest = stage / "pages" / name
            dest.mkdir()
            for fn in ("record.json", "record.sha256"):
                shutil.copyfile(src / name / fn, dest / fn)
        for i in range(len(entries)):
            copy_record(pages, i)
        for m, _, directory in chain:
            for i in range(m["start"], m["end"]):
                copy_record(directory / "pages", i)
        stage.rename(output)
    print(f"Recovered {cursor} contiguous journal records")

if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("baseline", type=pathlib.Path)
    p.add_argument("output", type=pathlib.Path)
    p.add_argument("--base", required=True)
    p.add_argument("--chunks", nargs="+", required=True, type=pathlib.Path)
    a = p.parse_args()
    recover(a.baseline, a.output, a.base, a.chunks)
