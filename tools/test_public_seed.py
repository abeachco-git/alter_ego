import hashlib
import json
from pathlib import Path
import sqlite3
import subprocess
import sys
import tempfile
from public_seed import build

tool = Path(sys.argv[1])
stamp = 1700000000000000
ids = list(range(1, 8))
rows = [{"id": i, "name": "Item " + str(i), "flags": [], "type": "UpgradeComponent",
         "details": {"type": kind}} for i, kind in enumerate(("Rune", "Sigil", "Default", "Default"), 1)]
rows[2]["details"]["infusion_upgrade_flags"] = ["Infusion"]
rows[3]["details"]["infusion_upgrade_flags"] = ["Enrichment"]
rows += [{"id": 5, "name": "Relic", "flags": [], "type": "Relic"},
         {"id": 6, "name": "Cultural armor", "flags": ["AccountBound"], "type": "Armor",
          "default_skin": 42, "level": 35, "restrictions": ["Human"], "details": {"type": "Coat"}},
         {"id": 7, "name": "Unlock", "flags": [], "type": "Consumable",
          "details": {"type": "Unlock", "skins": [42]}}]
records = [{"kind": "begin", "request_us": stamp, "index": ids, "market": [6, 7]},
           {"kind": "batch", "request_us": stamp+1, "ids": ids, "rows": rows},
           {"kind": "finish", "request_us": stamp+2, "index": ids}]


def write(path, data):
    path.write_text("".join(json.dumps(x)+"\n" for x in data), encoding="utf-8")


with tempfile.TemporaryDirectory() as d:
    root = Path(d)
    output = root / "valid"
    build(tool, output, lambda p: write(p, records))
    manifest = json.loads((output / "manifest.json").read_text())
    assert not manifest["release_eligible"] and manifest["scope"] == "items-only"
    assert hashlib.sha256((output / "public.db").read_bytes()).hexdigest() == manifest["sha256"]
    with sqlite3.connect("file:" + str(output / "public.db") + "?mode=ro", uri=True) as db:
        assert db.execute("SELECT count(*) FROM public_item_index").fetchone() == (7,)
        assert db.execute("SELECT count(*) FROM native_item_flags").fetchone() == (7,)
        assert db.execute("SELECT count(DISTINCT kind) FROM public_upgrade_items").fetchone() == (5,)
        assert db.execute("SELECT item_id FROM commerce_skin_items WHERE skin_id=42 ORDER BY ordinal").fetchall() == [(6,), (7,)]
        assert db.execute("SELECT copper FROM commerce_vendor_prices WHERE skin_id=42").fetchone() == (8000,)
        assert db.execute("SELECT count(*) FROM item_name_aliases").fetchone() == (0,)
        assert db.execute("SELECT count(*) FROM reference_freshness WHERE dataset LIKE '%attempt%'").fetchone() == (0,)
        assert db.execute("SELECT min(verified_at) FROM reference_items").fetchone() == (stamp+1,)
    for i, invalid in enumerate([records[:-1], [records[0], dict(records[1], rows=rows[:-1]), records[2]],
          [records[0], records[1], records[1], records[2]],
          [records[0], records[1], dict(records[2], index=ids[:-1])]]):
        target = root / ("invalid" + str(i))
        try:
            build(tool, target, lambda p: write(p, invalid))
        except subprocess.CalledProcessError:
            assert not target.exists()
        else:
            raise AssertionError("Invalid seed accepted")
    try:
        build(tool, output, lambda p: write(p, records))
    except ValueError:
        assert (output / "public.db").exists()
    else:
        raise AssertionError("Existing seed replaced")
