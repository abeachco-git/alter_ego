#!/usr/bin/env python3
"""Build a staged public catalog seed candidate. Never reads a local player cache.
No publication, credentials, API keys, redirects, or configurable remote hosts.
"""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile
import time
import urllib.request

BASE = "https://api.guildwars2.com"
MAX_BYTES = 16 * 1024 * 1024
MAX_ITEMS = 250_000
MAX_STAGE = 256 * 1024 * 1024
BATCH = 200


class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        raise ValueError("Unexpected public API redirect")


def get(path):
    # Fixed caller-owned endpoint paths; no credentials or environment proxy.
    opener = urllib.request.build_opener(urllib.request.ProxyHandler({}), NoRedirect())
    req = urllib.request.Request(BASE + path, headers={"User-Agent": "AlterEgo-PublicSeed/1.0", "Accept": "application/json"})
    stamp = time.time_ns() // 1000
    with opener.open(req, timeout=30) as response:
        data = response.read(MAX_BYTES + 1)
        if response.status != 200 or len(data) > MAX_BYTES:
            raise ValueError("Invalid public API response")
    def unique(pairs):
        result = {}
        for key, value in pairs:
            if key in result:
                raise ValueError("Duplicate API key")
            result[key] = value
        return result
    value = json.loads(data, object_pairs_hook=unique)
    time.sleep(0.35)
    return stamp, value


def index(value, allow_zero=False):
    if not isinstance(value, list) or not 0 < len(value) <= MAX_ITEMS:
        raise ValueError("Invalid public index")
    if any(type(i) is not int or not (0 if allow_zero else 1) <= i <= 4294967295 for i in value) or len(set(value)) != len(value):
        raise ValueError("Invalid public IDs")
    return sorted(value)


def acquire(path):
    stamp, items = get("/v2/items?lang=en")
    items = index(items)
    _, market = get("/v2/commerce/prices")
    market = index(market)
    with path.open("xb") as out:
        def write(record):
            encoded = (json.dumps(record, ensure_ascii=False, allow_nan=False, separators=(",", ":")) + "\n").encode()
            if out.tell() + len(encoded) > MAX_STAGE:
                raise ValueError("Staging limit exceeded")
            out.write(encoded)
        write({"kind": "begin", "request_us": stamp, "index": items, "market": market})
        for start in range(0, len(items), BATCH):
            ids = items[start:start+BATCH]
            stamp, rows = get("/v2/items?lang=en&ids=" + ",".join(map(str, ids)))
            write({"kind": "batch", "request_us": stamp, "ids": ids, "rows": rows})
        stamp, final = get("/v2/items?lang=en")
        if index(final) != items:
            raise ValueError("Item index changed during scan")
        write({"kind": "finish", "request_us": stamp, "index": items})
        schema = "&v=2019-12-19T00:00:00.000Z"
        for kind, endpoint, version in (
            ("pets", "pets", ""), ("legends", "legends", schema),
            ("professions", "professions", schema), ("currencies", "currencies", ""),
            ("vault", "wizardsvault/objectives", ""),
            ("mount_types", "mounts/types", ""), ("mount_skins", "mounts/skins", ""),
            ("gliders", "gliders", ""), ("minis", "minis", ""),
            ("outfits", "outfits", ""), ("titles", "titles", ""),
            ("novelties", "novelties", ""), ("jadebots", "jadebots", ""),
            ("skiffs", "skiffs", ""), ("finishers", "finishers", ""),
            ("mailcarriers", "mailcarriers", ""), ("emotes", "emotes", ""),
            ("home_nodes", "home/nodes", ""), ("home_cats", "home/cats", ""),
            ("homestead_glyphs", "homestead/glyphs", ""), ("dailycrafting", "dailycrafting", ""),
            ("homestead_decorations", "homestead/decorations", ""), ("materials", "materials", ""),
            ("masteries", "masteries", ""), ("recipes", "recipes", "&v=2022-03-09T02:00:00.000Z"),
        ):
            path = "/v2/" + endpoint + "?lang=en"
            _, expected = get(path + version)
            if kind == "recipes":
                # The old recipe schema omits currency-bearing recipes. A single
                # source-qualified snapshot uses the earliest batch start.
                expected = index(expected)
                rows, stamp, staged_bytes = [], None, 0
                for start in range(0, len(expected), BATCH):
                    batch_ids = expected[start:start+BATCH]
                    batch_stamp, batch = get(path + "&ids=" + ",".join(map(str, batch_ids)) + version)
                    if not isinstance(batch, list) or len(batch) != len(batch_ids):
                        raise ValueError("Incomplete recipe batch")
                    staged_bytes += len(json.dumps(batch, ensure_ascii=False, separators=(",", ":")).encode())
                    if staged_bytes > MAX_BYTES:
                        raise ValueError("Recipe snapshot exceeds bound")
                    if stamp is None:
                        stamp = batch_stamp
                    rows.extend(batch)
            else:
                stamp, rows = get(path + "&ids=all" + version)
            record = {"kind": kind, "request_us": stamp, "index": expected, "rows": rows}
            if kind == "legends":
                swaps = index(sorted({row["swap"] for row in rows}))
                if len(swaps) > BATCH:
                    raise ValueError("Too many legend swap skills")
                skill_stamp, skills = get("/v2/skills?lang=en&ids=" + ",".join(map(str, swaps)))
                record.update(skills_request_us=skill_stamp, skills=skills)
            _, final = get(path + version)
            if not isinstance(expected, list) or not isinstance(final, list) or sorted(expected) != sorted(final):
                raise ValueError("Public catalog index changed: " + kind)
            write(record)
        for dataset in ("skills", "traits", "specializations", "itemstats", "colors", "skins", "achievements"):
            path = "/v2/" + dataset + "?lang=en"
            allow_zero = dataset == "colors"
            stamp, initial = get(path)
            initial = index(initial, allow_zero)
            write({"kind": "reference_begin", "dataset": dataset, "request_us": stamp, "index": initial})
            for start in range(0, len(initial), BATCH):
                ids = initial[start:start+BATCH]
                stamp, rows = get(path + "&ids=" + ",".join(map(str, ids)))
                write({"kind": "reference_batch", "dataset": dataset, "request_us": stamp, "ids": ids, "rows": rows})
            stamp, final = get(path)
            if index(final, allow_zero) != initial:
                raise ValueError("Reference catalog index changed: " + dataset)
            write({"kind": "reference_finish", "dataset": dataset, "request_us": stamp, "index": initial})
        group_path = "/v2/achievements/groups?lang=en"
        category_path = "/v2/achievements/categories?lang=en"
        _, group_ids = get(group_path)
        group_stamp, groups = get(group_path + "&ids=all")
        _, category_ids = get(category_path)
        category_stamp, categories = get(category_path + "&ids=all")
        _, group_final = get(group_path)
        _, category_final = get(category_path)
        if sorted(group_ids) != sorted(group_final) or sorted(category_ids) != sorted(category_final):
            raise ValueError("Achievement group/category index changed")
        write({"kind": "achievement_groups", "request_us": group_stamp, "category_request_us": category_stamp,
               "group_ids": group_ids, "category_ids": category_ids, "groups": groups, "categories": categories})


def digest(path):
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def verify_candidate(tool, directory):
    db, manifest = directory / "public.db", directory / "manifest.json"
    if not manifest.is_file() or manifest.is_symlink() or not 0 < manifest.stat().st_size <= 32 * 1024 * 1024:
        raise ValueError("Invalid seed manifest")
    m = json.loads(manifest.read_text(encoding="utf-8"))
    if not db.is_file() or db.is_symlink() or not 0 < db.stat().st_size <= MAX_STAGE or m["bytes"] != db.stat().st_size or m["sha256"] != digest(db):
        raise ValueError("Seed checksum or size mismatch")
    subprocess.run([str(tool.absolute()), "--verify", str(db), str(manifest)], check=True, timeout=120)


def build(tool, destination, fetch=acquire):
    # Publish only a new candidate directory, after native verification and
    # complete checksum manifest. Prior candidates are never overwritten.
    destination = destination.absolute()
    if destination.exists() or destination.is_symlink():
        raise ValueError("Destination already exists")
    with tempfile.TemporaryDirectory(prefix=".public-seed-", dir=destination.parent) as work:
        work = Path(work)
        staged = work / "observations.ndjson"
        fetch(staged)
        candidate = work / "candidate"
        candidate.mkdir()
        db = candidate / "public.db"
        result = subprocess.run([str(tool.absolute()), str(staged), str(db)], check=True, stdout=subprocess.PIPE, text=True)
        coverage = json.loads(result.stdout)
        if not 0 < db.stat().st_size <= MAX_STAGE or any((candidate / ("public.db" + suffix)).exists() for suffix in ("-wal", "-shm", "-journal")):
            raise ValueError("Invalid standalone seed candidate")
        manifest = {"format": 1, "scope": "public-reference-catalogs", "release_eligible": False,
                    "source": BASE, "language": "en", "sha256": digest(db),
                    "bytes": db.stat().st_size, "observations_sha256": digest(staged),
                    "coverage": coverage, "profession_schema": "2019-12-19T00:00:00.000Z"}
        (candidate / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
        verify_candidate(tool, candidate)
        candidate.rename(destination)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--tool", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    build(args.tool, args.output)
