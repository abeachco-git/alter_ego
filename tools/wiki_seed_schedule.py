#!/usr/bin/env python3
"""Admit a reviewed baseline and approved replay for the offline Wiki schedule."""
import argparse
import hashlib
import json
import subprocess
import tempfile
from pathlib import Path
from time import time
from zipfile import ZipFile

from seed_archive import MAX_DATABASE, hash_stream, pack, verify

DATABASE = "public_wiki.db"
ARCHIVE = "wiki-reference.zip"
# Same bounded collection envelope as CollectionJournalBytes + ReplayBytes
# in the native generator. Native replay still requires qualified journal
# records for inputs exceeding the historical 15/64 MiB limits.
REPLAY_LIMIT = 576 * 1024 * 1024
GENERATION_INTERVAL = 30 * 24 * 60 * 60


def regular(path):
    return path.is_file() and not path.is_symlink()


def native_manifest(tool, database, manifest):
    return json.loads(subprocess.check_output(
        [str(tool), "--verify-manifest", str(database), str(manifest)], text=True))


def generate(tool, baseline, approved, output, *, now=None, report=False, publication_at=None, catalogue=None):
    """Use the same admission and outcome rules on Actions and in offline tests."""
    if now is None:
        now = int(time())
    tool = tool.resolve()
    database = baseline / DATABASE
    manifest_path = baseline / "manifest.json"
    replay = approved / "observations.json"
    checksum = approved / "observations.json.sha256"
    if not all(regular(p) for p in (database, manifest_path)):
        return "unavailable"

    # A workflow restart or artifact copy cannot make a seed generation newer.
    manifest = native_manifest(tool, database, manifest_path)
    generated_at = manifest.get("generated_at")
    if generated_at is None:
        return "unavailable"
    if type(generated_at) is not int or not 0 < generated_at <= now:
        raise ValueError("Invalid verified generation age")
    anchor = generated_at if publication_at is None else publication_at
    if type(anchor) is not int or not generated_at <= anchor <= now:
        raise ValueError("Invalid verified publication age")
    if now - anchor < GENERATION_INTERVAL:
        return "not_due"
    if not all(regular(p) for p in (replay, checksum)):
        return "unavailable"

    if checksum.stat().st_size != 64 + 2 + len(replay.name) + 1:
        raise ValueError("Invalid approved replay checksum")
    # The manually selected successful replay run grants approval. Bind that
    # approval to the exact captured file, then pass a private checked copy to
    # the same bounded native replay parser used by direct generation.
    with tempfile.TemporaryDirectory(prefix="wiki-approved-replay-") as tmp:
        staged = Path(tmp) / replay.name
        if not 0 < replay.stat().st_size <= REPLAY_LIMIT:
            raise ValueError("Invalid approved replay size")
        hashed = hashlib.sha256()
        count = 0
        with replay.open("rb") as original, staged.open("xb") as copy:
            while chunk := original.read(1024 * 1024):
                count += len(chunk)
                if count > REPLAY_LIMIT:
                    raise ValueError("Invalid approved replay size")
                hashed.update(chunk)
                copy.write(chunk)
        if not count:
            raise ValueError("Invalid approved replay size")
        with staged.open("rb") as copy:
            digest, size = hash_stream(copy, REPLAY_LIMIT)
        if size != count or digest != hashed.hexdigest() or checksum.read_bytes() != f"{digest}  {replay.name}\n".encode("ascii"):
            raise ValueError("Approved replay checksum mismatch")
        args = [tool, "--scheduled-refresh", baseline, staged, output]
        if catalogue is not None:
            if not regular(catalogue):
                raise ValueError("Missing verified identity catalogue")
            args.extend(("--identity-catalog", catalogue))
        if report:
            args.append("--difference-report")
        status = subprocess.run(args, check=False).returncode
    if status in (3, 4):
        if output.exists() or output.is_symlink():
            raise ValueError("A retained baseline cannot produce a candidate")
        return "unchanged" if status == 3 else "unavailable"
    if status != 0:
        raise ValueError(f"Wiki scheduled generation failed ({status})")

    candidate = output / DATABASE
    candidate_manifest = output / "manifest.json"
    result = native_manifest(tool, candidate, candidate_manifest)
    if result.get("baseline_sha256") != manifest["sha256"]:
        raise ValueError("Scheduled candidate has the wrong verified baseline")
    archive = output / ARCHIVE
    pack(candidate, archive, DATABASE)
    digest, size = verify(archive, DATABASE)
    if digest != result["sha256"] or size != result["bytes"] or size > MAX_DATABASE:
        raise ValueError("Scheduled archive disagrees with the verified candidate")
    # Reopen the delivered member independently of the original source path.
    with tempfile.TemporaryDirectory(prefix="wiki-reopened-candidate-") as tmp:
        reopened = Path(tmp) / DATABASE
        with ZipFile(archive) as packaged:
            reopened.write_bytes(packaged.read(DATABASE))
        native_manifest(tool, reopened, candidate_manifest)
    return "candidate"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--tool", type=Path, required=True)
    parser.add_argument("--baseline", type=Path, required=True)
    parser.add_argument("--approved", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--difference-report", action="store_true")
    parser.add_argument("--publication-at", type=int)
    parser.add_argument("--identity-catalogue", type=Path)
    parser.add_argument("--github-output", type=Path)
    args = parser.parse_args()
    outcome = "error"
    try:
        outcome = generate(args.tool, args.baseline, args.approved, args.output,
                           report=args.difference_report, publication_at=args.publication_at,
                           catalogue=args.identity_catalogue)
    finally:
        if args.github_output:
            report_path = args.output.with_name(args.output.name + ".diagnostics") / "report.json"
            with args.github_output.open("a", encoding="utf-8") as outputs:
                outputs.write(f"outcome={outcome}\n")
                outputs.write(f"report={'true' if args.difference_report and regular(report_path) else 'false'}\n")
    print(f"Wiki scheduled outcome: {outcome}")


if __name__ == "__main__":
    main()
