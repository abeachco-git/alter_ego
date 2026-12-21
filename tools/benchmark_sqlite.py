#!/usr/bin/env python3
"""Disposable, reproducible SQL workload over the real Alter Ego schemas.

Uses Python's SQLite runtime, not the DLL's vendored library or C++ codecs.
Never opens a user's existing database. Timings are environment-specific.
"""
import argparse
import json
import platform
import re
import sqlite3
import statistics
import tempfile
import threading
import time
from contextlib import closing
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PUBLIC_IDENTITIES = ROOT / "src/PublicDatabaseIdentity.h"


def rev1_constant(name, header=ROOT / "src/StoragePaths.h"):
    source = header.read_text(encoding="utf-8")
    match = re.search(r"\b" + re.escape(name) + r"\s*=\s*(0x[0-9a-fA-F]+|\d+)\s*;", source)
    if not match:
        raise RuntimeError(f"Missing Storage Rev 1 constant: {name}")
    return int(match[1], 0)


def public_database(owner):
    source = PUBLIC_IDENTITIES.read_text(encoding="utf-8")
    pattern = r'\bPublicDatabaseIdentity\s+' + re.escape(owner) + r'\s*\{\s*(0x[0-9a-fA-F]+|\d+)\s*,SchemaVersion,\s*"([a-z_]+\.db)"'
    match = re.search(pattern, source)
    if not match:
        raise RuntimeError(f"Missing Storage Rev 1 public owner: {owner}")
    return int(match[1], 0), match[2]


def schema(path):
    source = (ROOT / path).read_text(encoding="utf-8")
    blocks = re.findall(r'R"SQL\((.*?)\)SQL"', source, re.S)
    version = rev1_constant("SchemaVersion", PUBLIC_IDENTITIES)
    if version != 1 or len(blocks) != 1:
        raise RuntimeError(f"Rev 1 schema layout changed: {path}")
    return version, blocks

def connect(path, synchronous):
    db = sqlite3.connect(path, timeout=1.5, isolation_level=None)
    db.execute("PRAGMA foreign_keys=ON")
    db.execute("PRAGMA trusted_schema=OFF")
    db.execute("PRAGMA synchronous=" + synchronous)
    return db


def initialize(path, mode, sync, source, application_id):
    version, migrations = schema(source)
    with closing(connect(path, sync)) as db:
        assert db.execute("PRAGMA journal_mode=" + mode).fetchone()[0] == mode.lower()
        for sql in migrations:
            db.executescript("BEGIN IMMEDIATE;\n" + sql + "\nCOMMIT;")
        db.execute(f"PRAGMA application_id={application_id}")
        db.execute(f"PRAGMA user_version={version}")


def migrate_private(db):
    # Keep the original Rev 1 extraction and validation intact. Apply the
    # explicit runtime revision to the populated disposable predecessor.
    version = rev1_constant("AccountCacheSchemaVersion")
    source = (ROOT / "src/AccountCacheRevision2.cpp").read_text(encoding="utf-8")
    blocks = re.findall(r'R"SQL\((.*?)\)SQL"', source, re.S)
    if version != 26 or len(blocks) != 3:
        raise RuntimeError("Unrecognized private cache migration")
    # Revision 18 is declared before the revision 2 data backfill in the
    # C++ translation unit; source order is not migration order.
    wallet_schema, achievement_projection, wallet_backfill = blocks
    if ("CREATE TABLE native_wallet_api_observations" not in wallet_schema
            or "INSERT INTO native_wallet_api_observations" not in wallet_backfill
            or "ALTER TABLE achievement_snapshots ADD COLUMN observed_us" not in achievement_projection
            or "ALTER TABLE achievement_progress ADD COLUMN source_fields" not in achievement_projection):
        raise RuntimeError("Unrecognized private migration block order")
    revision3 = (ROOT / "src/AccountCacheRevision3.h").read_text(encoding="utf-8")
    extra = re.findall(r'R"SQL\((.*?)\)SQL"', revision3, re.S)
    if len(extra) != 1:
        raise RuntimeError("Unrecognized private configuration revision")
    revision4 = (ROOT / "src/AccountCacheRevision4.h").read_text(encoding="utf-8")
    storage = re.findall(r'R"SQL\((.*?)\)SQL"', revision4, re.S)
    if len(storage) != 1:
        raise RuntimeError("Unrecognized private storage revision")
    revision5 = (ROOT / "src/AccountCacheRevision5.h").read_text(encoding="utf-8")
    materials = re.findall(r'R"SQL\((.*?)\)SQL"', revision5, re.S)
    if len(materials) != 1:
        raise RuntimeError("Unrecognized private materials revision")
    revision6 = (ROOT / "src/AccountCacheRevision6.h").read_text(encoding="utf-8")
    coverage = re.findall(r'R"SQL\((.*?)\)SQL"', revision6, re.S)
    if len(coverage) != 1:
        raise RuntimeError("Unrecognized private storage coverage revision")
    revision7 = (ROOT / "src/AccountCacheRevision7.h").read_text(encoding="utf-8")
    optional_quantity = re.findall(r'R"SQL\((.*?)\)SQL"', revision7, re.S)
    if len(optional_quantity) != 1:
        raise RuntimeError("Unrecognized private optional quantity revision")
    revision8 = (ROOT / "src/AccountCacheRevision8.h").read_text(encoding="utf-8")
    empty_configuration = re.findall(r'R"SQL\((.*?)\)SQL"', revision8, re.S)
    if len(empty_configuration) != 1:
        raise RuntimeError("Unrecognized private empty configuration revision")
    revision9 = (ROOT / "src/AccountCacheRevision9.h").read_text(encoding="utf-8")
    skin_configuration = re.findall(r'R"SQL\((.*?)\)SQL"', revision9, re.S)
    if len(skin_configuration) != 1:
        raise RuntimeError("Unrecognized private skin configuration revision")
    revision10 = (ROOT / "src/AccountCacheRevision10.h").read_text(encoding="utf-8")
    quantity_evidence = re.findall(r'R"SQL\((.*?)\)SQL"', revision10, re.S)
    if len(quantity_evidence) != 1:
        raise RuntimeError("Unrecognized private quantity evidence revision")
    revision11 = (ROOT / "src/AccountCacheRevision11.h").read_text(encoding="utf-8")
    build_evidence = re.findall(r'R"SQL\((.*?)\)SQL"', revision11, re.S)
    if len(build_evidence) != 1:
        raise RuntimeError("Unrecognized private build evidence revision")
    revision12 = (ROOT / "src/AccountCacheRevision12.h").read_text(encoding="utf-8")
    dye_evidence = re.findall(r'R"SQL\((.*?)\)SQL"', revision12, re.S)
    if len(dye_evidence) != 1:
        raise RuntimeError("Unrecognized private dye evidence revision")
    revision13 = (ROOT / "src/AccountCacheRevision13.h").read_text(encoding="utf-8")
    socket_evidence = re.findall(r'R"SQL\((.*?)\)SQL"', revision13, re.S)
    if len(socket_evidence) != 1:
        raise RuntimeError("Unrecognized private socket evidence revision")
    revision14 = (ROOT / "src/AccountCacheRevision14.h").read_text(encoding="utf-8")
    sparse_build = re.findall(r'R"SQL\((.*?)\)SQL"', revision14, re.S)
    if len(sparse_build) != 1:
        raise RuntimeError("Unrecognized sparse build evidence revision")
    revision15 = (ROOT / "src/AccountCacheRevision15.h").read_text(encoding="utf-8")
    empty_build = re.findall(r'R"SQL\((.*?)\)SQL"', revision15, re.S)
    if len(empty_build) != 1:
        raise RuntimeError("Unrecognized explicit-empty build evidence revision")
    revision16 = (ROOT / "src/AccountCacheRevision16.h").read_text(encoding="utf-8")
    wallet_fallback = re.findall(r'R"SQL\((.*?)\)SQL"', revision16, re.S)
    if len(wallet_fallback) != 1:
        raise RuntimeError("Unrecognized wallet fallback revision")
    revision17 = (ROOT / "src/AccountCacheRevision17.h").read_text(encoding="utf-8")
    independent_build = re.findall(r'R"SQL\((.*?)\)SQL"', revision17, re.S)
    if len(independent_build) != 1:
        raise RuntimeError("Unrecognized independent build evidence revision")
    revision19 = (ROOT / "src/AccountCacheRevision19.h").read_text(encoding="utf-8")
    storage_binding = re.findall(r'R"SQL\((.*?)\)SQL"', revision19, re.S)
    if len(storage_binding) != 1 or "CREATE TABLE private_live_storage_binding" not in storage_binding[0]:
        raise RuntimeError("Unrecognized private storage binding revision")
    revision20 = (ROOT / "src/AccountCacheRevision20.h").read_text(encoding="utf-8")
    equipment_binding = re.findall(r'R"SQL\((.*?)\)SQL"', revision20, re.S)
    if len(equipment_binding) != 1 or "CREATE TABLE private_live_equipment_binding" not in equipment_binding[0]:
        raise RuntimeError("Unrecognized private equipment binding revision")
    revision21 = (ROOT / "src/AccountCacheRevision21.h").read_text(encoding="utf-8")
    extended_configuration = re.findall(r'R"SQL\((.*?)\)SQL"', revision21, re.S)
    if len(extended_configuration) != 1 or "kind BETWEEN 1 AND 24" not in extended_configuration[0]:
        raise RuntimeError("Unrecognized extended configuration revision")
    revision22 = (ROOT / "src/AccountCacheRevision22.h").read_text(encoding="utf-8")
    empty_stat = re.findall(r'R"SQL\((.*?)\)SQL"', revision22, re.S)
    if len(empty_stat) != 1 or "kind=8 AND tab>0 AND position BETWEEN 1 AND 20 AND dependency>0 AND value_count<=1" not in empty_stat[0]:
        raise RuntimeError("Unrecognized empty stat revision")
    revision23 = (ROOT / "src/AccountCacheRevision23.h").read_text(encoding="utf-8")
    anonymous_traits = re.findall(r'R"SQL\((.*?)\)SQL"', revision23, re.S)
    if len(anonymous_traits) != 1 or "private_live_configuration_values_v22" not in anonymous_traits[0]:
        raise RuntimeError("Unrecognized anonymous trait revision")
    revision24 = (ROOT / "src/AccountCacheRevision24.h").read_text(encoding="utf-8")
    armory_ownership = re.findall(r'R"SQL\((.*?)\)SQL"', revision24, re.S)
    if (len(armory_ownership) != 1 or "CREATE TABLE private_live_armory_extent" not in armory_ownership[0]
            or "CREATE TABLE private_live_armory_members" not in armory_ownership[0]):
        raise RuntimeError("Unrecognized private Armory ownership revision")
    revision25 = (ROOT / "src/AccountCacheRevision25.h").read_text(encoding="utf-8")
    known_zero = re.findall(r'R"SQL\((.*?)\)SQL"', revision25, re.S)
    if len(known_zero) != 1 or "ADD COLUMN quantity_zero" not in known_zero[0]:
        raise RuntimeError("Unrecognized known-zero storage revision")
    revision26 = (ROOT / "src/AccountCacheRevision26.h").read_text(encoding="utf-8")
    wallet_coverage = re.findall(r'R"SQL\((.*?)\)SQL"', revision26, re.S)
    if len(wallet_coverage) != 1 or "CREATE TABLE native_wallet_live_coverage" not in wallet_coverage[0]:
        raise RuntimeError("Unrecognized complete wallet revision")
    assert db.execute("PRAGMA user_version").fetchone() == (1,)
    assert db.execute("PRAGMA application_id").fetchone() == (rev1_constant("AccountCacheApplicationId"),)
    prior = db.execute("SELECT * FROM native_wallet ORDER BY account,currency_id").fetchall()
    prior_snapshots = db.execute("SELECT account,fetched_at FROM achievement_snapshots ORDER BY account").fetchall()
    prior_progress = db.execute("SELECT * FROM achievement_progress ORDER BY account,id").fetchall()
    prior_bits = db.execute("SELECT * FROM achievement_completed_bits ORDER BY account,achievement_id,bit").fetchall()
    db.executescript("BEGIN IMMEDIATE;\n" + "\n".join((wallet_schema, wallet_backfill)) + "\nPRAGMA user_version=2;\n" + extra[0] + "\nPRAGMA user_version=3;\n" + storage[0] + "\nPRAGMA user_version=4;\n" + materials[0] + "\nPRAGMA user_version=5;\n" + coverage[0] + "\nPRAGMA user_version=6;\n" + optional_quantity[0] + "\nPRAGMA user_version=7;\n" + empty_configuration[0] + "\nPRAGMA user_version=8;\n" + skin_configuration[0] + "\nPRAGMA user_version=9;\n" + quantity_evidence[0] + "\nPRAGMA user_version=10;\n" + build_evidence[0] + "\nPRAGMA user_version=11;\n" + dye_evidence[0] + "\nPRAGMA user_version=12;\n" + socket_evidence[0] + "\nPRAGMA user_version=13;\n" + sparse_build[0] + "\nPRAGMA user_version=14;\n" + empty_build[0] + "\nPRAGMA user_version=15;\n" + wallet_fallback[0] + "\nPRAGMA user_version=16;\n" + independent_build[0] + "\nPRAGMA user_version=17;\n" + achievement_projection + "\nPRAGMA user_version=18;\n" + storage_binding[0] + "\nPRAGMA user_version=19;\n" + equipment_binding[0] + "\nPRAGMA user_version=20;\n" + extended_configuration[0] + "\nPRAGMA user_version=21;\n" + empty_stat[0] + "\nPRAGMA user_version=22;\n" + anonymous_traits[0] + "\nPRAGMA user_version=23;\n" + armory_ownership[0] + "\nPRAGMA user_version=24;\n" + known_zero[0] + "\nPRAGMA user_version=25;\n" + wallet_coverage[0] + f"\nPRAGMA user_version={version};\nCOMMIT;")
    assert db.execute("SELECT count(*) FROM private_live_configuration_values").fetchone() == (0,)
    assert db.execute("SELECT count(*) FROM private_live_storage_values").fetchone() == (0,)
    assert db.execute("SELECT count(*) FROM private_live_material_values").fetchone() == (0,)
    assert db.execute("SELECT count(*) FROM private_live_storage_coverage").fetchone() == (0,)
    assert db.execute("SELECT count(*) FROM private_live_storage_binding").fetchone() == (0,)
    assert db.execute("SELECT count(*) FROM private_live_equipment_binding").fetchone() == (0,)
    assert db.execute("SELECT * FROM native_wallet ORDER BY account,currency_id").fetchall() == prior
    assert db.execute("SELECT count(*) FROM native_wallet_provenance WHERE source='api-legacy'").fetchone() == (len(prior),)
    assert db.execute("SELECT count(*) FROM native_wallet_api_observations").fetchone() == (2,)
    assert db.execute("SELECT count(*) FROM native_wallet_api_fallback").fetchone() == (0,)
    assert db.execute("SELECT count(*) FROM native_wallet_live_coverage").fetchone() == (0,)
    assert db.execute("PRAGMA user_version").fetchone() == (version,)
    assert db.execute("SELECT account,fetched_at,observed_us FROM achievement_snapshots ORDER BY account").fetchall() == [row + (None,) for row in prior_snapshots]
    assert db.execute("SELECT * FROM achievement_progress ORDER BY account,id").fetchall() == [row + (None,) for row in prior_progress]
    assert db.execute("SELECT * FROM achievement_completed_bits ORDER BY account,achievement_id,bit").fetchall() == prior_bits
    assert not db.execute("PRAGMA foreign_key_check").fetchall()
    # Exercise the new schema with an independently identified positive trait
    # and an unknown parent. Roll back so benchmark workloads remain unchanged.
    db.execute("SAVEPOINT revision23_fixture")
    db.execute("INSERT INTO cache_character_identity_state VALUES(?,1)", ("Revision23.1001",))
    db.execute("INSERT INTO cache_character_bindings VALUES(?,?,1,?,?,?,1)",
               ("Revision23.1001", "Hero", "2021-02-03T04:05:06Z", "Warrior", "Human"))
    db.execute("INSERT INTO private_live_configuration_values VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)",
               ("Revision23.1001", "Hero", 1, 1, 16, 2, 0, 0, 100, 4, 0, 0, 23, 0, 90, 100, 0))
    assert db.execute("SELECT value1,value3,trait1_us,trait2_us FROM private_live_configuration_values WHERE account=? AND kind=16",
                      ("Revision23.1001",)).fetchone() == (0, 23, 90, 100)
    assert not db.execute("PRAGMA foreign_key_check").fetchall()
    db.execute("ROLLBACK TO revision23_fixture")
    db.execute("RELEASE revision23_fixture")
    # The new account ownership schema keeps zero separate from unknown and
    # preserves quantities independent of membership. Roll back test records.
    assert db.execute("SELECT count(*) FROM private_live_armory_extent").fetchone() == (0,)
    assert db.execute("SELECT count(*) FROM private_live_armory_members").fetchone() == (0,)
    db.execute("SAVEPOINT revision24_fixture")
    db.execute("INSERT INTO private_live_armory_extent VALUES(?,?,?)", ("Revision24.1001", 100, 100))
    db.executemany("INSERT INTO private_live_armory_members VALUES(?,?,?,?,?)",
                   (("Revision24.1001", 1, 100, 0, 100),
                    ("Revision24.1001", 2, 100, None, 0),
                    ("Revision24.1001", 3, 100, 7, 100)))
    assert db.execute("SELECT item_id,quantity,quantity_us FROM private_live_armory_members ORDER BY item_id").fetchall() == [
        (1, 0, 100), (2, None, 0), (3, 7, 100)]
    assert not db.execute("PRAGMA foreign_key_check").fetchall()
    db.execute("ROLLBACK TO revision24_fixture")
    db.execute("RELEASE revision24_fixture")


def seed(cache, public, market, library, mode, sync, scale, durable_sync):
    initialize(cache, mode, sync, "src/AccountCacheSchema.cpp", rev1_constant("AccountCacheApplicationId"))
    initialize(public, mode, sync, "src/PublicCacheSchema.cpp", public_database("ArenaNet")[0])
    initialize(market, mode, sync, "src/MarketStore.cpp", rev1_constant("MarketApplicationId"))
    initialize(library, mode, durable_sync, "src/NativeLibrarySchema.cpp", rev1_constant("LibraryApplicationId"))
    with closing(connect(cache, sync)) as db:
        db.execute("BEGIN IMMEDIATE")
        for account in ("Fixture.1001", "Fixture.1002"):
            db.execute("INSERT INTO achievement_snapshots VALUES(?,1)", (account,))
            db.executemany("INSERT INTO achievement_progress VALUES(?,?,?,?,?,?,?)",
                           ((account, i, i % 10, 10, 0, 0, 1) for i in range(1, 8000*scale+1)))
            db.executemany("INSERT INTO achievement_completed_bits VALUES(?,?,?)",
                           ((account, i, b) for i in range(1, 8000*scale+1, 4) for b in range(3)))
            for n in range(20*scale):
                row = db.execute("INSERT INTO character_rows(account_name,name,profession,level,data_refreshed) "
                                 "VALUES(?,?,?,80,1)", (account, f"Hero {n}", "Necromancer")).lastrowid
                db.executemany("INSERT INTO character_equipment(character_id,ordinal,item_id,slot,tab) "
                               "VALUES(?,?,?,?,?)", ((row, j, 10000+j, f"Slot{j%20}", j//20+1)
                                                     for j in range(40)))
        db.execute("INSERT INTO character_snapshot VALUES(1,1)")
        for account in ("Fixture.1001", "Fixture.1002"):
            db.execute("INSERT INTO native_inventory_scopes VALUES(?,'Bank','','Ready',1,1)", (account,))
            db.executemany("INSERT INTO native_inventory_slots VALUES(?,'Bank','',?,?,1,0,'',0,0)",
                           ((account,str(n),10000+n) for n in range(500*scale)))
            for n in range(20*scale):
                hero = f"Hero {n}"
                db.execute("INSERT INTO native_inventory_scopes VALUES(?,'Bags',?,'Ready',1,1)", (account,hero))
                db.executemany("INSERT INTO native_character_bags(account,character,position,item_id,capacity) VALUES(?,?,?,?,?)",
                               ((account,hero,j,10000+j if j<5 else None,20 if j<5 else None) for j in range(6)))
            db.execute("INSERT INTO native_inventory_scopes VALUES(?,'Wallet','','Ready',1,1)", (account,))
            db.executemany("INSERT INTO native_wallet VALUES(?,?,?)", ((account,n,n*100) for n in range(1,51)))
        db.execute("COMMIT")
        private_migration_ms = elapsed(lambda: migrate_private(db))
    with closing(connect(public, sync)) as db:
        db.execute("BEGIN IMMEDIATE")
        db.executemany("INSERT INTO reference_items(id,name,complete,verified_at) VALUES(?,?,1,1)",
                       ((10000+n,f"Item {n}") for n in range(1000*scale)))
        db.executemany("INSERT INTO native_item_flags VALUES(?,0,0,0)", ((10000+n,) for n in range(1000*scale)))
        db.executemany("INSERT INTO native_currencies VALUES(?,?,'',?,'',1)", ((n,f"Currency {n}",n) for n in range(1,51)))
        db.execute("COMMIT")
    with closing(connect(market, sync)) as db:
        db.execute("BEGIN IMMEDIATE")
        db.executemany("INSERT INTO commerce_latest_prices VALUES(?,1,10,20,1,1,1)", ((10000+n,) for n in range(500*scale)))
        db.execute("COMMIT")
    with closing(connect(library, durable_sync)) as db:
        db.execute("BEGIN IMMEDIATE")
        # Shared membership fixtures model linked and independent Loadouts.
        gear_kinds = ("weapons", "armor", "trinkets", "runes", "sigils", "infusions", "relic")
        db.execute("INSERT INTO components(kind,id,name,ordinal,fingerprint) VALUES('skills','skills-0','Skills',0,'skills-0')")
        db.execute("INSERT INTO component_payloads(kind,component_id,flags,profession,skills_elite_id,extension_json) VALUES('skills','skills-0',0,'Necromancer',0,'{}')")
        for kind in gear_kinds:
            db.execute("INSERT INTO components(kind,id,name,ordinal,fingerprint) VALUES(?,?,?,0,?)", (kind,kind+"-0",kind,kind+"-0"))
            db.execute("INSERT INTO component_payloads(kind,component_id,flags,extension_json) VALUES(?,?,0,'{}')", (kind,kind+"-0"))
        db.execute("INSERT INTO equipment_sets VALUES('set-0','Fixture set',0)")
        db.executemany("INSERT INTO equipment_set_components VALUES('set-0',?,?)", ((kind,kind+"-0") for kind in gear_kinds if kind != "relic"))
        for n in range(250*scale):
            ident = f"component-{n}"
            loadout = f"loadout-{n}"
            db.execute("INSERT INTO components(kind,id,name,ordinal,fingerprint) VALUES('base_build',?,?,?,?)", (ident, ident, n, ident))
            db.execute("INSERT INTO component_payloads(kind,component_id,flags,profession,extension_json) "
                       "VALUES('base_build',?,0,'Necromancer','{}')", (ident,))
            linked = n % 2 == 0
            db.execute("INSERT INTO loadouts(id,ordinal,modes_present,name,extension_json,equipment_set_id) VALUES(?,?,0,?,'{}',?)",
                       (loadout,n,loadout,"set-0" if linked else None))
            db.execute("INSERT INTO loadout_source_identity VALUES(?,?,?,?,?,?)",
                       (loadout, "Fixture.1001", f"Hero {n % 20}", "2020-01-01T00:00:00Z", "Necromancer", "Human"))
            db.execute("INSERT INTO loadout_components VALUES(?,'base_build',?)", (loadout,ident))
            db.execute("INSERT INTO loadout_components VALUES(?,'skills','skills-0')", (loadout,))
            db.executemany("INSERT INTO loadout_components VALUES(?,?,?)", ((loadout,kind,kind+"-0") for kind in gear_kinds if not linked or kind == "relic"))
        db.execute("COMMIT")
    return private_migration_ms


def elapsed(action):
    start = time.perf_counter_ns()
    action()
    return (time.perf_counter_ns() - start) / 1e6


def stats(samples):
    ordered = sorted(samples)
    return {"median_ms": round(statistics.median(ordered), 3),
            "p95_ms": round(ordered[(95*len(ordered)+99)//100-1], 3),
            "samples": len(ordered)}


def sizes(path):
    def size(suffix):
        p = Path(str(path)+suffix)
        return p.stat().st_size if p.exists() else 0
    return {"db": size(""), "wal": size("-wal"), "shm": size("-shm"), "journal": size("-journal")}


def exercise(directory, mode, sync, scale, repeats, durable_sync=None):
    durable_sync = durable_sync or sync
    cache, public, market, library = (directory/name for name in ("private.db",public_database("ArenaNet")[1],"market.db","library.db"))
    directory.mkdir()
    private_migration_ms = seed(cache, public, market, library, mode, sync, scale, durable_sync)

    def startup():
        with closing(connect(cache, sync)) as c, closing(connect(library, durable_sync)) as l:
            # Bulk projection cost includes SQLite-to-Python conversion.
            c.execute("SELECT * FROM character_rows ORDER BY character_id").fetchall()
            c.execute("SELECT * FROM character_equipment ORDER BY character_id,ordinal").fetchall()
            l.execute("SELECT * FROM components ORDER BY kind,ordinal").fetchall()
            l.execute("SELECT * FROM component_payloads").fetchall()
            l.execute("SELECT * FROM loadouts ORDER BY ordinal").fetchall()
            l.execute("SELECT * FROM loadout_components").fetchall()
            l.execute("SELECT * FROM loadout_source_identity").fetchall()
            l.execute("SELECT * FROM fashion_character_identity").fetchall()
            l.execute("SELECT * FROM equipment_sets ORDER BY ordinal").fetchall()
            l.execute("SELECT * FROM equipment_set_components").fetchall()

    def inventory_projection(c, p):
        c.execute("BEGIN")
        slots = c.execute("SELECT account,item_id,quantity FROM native_inventory_slots").fetchall()
        bags = c.execute("SELECT account,item_id,position,capacity FROM native_character_bags").fetchall()
        slots.extend((account,ident,1) for account,ident,position,capacity in bags if ident is not None)
        assert len(bags)==240*scale
        wallet = c.execute("SELECT w.account,w.currency_id,w.value,coalesce(p.source,''),coalesce(p.observed_us,0) FROM native_wallet w LEFT JOIN native_wallet_provenance p USING(account,currency_id) ORDER BY w.currency_id,w.account").fetchall()
        assert len(wallet) == 100 and all(row[3] == "api-legacy" and row[4] == 1999999 for row in wallet)
        c.execute("COMMIT")
        p.execute("BEGIN")
        items = {ident:p.execute("SELECT name,rarity,type,chat_link,icon,description,details,complete FROM reference_items WHERE id=?", (ident,)).fetchone()
                 for ident in {row[1] for row in slots}}
        flags = {ident:p.execute("SELECT account_bound,soulbound,bind_on_use FROM native_item_flags WHERE item_id=?", (ident,)).fetchone() for ident in items}
        currencies = {ident:p.execute("SELECT name,description,sort_order,icon,icon_known FROM native_currencies WHERE id=?", (ident,)).fetchone()
                      for ident in {row[1] for row in wallet}}
        p.execute("COMMIT")
        assert len(slots)==1200*scale and len(items)==500*scale and len(flags)==len(items) and len(currencies)==50
        return [(account, ident, quantity, items[ident]) for account,ident,quantity in slots]

    def account_read(db):
        db.execute("BEGIN")
        rows = db.execute("SELECT * FROM achievement_progress WHERE account=? ORDER BY id",
                          ("Fixture.1001",)).fetchall()
        db.execute("SELECT * FROM achievement_completed_bits WHERE account=? ORDER BY achievement_id,bit",
                   ("Fixture.1001",)).fetchall()
        db.execute("COMMIT")
        assert len(rows) == 8000*scale

    def char_write(db, n):
        # Same scoped transaction shape as incremental character persistence:
        # retain parent identity, replace its child rows, advance freshness.
        db.execute("BEGIN IMMEDIATE")
        db.execute("UPDATE character_rows SET data_refreshed=? WHERE character_id=1", (n+2,))
        db.execute("DELETE FROM character_equipment WHERE character_id=1")
        db.executemany("INSERT INTO character_equipment(character_id,ordinal,item_id,slot,tab) VALUES(1,?,?,?,?)",
                       ((j,10000+j+n,f"Slot{j%20}",j//20+1) for j in range(40)))
        db.execute("COMMIT")

    def library_write(db, n):
        db.execute("BEGIN IMMEDIATE")
        db.execute("UPDATE loadouts SET notes=? WHERE id='loadout-0'", (f"edit {n}",))
        db.execute("UPDATE library_state SET revision=revision+1 WHERE singleton=1")
        db.execute("COMMIT")

    def reopen_write(n):
        with closing(connect(cache,sync)) as db:
            char_write(db,n)

    def public_write(db,n):
        db.execute("BEGIN IMMEDIATE")
        db.executemany("UPDATE reference_items SET verified_at=? WHERE id=?", ((n+2,10000+i) for i in range(100)))
        db.execute("COMMIT")

    def market_write(db,n):
        db.execute("BEGIN IMMEDIATE")
        db.executemany("UPDATE commerce_latest_prices SET fetched_at=?,sell=? WHERE item_id=?", ((n+2,20+n,10000+i) for i in range(100)))
        db.execute("COMMIT")

    result = {"journal": mode, "synchronous": sync if sync==durable_sync else "HYBRID",
              "cache_synchronous": sync, "library_synchronous": durable_sync,
              "private_rev1_to_rev2_migration_ms": round(private_migration_ms, 3),
              "warm_startup": stats([elapsed(startup) for _ in range(repeats)]),
              "short_connection_character_write": stats([elapsed(lambda: reopen_write(n)) for n in range(repeats)])}
    with closing(connect(cache,sync)) as c, closing(connect(library,durable_sync)) as l, closing(connect(public,sync)) as p, closing(connect(market,sync)) as m:
        result["inventory_two_phase_projection"] = stats([elapsed(lambda: inventory_projection(c,p)) for _ in range(repeats)])
        result["market_read"] = stats([elapsed(lambda: m.execute("SELECT * FROM commerce_latest_prices").fetchall()) for _ in range(repeats)])
        result["account_read"] = stats([elapsed(lambda: account_read(c)) for _ in range(repeats)])
        result["persistent_character_write"] = stats([elapsed(lambda: char_write(c,n)) for n in range(repeats)])
        result["library_edit"] = stats([elapsed(lambda: library_write(l,n)) for n in range(repeats)])
        result["public_batch_write"] = stats([elapsed(lambda: public_write(p,n)) for n in range(repeats)])
        result["market_batch_write"] = stats([elapsed(lambda: market_write(m,n)) for n in range(repeats)])
        # A reader pins a snapshot for 40ms while a different connection writes.
        # This intentionally removes the current application-wide cache mutex.
        # It measures potential concurrency, not current addon thread behavior.
        contention = []
        for n in range(min(5,repeats)):
            c.execute("BEGIN")
            c.execute("SELECT * FROM character_rows WHERE character_id=1").fetchone()
            started = threading.Event()
            errors = []
            times = []

            def writer():
                try:
                    with closing(connect(cache,sync)) as writer_db:
                        started.set()
                        times.append(elapsed(lambda: char_write(writer_db,n)))
                except Exception as exc:
                    errors.append(str(exc))
                    started.set()

            worker = threading.Thread(target=writer)
            worker.start()
            started.wait()
            time.sleep(0.04)
            c.execute("COMMIT")
            worker.join()
            if errors:
                raise RuntimeError(errors)
            contention.extend(times)
        result["writer_with_reader_40ms"] = stats(contention)
        result["active_file_bytes"] = {"account": sizes(cache), "public": sizes(public), "market": sizes(market), "library": sizes(library)}
        for db in (c,p,m,l):
            assert db.execute("PRAGMA integrity_check").fetchall() == [("ok",)]
            assert not db.execute("PRAGMA foreign_key_check").fetchall()
            if mode == "WAL":
                db.execute("PRAGMA wal_checkpoint(TRUNCATE)").fetchall()
    result["closed_file_bytes"] = {"account": sizes(cache), "public": sizes(public), "market": sizes(market), "library": sizes(library)}
    return result


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--scale", type=int, default=1)
    p.add_argument("--repeats", type=int, default=15)
    p.add_argument("--output", type=Path)
    args = p.parse_args()
    if not 1 <= args.scale <= 20 or not 1 <= args.repeats <= 1000:
        p.error("scale must be 1–20 and repeats 1–1000")
    with tempfile.TemporaryDirectory(prefix="ae-sqlite-bench-") as temp:
        results = [exercise(Path(temp)/f"{mode}-{sync}",mode,sync,args.scale,args.repeats)
                   for mode,sync in (("DELETE","FULL"),("WAL","FULL"),("WAL","NORMAL"))]
        results.append(exercise(Path(temp)/"WAL-HYBRID","WAL","NORMAL",args.scale,args.repeats,"FULL"))
    report = {"platform": platform.platform(), "python": platform.python_version(),
              "sqlite": sqlite3.sqlite_version, "scale": args.scale, "repeats": args.repeats,
              "fixture": {"accounts": 2, "characters": 40*args.scale, "equipment_rows": 1600*args.scale,
                          "achievement_rows": 16000*args.scale, "loadouts": 250*args.scale,
                          "linked_loadouts": 125*args.scale, "equipment_sets": 1, "inventory_slots": 1000*args.scale, "public_items": 1000*args.scale, "market_items": 500*args.scale},
              "scope": "Synthetic SQL/codec timings, warm OS cache; not a DLL startup or in-game measurement.",
              "results": results}
    output = json.dumps(report, indent=2)
    if args.output:
        args.output.write_text(output+"\n", encoding="utf-8")
    print(output)


if __name__ == "__main__":
    main()
