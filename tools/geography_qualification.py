"""One-shot public source research only, not a seed or runtime parser.
No authenticated requests, database changes, generated seed, or publication.
"""
import collections
import hashlib
import json
import time
import urllib.request
import urllib.error

BASE = "https://api.guildwars2.com/v2/"
LIMIT = 32
MAX_BYTES = 16 * 1024 * 1024
started = time.monotonic()
requests = []
duplicate_keys = collections.Counter()
observed = collections.defaultdict(dict)
stats = collections.defaultdict(collections.Counter)
examples = collections.defaultdict(list)
fields = collections.defaultdict(collections.Counter)
types = collections.defaultdict(collections.Counter)


def sample(label, value):
    if len(examples[label]) < 12:
        examples[label].append(value)


def pairs(items):
    result = {}
    for key, val in items:
        if key in result:
            duplicate_keys[key] += 1
            sample("duplicate_json_keys", [key, result[key] == val])
        result[key] = val
    return result


def get(path):
    if len(requests) >= LIMIT or time.monotonic() - started >= 340:
        return None
    before = time.monotonic()
    record = {"path": path}
    requests.append(record)
    try:
        request = urllib.request.Request(BASE + path, headers={
            "User-Agent": "AlterEgo-Geography-Qualification/1.0",
            "Accept": "application/json",
        })
        with urllib.request.urlopen(request, timeout=18) as response:
            record["status"] = response.status
            raw = response.read(MAX_BYTES + 1)
            record["bytes"] = len(raw)
            if len(raw) > MAX_BYTES:
                raise ValueError("response exceeds diagnostic cap")
            return json.loads(raw, object_pairs_hook=pairs)
    except (OSError, ValueError, urllib.error.URLError) as exc:
        record["error"] = str(exc)
        return None
    finally:
        record["seconds"] = round(time.monotonic() - before, 3)
        print(json.dumps({"request": record}, ensure_ascii=True), flush=True)
        time.sleep(0.4)


def entries(value):
    if isinstance(value, dict):
        return value.items()
    if isinstance(value, list):
        return ((None, item) for item in value)
    return ()


def observe(kind, scope, key, row):
    s = stats[kind]
    s["observations"] += 1
    if not isinstance(row, dict):
        s["non_object"] += 1
        sample(kind + "_non_object", [scope, key, type(row).__name__])
        return
    fields[kind].update(row.keys())
    for field in ("id", "name", "type", "coord", "map_id", "region_id",
                  "continent_id", "floor", "chat_link"):
        if field not in row:
            s[field + "_absent"] += 1
        elif row[field] is None:
            s[field + "_null"] += 1
        elif row[field] == "":
            s[field + "_blank"] += 1
            sample(kind + "_blank", [scope, key, field])
    if "type" in row:
        types[kind][json.dumps(row["type"], ensure_ascii=True)] += 1
    # These are candidate scopes for research, not proposed primary keys.
    ident = row.get("id")
    if key is not None and ident is not None and str(ident) != str(key):
        s["key_id_mismatch"] += 1
        sample(kind + "_key_id_mismatch", [scope, key, ident])
    identity = ident if ident is not None else key
    if identity is None:
        s["no_candidate_id"] += 1
        sample(kind + "_no_id", [scope, sorted(row), row.get("coord")])
        return
    ident_key = json.dumps(identity, sort_keys=True, ensure_ascii=True)
    compact = {k: v for k, v in row.items()
               if k not in ("regions", "maps", "points_of_interest", "tasks",
                            "skill_challenges", "mastery_points", "sectors",
                            "adventures", "god_shrines")}
    fingerprint = hashlib.sha256(json.dumps(compact, sort_keys=True,
                                           ensure_ascii=True).encode()).hexdigest()
    old = observed[kind].get(ident_key)
    if old is None:
        observed[kind][ident_key] = (scope, fingerprint, compact)
    elif old[1] == fingerprint:
        s["identical_candidate_duplicates"] += 1
    else:
        s["differing_candidate_observations"] += 1
        diff = sorted(k for k in set(old[2]) | set(compact)
                      if old[2].get(k) != compact.get(k)
                      or (k in old[2]) != (k in compact))
        sample(kind + "_differences", [identity, old[0], scope, diff,
               {k: old[2].get(k) for k in diff if k in ("id", "type", "name", "coord", "chat_link")},
               {k: compact.get(k) for k in diff if k in ("id", "type", "name", "coord", "chat_link")}])


def choose(values, n):
    values = list(dict.fromkeys(v for v in values if type(v) is int))
    values.sort()
    if len(values) <= n:
        return values
    priority = [v for v in (1, 2, 3, 0, -1) if v in values]
    remaining = [v for v in values if v not in priority]
    slots = n - len(priority)
    return priority + [remaining[i * (len(remaining) - 1) // max(1, slots - 1)]
                       for i in range(slots)]


maps = get("maps")
map_ids = maps if isinstance(maps, list) else []
print(json.dumps({"map_index_count": len(map_ids),
                  "map_index_unique": len(set(v for v in map_ids if type(v) is int))}))
sample_maps = [v for v in (15, 18, 19, 50, 62, 73, 873, 1041, 1210)
               if v in map_ids]
sample_maps = list(dict.fromkeys(sample_maps + choose(map_ids, 16)))
if sample_maps:
    rows = get("maps?ids=" + ",".join(map(str, sample_maps)))
    for key, row in entries(rows):
        observe("map_definition", "maps", key, row)

continents = get("continents?ids=all")
if not isinstance(continents, list):
    index = get("continents")
    if isinstance(index, list) and index:
        ids = [v for v in index if type(v) is int][:4]
        if ids:
            continents = get("continents?ids=" + ",".join(map(str, ids)))
seen_floors = []
for key, continent in entries(continents):
    observe("continent", "continents", key, continent)
    if not isinstance(continent, dict) or type(continent.get("id")) is not int:
        continue
    cid = continent["id"]
    floors = continent.get("floors", [])
    if not isinstance(floors, list):
        continue
    selected = choose(floors, 12)
    print(json.dumps({"continent": cid, "floor_index_count": len(floors),
                      "floor_index_unique": len(set(v for v in floors if type(v) is int)),
                      "selected_floors": selected}))
    for fid in selected:
        floor = get(f"continents/{cid}/floors/{fid}")
        if not isinstance(floor, dict):
            continue
        seen_floors.append([cid, fid])
        observe("floor", [cid, fid], str(fid), floor)
        for region_key, region in entries(floor.get("regions")):
            observe("region", [cid, fid], region_key, region)
            if not isinstance(region, dict):
                continue
            for map_key, map_row in entries(region.get("maps")):
                scope = [cid, fid, region_key, map_key]
                observe("floor_map", scope, map_key, map_row)
                if not isinstance(map_row, dict):
                    continue
                for field in ("points_of_interest", "tasks", "skill_challenges",
                              "mastery_points", "adventures"):
                    for k, row in entries(map_row.get(field)):
                        observe(field, scope, k, row)
                        if field == "points_of_interest" and isinstance(row, dict):
                            subtype = row.get("type")
                            if isinstance(subtype, str):
                                observe("poi:" + subtype, scope, k, row)

print(json.dumps({"sample_only": True, "request_limit": LIMIT,
                  "request_count": len(requests), "response_bytes": sum(r.get("bytes", 0) for r in requests),
                  "elapsed_seconds": round(time.monotonic() - started, 3),
                  "successful_floor_scopes": seen_floors,
                  "duplicate_json_keys": duplicate_keys,
                  "datasets": {k: {"counts": v, "unique_candidate_ids": len(observed[k]),
                                   "fields": fields[k], "types": types[k]} for k, v in stats.items()},
                  "examples": examples}, ensure_ascii=True, sort_keys=True), flush=True)
if not seen_floors:
    raise SystemExit("No floor payloads retrieved; geography remains unqualified")
