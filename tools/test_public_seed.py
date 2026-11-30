import hashlib
import json
from pathlib import Path
import sqlite3
import shutil
import subprocess
import sys
import tempfile


tool = Path(sys.argv[1])
plan = json.loads(subprocess.check_output([str(tool.absolute()), "--acquisition-plan"]))
assert plan["batch_limit"] == 200
specs = {s["kind"]: s for s in plan["additional"]}
assert len(specs) == 20
assert {k for k, v in specs.items() if v["numeric_batches"]} == {"recipes", "homestead_decorations"}
assert specs["recipes"]["version"] == "&v=2022-03-09T02:00:00.000Z"
assert specs["mount_types"]["version"] == specs["mount_skins"]["version"] == "&v=2025-08-29T01:00:00.000Z"

def build(tool, destination, fixture):
    with tempfile.TemporaryDirectory(dir=destination.parent) as work:
        observations = Path(work) / "observations.ndjson"
        fixture(observations)
        subprocess.run([str(tool.absolute()), "--from-observations", str(observations), str(destination)], check=True)

def verify_candidate(tool, destination):
    subprocess.run([str(tool.absolute()), "--verify", str(destination / "public.db"), str(destination / "manifest.json")], check=True)

stamp = 1700000000000000
ids = list(range(1, 8))
rows = [{"id": i, "name": "Item " + str(i), "flags": [], "type": "UpgradeComponent",
         "details": {"type": kind}} for i, kind in enumerate(("Rune", "Sigil", "Default", "Default"), 1)]
rows[2]["details"]["infusion_upgrade_flags"] = ["Infusion"]
rows[3]["details"]["infusion_upgrade_flags"] = ["Enrichment"]
rows += [{"id": 5, "name": "Relic", "flags": [], "type": "Relic"},
         {"id": 6, "name": "Cultural armor", "flags": ["AccountBound", "AccountBindOnUse", "SoulBindOnUse", "NoSell"], "game_types": ["Pve", "Wvw"], "type": "Armor",
          "default_skin": 42, "level": 35, "restrictions": ["Human"], "details": {"type": "Coat"}},
         {"id": 7, "name": "Unlock", "flags": [], "type": "Consumable",
          "details": {"type": "Unlock", "skins": [42]}}]
records = [{"kind": "begin", "request_us": stamp, "index": ids, "market": [6, 7]},
           {"kind": "batch", "request_us": stamp+1, "ids": ids, "rows": rows},
           {"kind": "finish", "request_us": stamp+2, "index": ids}]
professions = ["Guardian", "Warrior", "Engineer", "Ranger", "Thief", "Elementalist", "Mesmer", "Necromancer", "Revenant"]
records += [
    {"kind": "pets", "request_us": stamp+3, "index": [1], "rows": [{"id": 1, "name": "", "skills": [{"id": 99}]}]},
    {"kind": "legends", "request_us": stamp+4, "index": ["Legend1"], "rows": [{"id": "Legend1", "code": 1, "swap": 100, "utilities": []}],
     "skills_request_us": stamp+5, "skills": [{"id": 100, "name": "Invoke", "professions": ["Revenant"], "description": "<c>Invocation</c>"}]},
    {"kind": "professions", "request_us": stamp+6, "index": professions,
     "rows": [{"id": name, "code": i+1, "name": name, "specializations": [i+1],
               "flags": [], "skills": [{"id": 100, "type": "Profession"}],
               "training": [{"id": 1, "category": "Skills", "name": "Track", "track": [{"cost": 0, "type": "Skill", "skill_id": 100}]}],
               "skills_by_palette": [[1, 100]], "weapons": {"Sword": {"flags": ["Mainhand"], "skills": [{"id": 100, "slot": "Weapon_1"}]}}}
              for i, name in enumerate(professions)]},
    {"kind": "currencies", "request_us": stamp+7, "index": [1, 2], "rows": [{"id": 1, "name": "Currency", "order": 1}, {"id": 2, "name": "", "order": 2}]},
    {"kind": "vault", "request_us": stamp+8, "index": [1], "rows": [{"id": 1, "title": "", "track": "PvE", "acclaim": 10}]},
]
reference_rows = {
    "skills": [{"id": 100, "name": "Invoke", "professions": ["Revenant"], "description": "<c>Invocation</c>"},
               {"id": 101, "name": "Pet skill", "professions": ["Ranger"]}, {"id": 102, "name": ""}],
    "traits": [{"id": 1, "name": "Trait", "tier": 1, "order": 0}],
    "specializations": [{"id": 1, "name": "Spec", "profession": "Guardian", "minor_traits": [1], "weapon_trait": 1},
                        {"id": 2, "name": "Spec2", "weapon_trait": None}, {"id": 3, "name": "Spec3"}],
    "itemstats": [{"id": i, "name": "Stat " + str(i), "attributes": [{"attribute": "Power", "multiplier": 0.1, "value": 2} if i != 2 else {"attribute": "Power", "multiplier": None}]} for i in range(1, 51)] + [{"id": 51, "name": "", "attributes": []}],
    "colors": [{"id": i, "name": "Dye " + str(i), "base_rgb": [1, 2, 3], "item": 42, "categories": [],
                "fur": {"brightness": -5, "contrast": 1.25, "rgb": [4, 5, 6]}} for i in range(100)],
    "skins": [{"id": 42, "name": "Armor", "type": "Armor", "flags": ["ShowInWardrobe"], "restrictions": [],
               "details": {"type": "Coat", "weight_class": "Light", "dye_slots": {"default": [{"material": "cloth", "color_id": 0}, None],
                    "overrides": {"HumanMale": [None, {"material": "metal", "color_id": 42}], "AsuraFemale": []}}}},
              {"id": 43, "name": "", "type": "Weapon", "description": "", "flags": [], "restrictions": [],
               "details": {"type": "Shortbow", "damage_type": "Physical"}}],
    "achievements": [{"id": 1, "name": "", "description": "", "requirement": "Do it", "type": "Default",
                      "flags": [], "tiers": [{"count": 1, "points": 2}, {"count": 2, "points": 3}],
                      "point_cap": 0, "locked_text": "", "rewards": [{"type": "Mastery", "id": 42, "region": "Tyria"}],
                      "bits": [{}, {"type": "Text", "text": "One"}, {"type": None, "id": None}, {"type": "Item", "id": 42}]},
                     {"id": 2, "name": "Untyped achievement", "description": "", "requirement": "",
                      "flags": [], "tiers": [{"count": 1, "points": 1}]}],
}
for n, (dataset, entries) in enumerate(reference_rows.items()):
    first = stamp + 10 + n * 3
    expected = [row["id"] for row in entries]
    records.extend([
        {"kind": "reference_begin", "dataset": dataset, "request_us": first, "index": expected},
        {"kind": "reference_batch", "dataset": dataset, "request_us": first + 1, "ids": expected, "rows": entries},
        {"kind": "reference_finish", "dataset": dataset, "request_us": first + 2, "index": expected},
    ])
records.append({"kind": "achievement_groups", "request_us": stamp+40, "category_request_us": stamp+41,
    "group_ids": ["group"], "category_ids": [1],
    "groups": [{"id": "group", "name": "Group", "categories": [1]}],
    "categories": [{"id": 1, "name": "Category", "icon": "icon", "achievements": [1]}]})


additional_records = [
    {"kind": "mount_types", "request_us": stamp+9, "index": ["raptor"], "rows": [{"id": "raptor", "name": "Raptor", "guid": "source-guid", "default_skin": 3, "skills": [{"id": 7, "slot": "MountAbility1"}, {"id": None}, {}], "skins": [3]}]},
    {"kind": "mount_skins", "request_us": stamp+9, "index": [3], "rows": [{"id": 3, "mount_guid": "source-guid", "name": "Skin", "icon": "", "dye_slots": [None, {"color_id": 0, "material": "cloth"}, {"material": None}]}]},
    {"kind": "gliders", "request_us": stamp+9, "index": [4, 5], "rows": [{"id": 4, "name": "Glider", "description": "", "icon": "", "order": 0, "unlock_items": [], "default_dyes": [0, None]}, {"id": 5, "name": "Other", "unlock_items": None}]},
    {"kind": "minis", "request_us": stamp+9, "index": [6], "rows": [{"id": 6, "name": "Mini", "icon": "", "order": 1, "item_id": 7}]},
    {"kind": "outfits", "request_us": stamp+9, "index": [7], "rows": [{"id": 7, "name": "", "icon": "icon", "unlock_items": []}]},
    {"kind": "titles", "request_us": stamp+9, "index": [8], "rows": [{"id": 8, "name": "Title", "achievement": None, "achievements": [11, 12]}]},
    {"kind": "novelties", "request_us": stamp+9, "index": [9], "rows": [{"id": 9, "name": "Novelty", "description": "", "icon": "icon", "slot": "Toy", "unlock_item": [13]}]},
    {"kind": "jadebots", "request_us": stamp+9, "index": [10], "rows": [{"id": 10, "name": "Jade bot", "description": None, "unlock_item": 14}]},
    {"kind": "skiffs", "request_us": stamp+9, "index": [11], "rows": [{"id": 11, "name": "", "icon": "icon", "dye_slots": [{"color_id": 0, "material": None}, None]}]},
    {"kind": "finishers", "request_us": stamp+9, "index": [12], "rows": [{"id": 12, "name": "Finisher", "icon": "icon", "order": 0, "unlock_details": "", "unlock_items": []}]},
    {"kind": "mailcarriers", "request_us": stamp+9, "index": [13], "rows": [{"id": 13, "name": "Carrier", "order": 0, "flags": ["Permanent", "", None], "unlock_items": [15]}]},
    {"kind": "emotes", "request_us": stamp+9, "index": ["dance", "wave"], "rows": [{"id": "dance", "commands": ["/dance", "/d"], "unlock_items": [16]}, {"id": "wave", "commands": []}]},
    {"kind": "home_nodes", "request_us": stamp+9, "index": ["node-a", "node-b"], "rows": [{"id": "node-a"}, {"id": "node-b"}]},
    {"kind": "home_cats", "request_us": stamp+9, "index": [20, 21], "rows": [{"id": 20, "hint": ""}, {"id": 21, "hint": None}]},
    {"kind": "homestead_glyphs", "request_us": stamp+9, "index": ["glyph-a"], "rows": [{"id": "glyph-a", "item_id": 18, "slot": "logging"}]},
    {"kind": "dailycrafting", "request_us": stamp+9, "index": ["recipe-cooldown"], "rows": [{"id": "recipe-cooldown"}]},
    {"kind": "homestead_decorations", "request_us": stamp+9, "index": [22], "rows": [{"id": 22, "name": "Decoration", "description": "", "max_count": 0, "categories": [5, 2]}]},
    {"kind": "materials", "request_us": stamp+9, "index": [23], "rows": [{"id": 23, "name": "", "order": 0, "items": [15, 16]}]},
    {"kind": "masteries", "request_us": stamp+9, "index": [24], "rows": [{"id": 24, "name": "Mastery", "region": "Tyria", "levels": [{"name": "", "point_cost": 0, "description": None}, {"name": "Second", "exp_cost": 1000, "instruction": ""}]}]},
    {"kind": "recipes", "request_us": stamp+9, "index": [25], "rows": [{"id": 25, "type": "Component", "output_item_id": 42, "output_item_count": 1, "output_upgrade_id": 0, "time_to_craft_ms": 1000, "disciplines": ["Chef", "Scribe"], "min_rating": 0, "flags": ["AutoLearned"], "ingredients": [{"type": "Item", "id": 42, "count": 2}, {"type": "Currency", "id": 42, "count": 3}, {"type": "GuildUpgrade", "id": 42, "count": 4}], "guild_ingredients": [{"upgrade_id": 5, "count": 2}], "chat_link": ""}]},
]
def write(path, data, additional=additional_records):
    data = list(data)
    for i, record in enumerate(data):
        if record["kind"] == "reference_begin":
            data[i:i] = additional
            break
    path.write_text("".join(json.dumps(x)+"\n" for x in data), encoding="utf-8")


with tempfile.TemporaryDirectory() as d:
    root = Path(d)
    output = root / "valid"
    build(tool, output, lambda p: write(p, records))
    manifest = json.loads((output / "manifest.json").read_text())
    assert not manifest["release_eligible"] and manifest["scope"] == "public-reference-catalogs"
    assert hashlib.sha256((output / "public.db").read_bytes()).hexdigest() == manifest["sha256"]
    assert manifest["coverage"]["currencies"]["ids"] == [1, 2]
    assert manifest["coverage"]["legends"]["skill_ids"] == [100]
    assert manifest["coverage"]["legends"]["skills_request_us"] == stamp+5
    assert manifest["coverage"]["skins"]["ids"] == [42,43]
    assert manifest["coverage"]["achievement_groups"]["category_ids"] == [1]
    assert manifest["coverage"]["items"]["closed_us"] == stamp+2
    with sqlite3.connect("file:" + str(output / "public.db") + "?mode=ro", uri=True) as db:
        assert db.execute("SELECT count(*) FROM public_additional_definitions").fetchone() == (24,)
        assert db.execute("SELECT text_value FROM public_additional_values WHERE dataset='mount_types' AND field='guid'").fetchone() == ("source-guid",)
        assert db.execute("SELECT text_value FROM public_additional_values WHERE dataset='mount_skins' AND field='mount_guid'").fetchone() == ("source-guid",)
        assert db.execute("SELECT count(*) FROM public_additional_values WHERE dataset='mount_skins' AND field='mount'").fetchone() == (0,)
        assert db.execute("SELECT number_value,text_value,present_mask FROM public_additional_values WHERE dataset='mount_types' AND field='skills' AND ordinal=0").fetchone() == (7,"MountAbility1",3)
        assert db.execute("SELECT kind,number_value,text_value,present_mask FROM public_additional_values WHERE dataset='mount_skins' AND field='dye_slots' AND ordinal=1").fetchone() == ("pair",0,"cloth",3)
        assert db.execute("SELECT kind,number_value FROM public_additional_values WHERE dataset='gliders' AND field='unlock_items' ORDER BY id").fetchall() == [("array",0),("null",None)]
        assert db.execute("SELECT text_value FROM public_additional_values WHERE dataset='outfits' AND field='name'").fetchone() == ("",)
        assert db.execute("SELECT kind,number_value FROM public_additional_values WHERE dataset='titles' AND field='achievement'").fetchone() == ("null",None)
        assert db.execute("SELECT number_value FROM public_additional_values WHERE dataset='titles' AND field='achievements' AND ordinal>=0 ORDER BY ordinal").fetchall() == [(11,), (12,)]
        assert db.execute("SELECT kind,number_value FROM public_additional_values WHERE dataset='novelties' AND field='unlock_item' ORDER BY ordinal").fetchall() == [("array",1),("number",13)]
        assert db.execute("SELECT kind,number_value FROM public_additional_values WHERE dataset='jadebots' AND field='unlock_item'").fetchone() == ("number",14)
        assert db.execute("SELECT number_value,text_value,present_mask FROM public_additional_values WHERE dataset='skiffs' AND field='dye_slots' AND ordinal=0").fetchone() == (0,None,3)
        assert db.execute("SELECT text_value FROM public_additional_values WHERE dataset='finishers' AND field='unlock_details'").fetchone() == ("",)
        assert db.execute("SELECT kind,text_value FROM public_additional_values WHERE dataset='mailcarriers' AND field='flags' AND ordinal>=0 ORDER BY ordinal").fetchall() == [("text","Permanent"),("text",""),("null",None)]
        assert db.execute("SELECT id FROM public_additional_definitions WHERE dataset='emotes' ORDER BY id").fetchall() == [("dance",),("wave",)]
        assert db.execute("SELECT text_value FROM public_additional_values WHERE dataset='emotes' AND id='dance' AND field='commands' AND ordinal>=0 ORDER BY ordinal").fetchall() == [("/dance",),("/d",)]
        assert db.execute("SELECT count(*) FROM public_additional_values WHERE dataset='emotes' AND field='name'").fetchone() == (0,)
        assert db.execute("SELECT id FROM public_additional_definitions WHERE dataset='home_nodes' ORDER BY id").fetchall() == [("node-a",),("node-b",)]
        assert db.execute("SELECT kind,text_value FROM public_additional_values WHERE dataset='home_cats' ORDER BY id").fetchall() == [("text",""),("null",None)]
        assert db.execute("SELECT number_value FROM public_additional_values WHERE dataset='homestead_glyphs' AND field='item_id'").fetchone() == (18,)
        assert db.execute("SELECT id FROM public_additional_definitions WHERE dataset='dailycrafting'").fetchone() == ("recipe-cooldown",)
        assert db.execute("SELECT count(*) FROM public_additional_values WHERE dataset IN ('home_nodes','dailycrafting')").fetchone() == (0,)
        assert db.execute("SELECT number_value FROM public_additional_values WHERE dataset='homestead_decorations' AND field='categories' AND ordinal>=0 ORDER BY ordinal").fetchall() == [(5,), (2,)]
        assert db.execute("SELECT number_value FROM public_additional_values WHERE dataset='materials' AND field='items' AND ordinal>=0 ORDER BY ordinal").fetchall() == [(15,), (16,)]
        assert db.execute("SELECT kind,text_value FROM public_additional_values WHERE dataset='masteries' AND field='levels.name' ORDER BY ordinal").fetchall() == [("text",""),("text","Second")]
        assert db.execute("SELECT number_value FROM public_additional_values WHERE dataset='masteries' AND field='levels.point_cost'").fetchone() == (0,)
        assert db.execute("SELECT text_value FROM public_additional_values WHERE dataset='recipes' AND field='ingredients.type' ORDER BY ordinal").fetchall() == [("Item",),("Currency",),("GuildUpgrade",)]
        assert db.execute("SELECT number_value FROM public_additional_values WHERE dataset='recipes' AND field='ingredients.id' ORDER BY ordinal").fetchall() == [(42,), (42,), (42,)]
        assert db.execute("SELECT number_value FROM public_additional_values WHERE dataset='recipes' AND field='guild_ingredients.upgrade_id'").fetchone() == (5,)
        assert db.execute("SELECT count(*) FROM public_item_index").fetchone() == (7,)
        assert db.execute("SELECT count(*) FROM native_item_flags").fetchone() == (7,)
        item_metadata = json.loads(db.execute("SELECT optional_metadata FROM reference_items WHERE id=6").fetchone()[0])
        assert item_metadata["flags"] == rows[5]["flags"] and item_metadata["game_types"] == rows[5]["game_types"]
        assert db.execute("SELECT count(DISTINCT kind) FROM public_upgrade_items").fetchone() == (5,)
        assert db.execute("SELECT item_id FROM commerce_skin_items WHERE skin_id=42 ORDER BY ordinal").fetchall() == [(6,), (7,)]
        assert db.execute("SELECT copper FROM commerce_vendor_prices WHERE skin_id=42").fetchone() == (8000,)
        assert db.execute("SELECT count(*) FROM item_name_aliases").fetchone() == (0,)
        assert db.execute("SELECT count(*) FROM reference_freshness WHERE dataset LIKE '%attempt%'").fetchone() == (0,)
        assert db.execute("SELECT min(verified_at) FROM reference_items").fetchone() == (stamp+1,)
        assert db.execute("SELECT count(*) FROM public_professions").fetchone() == (9,)
        assert db.execute("SELECT skill_id FROM public_pet_skills WHERE pet_id=1").fetchone() == (99,)
        assert db.execute("SELECT name FROM public_pets WHERE id=1").fetchone() == ("",)
        assert db.execute("SELECT swap_skill,heal,utilities_known FROM public_legends WHERE code=1").fetchone() == (100, None, 1)
        assert db.execute("SELECT description FROM reference_skills WHERE id=100").fetchone() == ("Invocation",)
        assert db.execute("SELECT id,name FROM native_currencies ORDER BY id").fetchall() == [(1,"Currency"), (2,"")]
        assert db.execute("SELECT id FROM reference_record_watermarks WHERE dataset='native_currencies' ORDER BY id").fetchall() == [(1,), (2,)]
        assert db.execute("SELECT title FROM public_vault_objectives").fetchone() == ("",)
        assert db.execute("SELECT request_at FROM reference_record_watermarks WHERE dataset='skill_cache' AND id=100").fetchone() == (stamp+11,)
        assert db.execute("SELECT count(*) FROM reference_skills").fetchone() == (3,)
        assert db.execute("SELECT count(*) FROM reference_itemstats").fetchone() == (51,)
        assert db.execute("SELECT count(*) FROM reference_dyes").fetchone() == (100,)
        assert db.execute("SELECT cloth_r,cloth_g,cloth_b FROM reference_dyes WHERE id=0").fetchone() == (1,2,3)
        assert db.execute("SELECT value FROM reference_specializations_minor_traits WHERE id=1").fetchone() == (1,)
        assert db.execute("SELECT id,weapon_trait,weapon_trait_known FROM reference_specializations ORDER BY id").fetchall() == [(1,1,1),(2,None,1),(3,None,0)]
        assert db.execute("SELECT saved_at FROM reference_freshness WHERE dataset='public_stats'").fetchone() == (stamp//1000000,)
        assert db.execute("SELECT multiplier,offset_value,present_mask FROM reference_itemstats_attributes WHERE id=1").fetchone() == (0.1,2.0,3)
        assert db.execute("SELECT multiplier,offset_value,present_mask FROM reference_itemstats_attributes WHERE id=2").fetchone() == (None,None,1)
        assert db.execute("SELECT formula_kind FROM reference_itemstats WHERE id=2").fetchone() == (2,)
        assert db.execute("SELECT name,catalog,fashion,dye_slot_count FROM skins WHERE id=42").fetchone() == ("Armor",1,0,1)
        assert db.execute("SELECT name,catalog,fashion FROM skins WHERE id=43").fetchone() == ("",1,0)
        assert db.execute("SELECT id,name FROM achievement_names ORDER BY id").fetchall() == [(1,""), (2,"Untyped achievement")]
        assert db.execute("SELECT id,type FROM achievement_definitions ORDER BY id").fetchall() == [(1,"Default"),(2,"")]
        assert manifest["coverage"]["achievements"]["ids"] == [1,2]
        assert db.execute("SELECT max_count,total_ap FROM achievement_definitions WHERE id=1").fetchone() == (2,5)
        assert db.execute("SELECT locked_text,point_cap,tiers_known,rewards_known FROM achievement_definitions WHERE id=1").fetchone() == ("",0,1,1)
        assert db.execute("SELECT required_count,points FROM achievement_tiers WHERE id=1 ORDER BY ordinal").fetchall() == [(1,2),(2,3)]
        assert db.execute("SELECT type,reward_id,region FROM achievement_rewards WHERE id=1").fetchone() == ("Mastery",42,"Tyria")
        assert db.execute("SELECT ordinal,type,item_id,text,present_mask FROM achievement_bits WHERE id=1 ORDER BY ordinal").fetchall() == [(0,None,None,None,0),(1,"Text",None,"One",5),(2,None,None,None,3),(3,"Item",42,None,3)]
        assert db.execute("SELECT bits_state FROM achievement_definitions WHERE id=1").fetchone() == (1,)
        assert db.execute("SELECT item_id,categories_known,materials_known FROM reference_dyes WHERE id=0").fetchone() == (42,1,1)
        assert db.execute("SELECT brightness,contrast,r,g,b FROM reference_dye_materials WHERE id=0 AND material='fur'").fetchone() == (-5,1.25,4,5,6)
        assert db.execute("SELECT value FROM skin_dye_materials WHERE skin_id=42 ORDER BY ordinal").fetchall() == [("cloth",),("",)]
        assert db.execute("SELECT usable,color_id FROM skin_dye_slots WHERE skin_id=42 AND field='default_dyes' ORDER BY ordinal").fetchall() == [(1,0),(0,None)]
        assert db.execute("SELECT count(*) FROM skin_dye_layouts WHERE skin_id=42 AND field='dye_overrides'").fetchone() == (2,)
        assert db.execute("SELECT text_value FROM skin_extra_snapshots WHERE skin_id=43 AND field='damage_type'").fetchone() == ("Physical",)
        assert db.execute("SELECT cost,skill_id,trait_id FROM public_profession_training_steps WHERE profession='Guardian'").fetchone() == (0,100,None)
        assert db.execute("SELECT count(*) FROM public_profession_extra_snapshots WHERE field='flags'").fetchone() == (9,)
        assert db.execute("SELECT achievement_id FROM achievement_category_members WHERE category_id=1").fetchone() == (1,)
        assert db.execute("SELECT saved_at FROM reference_freshness WHERE dataset='ach_name_index_verified'").fetchone() == (stamp//1000000,)
    # Run the actual acquisition orchestration with injected HTTP responses.
    responses = {}
    def bulk(path, index, rows, version="", numeric=False):
        responses[path + version] = index
        if numeric:
            for start in range(0, len(index), plan["batch_limit"]):
                batch = sorted(index)[start:start+plan["batch_limit"]]
                responses[path + "&ids=" + ",".join(map(str, batch)) + version] = [r for r in rows if r["id"] in batch]
        else:
            responses[path + "&ids=all" + version] = rows
    bulk("/v2/items?lang=en", ids, rows, numeric=True)
    responses["/v2/commerce/prices"] = records[0]["market"]
    for r in records[3:8]:
        key = r["kind"]
        endpoint = "wizardsvault/objectives" if key == "vault" else key
        version = "&v=" + plan["legend_schema"] if key == "legends" else "&v=" + plan["profession_schema"] if key == "professions" else ""
        bulk("/v2/" + endpoint + "?lang=en", r["index"], r["rows"], version)
        if key == "legends":
            responses["/v2/skills?lang=en&ids=100"] = r["skills"]
    for r in additional_records:
        spec = specs[r["kind"]]
        if r["kind"] == "homestead_decorations":
            decoration_rows = [dict(r["rows"][0], id=i) for i in range(1, 202)]
            bulk("/v2/" + spec["endpoint"] + "?lang=en", list(range(1, 202)), decoration_rows, spec["version"], True)
        else:
            bulk("/v2/" + spec["endpoint"] + "?lang=en", r["index"], r["rows"], spec["version"], spec["numeric_batches"])
    for key, definitions in reference_rows.items():
        bulk("/v2/" + key + "?lang=en", [r["id"] for r in definitions], definitions, numeric=True)
    group = records[-1]
    bulk("/v2/achievements/groups?lang=en", group["group_ids"], group["groups"])
    bulk("/v2/achievements/categories?lang=en", group["category_ids"], group["categories"])
    replay_input = root / "responses.json"
    replay_input.write_text(json.dumps(responses), encoding="utf-8")
    replay = root / "native-replay"
    subprocess.run([str(tool.absolute()), "--replay", str(replay_input), str(replay)], check=True)
    replay_coverage = json.loads((replay / "manifest.json").read_text())["coverage"]
    for key, value in manifest["coverage"].items():
        for field in ("ids", "skill_ids", "group_ids", "category_ids"):
            if field in value:
                assert replay_coverage[key][field] == (list(range(1, 202)) if key == "homestead_decorations" and field == "ids" else value[field])
    # The production replay path must not abandon unrelated datasets.
    for suffix, absent in (("bulk",["/v2/items?lang=en","/v2/skills?lang=en","/v2/colors?lang=en"]),
                           ("market",["/v2/commerce/prices"])):
        failed = dict(responses)
        for path in absent: del failed[path]
        replay_input.write_text(json.dumps(failed), encoding="utf-8")
        dest = root / ("unavailable-" + suffix)
        subprocess.run([str(tool.absolute()), "--replay", str(replay_input), str(dest)], check=True)
        cov = json.loads((dest / "manifest.json").read_text())["coverage"]
        assert cov["pets"]["complete"] and cov["traits"]["complete"]
        if suffix == "bulk":
            assert cov["items"] is None and cov["skills"] is None and cov["colors"] is None
            with sqlite3.connect(dest / "public.db") as db:
                assert db.execute("SELECT id FROM reference_skills").fetchall() == [(100,)]
        else:
            assert not cov["items"]["complete"] and cov["items"]["observed_ids"] == manifest["coverage"]["items"]["observed_ids"]
            with sqlite3.connect(dest / "public.db") as db:
                assert db.execute("SELECT count(*) FROM commerce_skin_items").fetchone() == (0,)
    partial_groups = list(records)
    partial_groups[-1] = dict(records[-1], category_ids=[1,2], categories=[{"id":2,"name":"Independent","achievements":[]}])
    group_dest = root / "partial-groups"
    build(tool, group_dest, lambda p: write(p, partial_groups))
    group_cov = json.loads((group_dest / "manifest.json").read_text())["coverage"]["achievement_groups"]
    assert not group_cov["complete"] and group_cov["observed_group_ids"] == ["group"] and group_cov["observed_category_ids"] == [2]
    with sqlite3.connect(group_dest / "public.db") as db:
        assert db.execute("SELECT category_id FROM achievement_group_categories").fetchall() == [(1,)]
        assert db.execute("SELECT count(*) FROM reference_freshness WHERE dataset='ach_groups'").fetchone() == (0,)
    # A later authoritative blank name replaces an earlier invocation name.
    overlap = root / "independent"
    later = dict(records[9], rows=[dict(reference_rows["skills"][0], name="")] + reference_rows["skills"][1:])
    build(tool, overlap, lambda p: write(p, records[:9] + [later] + records[10:]))
    assert json.loads((overlap / "manifest.json").read_text())["coverage"]["skills"]["ids"] == [100, 101, 102]
    with sqlite3.connect("file:" + str(overlap / "public.db") + "?mode=ro", uri=True) as db:
        assert db.execute("SELECT id FROM reference_skills ORDER BY id").fetchall() == [(100,), (101,), (102,)]
        assert db.execute("SELECT request_at FROM reference_record_watermarks WHERE dataset='skill_cache' AND id=100").fetchone() == (stamp+11,)
        assert db.execute("SELECT name FROM reference_skills WHERE id=100").fetchone() == ("",)
    for i, invalid in enumerate([records[:-1],
          [records[0], dict(records[1], rows=rows[:-1]), records[2]],
          [records[0], records[1], records[1], records[2]],
          [records[0], records[1], dict(records[2], index=ids[:-1])],
          records + [records[-1]],
          records[:-1] + [dict(records[-1], category_ids=[1,2])],
          records[:-1] + [dict(records[-1], groups=[{"id":"group","name":"Group","categories":[2]}])],
          records[:10] + [records[9]] + records[10:]]):
        target = root / ("invalid" + str(i))
        try:
            build(tool, target, lambda p: write(p, invalid))
        except subprocess.CalledProcessError:
            assert not target.exists()
        else:
            raise AssertionError("Invalid seed accepted")
    for i, invalid in enumerate([additional_records[:-1], additional_records + [additional_records[-1]], [dict(additional_records[0], rows={})] + additional_records[1:]]):
        target = root / ("invalid-additional" + str(i))
        try:
            build(tool, target, lambda p: write(p, records, invalid))
        except subprocess.CalledProcessError:
            assert not target.exists()
        else:
            raise AssertionError("Incomplete or duplicate additional catalog accepted")
    # Duplicate index/definition records collapse. Incomplete observations
    # retain the independent valid definition and do not establish readiness.
    partial_records = list(additional_records)
    mount = additional_records[1]
    partial_records[1] = dict(mount, index=[3, 3, 4, 5], rows=mount["rows"] + mount["rows"] +
                              [{"id": 4, "name": "Conflict A"}, {"id": 4, "name": "Conflict B"},
                               {"id": 5, "name": 42}])
    partial = root / "partial-additional"
    build(tool, partial, lambda p: write(p, records, partial_records))
    m = json.loads((partial / "manifest.json").read_text())["coverage"]["mount_skins"]
    assert m["ids"] == [3, 4, 5] and m["observed_ids"] == [3] and not m["complete"]
    with sqlite3.connect(partial / "public.db") as db:
        assert db.execute("SELECT id FROM public_additional_definitions WHERE dataset='mount_skins'").fetchall() == [("3",)]
        assert db.execute("SELECT complete FROM public_additional_snapshots WHERE dataset='mount_skins'").fetchone() == (0,)
    unavailable = root / "unavailable-additional"
    skipped = list(additional_records)
    skipped[0] = {"kind": "mount_types", "unavailable": True}
    build(tool, unavailable, lambda p: write(p, records, skipped))
    assert json.loads((unavailable / "manifest.json").read_text())["coverage"]["mount_types"] is None
    with sqlite3.connect(unavailable / "public.db") as db:
        assert db.execute("SELECT count(*) FROM public_additional_snapshots WHERE dataset='mount_types'").fetchone() == (0,)
    partial_base = root / "partial-base"
    incomplete = list(records)
    incomplete[1] = dict(records[1], rows=rows[:-1] + [rows[0]])
    incomplete[9] = dict(records[9], rows=reference_rows["skills"][:-1])
    incomplete[21] = dict(records[21], rows=[dict(reference_rows["colors"][0], base_rgb=[1, 2, 999])] + reference_rows["colors"][1:])
    build(tool, partial_base, lambda p: write(p, incomplete))
    partial_coverage = json.loads((partial_base / "manifest.json").read_text())["coverage"]
    for key, absent in (("items", 7), ("skills", 102), ("colors", 0)):
        assert not partial_coverage[key]["complete"] and absent not in partial_coverage[key]["observed_ids"]
    with sqlite3.connect(partial_base / "public.db") as db:
        assert db.execute("SELECT count(*) FROM reference_items").fetchone() == (6,)
        assert db.execute("SELECT count(*) FROM reference_freshness WHERE dataset IN ('public_item_discovery','public_upgrades','commerce_item_map','public_dyes')").fetchone() == (0,)
    partial_small = root / "partial-small"
    small = list(records)
    small[3] = dict(records[3], index=[1,1,2], rows=records[3]["rows"]*2+[{"id":2,"name":None}])
    small[4] = dict(records[4], skills=[])
    small[5] = dict(records[5], rows=records[5]["rows"][:-1])
    small[6] = dict(records[6], rows=[{"id":1,"order":1},records[6]["rows"][1]])
    small[7] = {"kind":"vault","unavailable":True}
    build(tool, partial_small, lambda p: write(p, small))
    coverage = json.loads((partial_small / "manifest.json").read_text())["coverage"]
    assert coverage["pets"]["observed_ids"] == [1] and not coverage["pets"]["complete"]
    assert coverage["legends"]["observed_ids"] == [] and not coverage["legends"]["complete"]
    assert len(coverage["professions"]["observed_ids"]) == 8 and not coverage["professions"]["complete"]
    assert coverage["currencies"]["observed_ids"] == [2] and not coverage["currencies"]["complete"]
    assert coverage["vault"] is None
    # Recompute checksum for hostile fixtures: integrity alone is not trust.
    for i, sql in enumerate([
        "DELETE FROM public_additional_values WHERE dataset='mount_types' AND field='skills' AND ordinal=1",
        "UPDATE public_additional_snapshots SET observed_us=1 WHERE dataset='minis'",
        "UPDATE public_additional_values SET kind='number',number_value=1 WHERE dataset='novelties' AND field='unlock_item' AND ordinal=-1",
        "DELETE FROM public_additional_values WHERE dataset='titles' AND field='achievements' AND ordinal=0",
        "UPDATE public_additional_values SET kind='number',number_value=1,text_value=NULL WHERE dataset='mailcarriers' AND field='flags' AND ordinal=0",
        "DELETE FROM public_additional_values WHERE dataset='emotes' AND id='dance' AND field='commands' AND ordinal=0",
        "DELETE FROM public_additional_definitions WHERE dataset='home_nodes' AND id='node-b'",
        "INSERT INTO public_additional_values VALUES('dailycrafting','recipe-cooldown','name',-1,'text',NULL,'fake',0)",
        "DELETE FROM public_additional_values WHERE dataset='masteries' AND field='levels.name' AND ordinal=0",
        "DELETE FROM public_additional_values WHERE dataset='recipes' AND field='ingredients.type' AND ordinal=1",
        "UPDATE public_additional_values SET ordinal=3 WHERE dataset='recipes' AND field='ingredients.count' AND ordinal=1",
        "UPDATE public_additional_values SET kind='null' WHERE dataset='recipes' AND field='ingredients' AND ordinal=0",
        "UPDATE public_additional_values SET field='mount' WHERE dataset='gliders' AND field='description'",
        "CREATE TABLE hidden_private(id INTEGER PRIMARY KEY)",
        "CREATE TRIGGER injected AFTER INSERT ON native_currencies BEGIN SELECT 1; END",
        "INSERT INTO wiki_currency_failures VALUES('local',1)",
        "INSERT INTO public_catalog_failures VALUES('public_item_discovery',1700000000000000,3,42)",
        "INSERT INTO public_reference_failures VALUES('items',42,1700000000000000)",
        "INSERT INTO reference_freshness VALUES('unknown_key',1700000000)",
        "INSERT INTO reference_freshness VALUES('seed_complete_skills',1700000000)",
        "INSERT INTO reference_freshness VALUES('public_seed_failure_retrieval',1700000000)",
        "DELETE FROM reference_record_watermarks WHERE dataset='skill_cache' AND id=101",
        "UPDATE reference_record_watermarks SET request_at=1 WHERE dataset='native_currencies'",
        "UPDATE native_item_flags SET account_bound=2 WHERE item_id=1",
        "UPDATE native_item_flags SET account_bound=1 WHERE item_id=1",
        "UPDATE reference_items SET details='[]' WHERE id=7",
        "UPDATE reference_items SET optional_metadata='[]' WHERE id=6",
        "UPDATE reference_items SET optional_metadata=json_set(optional_metadata,'$.unknown',1) WHERE id=6",
        "UPDATE reference_items SET optional_metadata=NULL WHERE id=1",
        "UPDATE reference_items SET default_skin=-1 WHERE id=6",
        "UPDATE public_upgrade_items SET kind='Sigil' WHERE id=1",
        "INSERT INTO public_upgrade_items VALUES(6,'Rune')",
        "DELETE FROM commerce_item_name_ids WHERE item_id=6",
        "INSERT INTO commerce_item_name_ids VALUES(1)",
        "UPDATE commerce_skin_items SET ordinal=3 WHERE ordinal=1",
        "UPDATE commerce_vendor_prices SET copper=2147483648",
        "UPDATE public_pet_skills SET ordinal=1 WHERE pet_id=1",
        "UPDATE public_pets SET skills_known=0 WHERE id=1",
        "INSERT INTO public_legend_utilities VALUES(1,2,100)",
        "UPDATE public_legends SET utilities_known=0 WHERE code=1; INSERT INTO public_legend_utilities VALUES(1,0,100)",
        "UPDATE reference_skills SET facts='{}' WHERE id=100",
        "UPDATE reference_traits SET facts='[1]' WHERE id=1",
        "UPDATE reference_skills SET optional_metadata='{\"unknown\":1}' WHERE id=100",
        "UPDATE reference_traits SET optional_metadata='{\"specialization\":-1}' WHERE id=1",
        "UPDATE reference_skills_professions SET ordinal=2 WHERE id=100",
        "UPDATE reference_specializations_minor_traits SET value=-1 WHERE id=1",
        "UPDATE reference_specializations_minor_traits SET ordinal=1 WHERE id=1",
        "UPDATE reference_dyes SET base_r=256 WHERE id=0",
        "UPDATE reference_dye_materials SET brightness=1000000001 WHERE id=0",
        "UPDATE public_profession_specs SET ordinal=1 WHERE profession='Guardian'",
        "UPDATE public_profession_training_steps SET ordinal=2 WHERE profession='Guardian'",
        "UPDATE skins SET type='' WHERE id=42",
        "UPDATE skin_dye_slots SET ordinal=3 WHERE skin_id=42 AND field='default_dyes' AND ordinal=1",
        "DELETE FROM skin_dye_layouts WHERE skin_id=42 AND field='default_dyes'",
        "UPDATE achievement_tiers SET ordinal=3 WHERE id=1 AND ordinal=1",
        "UPDATE achievement_tiers SET required_count=2 WHERE id=1 AND ordinal=0; UPDATE achievement_tiers SET required_count=1 WHERE id=1 AND ordinal=1",
        "DELETE FROM achievement_definitions WHERE id=2",
        "UPDATE achievement_groups SET ordinal=1 WHERE id='group'",
        "INSERT INTO achievement_group_categories VALUES('group',1,1)",
        "INSERT INTO achievement_category_members VALUES(1,1,1)",
        "UPDATE achievement_category_members SET ordinal=2 WHERE category_id=1",
        "UPDATE reference_dyes SET name='bad' WHERE id=0; DELETE FROM reference_dyes WHERE id=1",
        "PRAGMA application_id=1",
        "PRAGMA ignore_check_constraints=ON; UPDATE reference_items SET partial_name_us=1700000000000000 WHERE id=1",
    ]):
        target = root / ("hostile" + str(i))
        shutil.copytree(output, target)
        with sqlite3.connect(target / "public.db") as db:
            db.executescript(sql)
        m = dict(manifest)
        m["bytes"] = (target / "public.db").stat().st_size
        m["sha256"] = hashlib.sha256((target / "public.db").read_bytes()).hexdigest()
        (target / "manifest.json").write_text(json.dumps(m), encoding="utf-8")
        try:
            verify_candidate(tool, target)
        except subprocess.CalledProcessError:
            pass
        else:
            raise AssertionError("Hostile candidate accepted: " + sql)
    # Stage from explicit paths before invoking any consumer. Preserve the
    # original files and clean the private stage on success or rejection.
    staging = root / "private-stage"
    staging.mkdir()
    source_db = output / "public.db"
    source_manifest = output / "manifest.json"
    original_hash = hashlib.sha256(source_db.read_bytes()).hexdigest()
    original_manifest = source_manifest.read_bytes()
    def stage(mode, db_path=source_db, manifest_path=source_manifest):
        return subprocess.run([str(tool.absolute()), mode, str(db_path), str(manifest_path), str(staging)], capture_output=True)
    good_stage = stage("--stage-verify")
    assert good_stage.returncode == 0 and b"Verified stage admitted" in good_stage.stdout
    assert not list(staging.iterdir())
    bad_stage = stage("--stage-verify", root / "hostile0" / "public.db", root / "hostile0" / "manifest.json")
    assert bad_stage.returncode != 0 and b"Verified stage admitted" not in bad_stage.stdout
    assert not list(staging.iterdir())
    stopped_stage = stage("--stage-cancel")
    assert stopped_stage.returncode != 0 and b"Verified stage admitted" not in stopped_stage.stdout
    assert not list(staging.iterdir())
    assert hashlib.sha256(source_db.read_bytes()).hexdigest() == original_hash
    assert source_manifest.read_bytes() == original_manifest
    bootstrapped = stage("--bootstrap-selftest")
    if bootstrapped.returncode != 0:
        raise AssertionError(bootstrapped.stderr.decode(errors="replace"))
    assert not list(staging.iterdir())
    base_merged = stage("--merge-base-selftest")
    if base_merged.returncode != 0:
        raise AssertionError(base_merged.stderr.decode(errors="replace"))
    assert not list(staging.iterdir())
    merged = stage("--merge-additional-selftest")
    if merged.returncode != 0:
        raise AssertionError(merged.stderr.decode(errors="replace"))
    assert not list(staging.iterdir())
    assert hashlib.sha256(source_db.read_bytes()).hexdigest() == original_hash
    # Check the native verifier with independently calculated digests.
    subprocess.run([str(tool.absolute()), "--checksum-selftest"], check=True)
    trusted = hashlib.sha256((output / "manifest.json").read_bytes()).hexdigest()
    subprocess.run([str(tool.absolute()), "--verify", str(output / "public.db"), str(output / "manifest.json"), trusted], check=True)
    for invalid_trust in ["0"*64, ""]:
        bad = subprocess.run([str(tool.absolute()), "--verify", str(output / "public.db"), str(output / "manifest.json"), invalid_trust], capture_output=True)
        assert bad.returncode != 0
    target = root / "bad-checksum"
    shutil.copytree(output, target)
    m = dict(manifest, sha256="0"*64)
    (target / "manifest.json").write_text(json.dumps(m), encoding="utf-8")
    try:
        verify_candidate(tool, target)
    except subprocess.CalledProcessError:
        pass
    else:
        raise AssertionError("Bad checksum accepted")
    bad = subprocess.run([str(tool.absolute()), "--verify", str(target / "public.db"), str(target / "manifest.json")], capture_output=True)
    assert bad.returncode != 0 and b"checksum mismatch" in bad.stderr
    try:
        build(tool, output, lambda p: write(p, records))
    except subprocess.CalledProcessError:
        assert (output / "public.db").exists()
    else:
        raise AssertionError("Existing seed replaced")
