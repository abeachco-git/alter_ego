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
professions = ["Guardian", "Warrior", "Engineer", "Ranger", "Thief", "Elementalist", "Mesmer", "Necromancer", "Revenant"]
records += [
    {"kind": "pets", "request_us": stamp+3, "index": [1], "rows": [{"id": 1, "name": "Pet", "skills": [{"id": 99}]}]},
    {"kind": "legends", "request_us": stamp+4, "index": ["Legend1"], "rows": [{"id": "Legend1", "code": 1, "swap": 100, "utilities": []}],
     "skills_request_us": stamp+5, "skills": [{"id": 100, "name": "Invoke", "professions": ["Revenant"], "description": "<c>Invocation</c>"}]},
    {"kind": "professions", "request_us": stamp+6, "index": professions,
     "rows": [{"id": name, "code": i+1, "name": name, "specializations": [i+1],
               "skills_by_palette": [[1, 100]], "weapons": {"Sword": {"flags": ["Mainhand"], "skills": [{"id": 100, "slot": "Weapon_1"}]}}}
              for i, name in enumerate(professions)]},
    {"kind": "currencies", "request_us": stamp+7, "index": [1], "rows": [{"id": 1, "name": "Currency", "order": 1}]},
    {"kind": "vault", "request_us": stamp+8, "index": [1], "rows": [{"id": 1, "title": "Objective", "track": "PvE", "acclaim": 10}]},
]


def write(path, data):
    path.write_text("".join(json.dumps(x)+"\n" for x in data), encoding="utf-8")


with tempfile.TemporaryDirectory() as d:
    root = Path(d)
    output = root / "valid"
    build(tool, output, lambda p: write(p, records))
    manifest = json.loads((output / "manifest.json").read_text())
    assert not manifest["release_eligible"] and manifest["scope"] == "items-companions-professions-currencies-vault"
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
        assert db.execute("SELECT count(*) FROM public_professions").fetchone() == (9,)
        assert db.execute("SELECT skill_id FROM public_pet_skills WHERE pet_id=1").fetchone() == (99,)
        assert db.execute("SELECT swap_skill,heal,utilities_known FROM public_legends WHERE code=1").fetchone() == (100, None, 1)
        assert db.execute("SELECT description FROM reference_skills WHERE id=100").fetchone() == ("Invocation",)
        assert db.execute("SELECT count(*) FROM native_currencies").fetchone() == (1,)
        assert db.execute("SELECT title FROM public_vault_objectives").fetchone() == ("Objective",)
        assert db.execute("SELECT request_at FROM reference_record_watermarks WHERE dataset='skill_cache' AND id=100").fetchone() == (stamp+5,)
    for i, invalid in enumerate([records[:-1], [records[0], dict(records[1], rows=rows[:-1]), records[2]],
          [records[0], records[1], records[1], records[2]],
          [records[0], records[1], dict(records[2], index=ids[:-1])],
          records + [records[-1]],
          records[:4] + [dict(records[4], skills=[])] + records[5:],
          records[:5] + [dict(records[5], index=professions[:-1], rows=records[5]["rows"][:-1])] + records[6:],
          records[:-1] + [dict(records[-1], index=[1, 2])]]):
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
