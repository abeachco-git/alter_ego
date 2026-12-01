#!/usr/bin/env python3
"""Bounded read-only ArenaNet qualification; no seed generation or persistence."""
import json
import pathlib
import re
import urllib.request

BASE = "https://api.guildwars2.com/v2/"
VERSION = "2019-12-19T00:00:00.000Z"
def get(path):
    req = urllib.request.Request(BASE+path, headers={"User-Agent":"AlterEgo-WeaponReferenceDiagnostic/1.0"})
    with urllib.request.urlopen(req, timeout=20) as res:
        raw=res.read(8*1024*1024+1)
        if len(raw)>8*1024*1024:
            raise ValueError("response exceeds diagnostic bound")
        return json.loads(raw)
def definitions(endpoint, ids):
    ids=sorted(set(ids))
    if len(ids)>1000:
        raise ValueError("diagnostic ID limit exceeded")
    result={}
    for start in range(0,len(ids),100):
        batch=ids[start:start+100]
        rows=get(endpoint+"?ids="+",".join(map(str,batch))+"&v="+VERSION)
        for row in rows:
            if row.get("id") in batch:
                result[row["id"]]=row
    print("WEAPON_REFERENCE",endpoint,"coverage",len(result),"/",len(ids),flush=True)
    return result

professions=get("professions?ids=all&v="+VERSION)
assert len(professions)==9
weapon_rows=[(p["id"],w,s) for p in professions for w,meta in p["weapons"].items() for s in meta["skills"]]
# Inspect exact IDs from the production supplementary rule source without a
# second independently maintained diagnostic list.
source=(pathlib.Path(__file__).resolve().parents[1]/"src/WeaponSkillConditional.cpp").read_text()
supplemental={int(n) for n in re.findall(r"^\s*[RS]\((\d+),",source,re.M)}
assert supplemental
skills=definitions("skills",{s["id"] for p,w,s in weapon_rows}|supplemental)
specs=definitions("specializations",{i for p in professions for i in p["specializations"]})
traits=definitions("traits",{905,2070,2145,2271}|{s["weapon_trait"] for s in specs.values() if s.get("weapon_trait")})
canon=lambda w: {"Harpoon":"Spear","LongBow":"Longbow","ShortBow":"Shortbow"}.get(w,w)
for p,w,s in weapon_rows:
    d=skills.get(s["id"],{})
    if not (d.get("type")=="Weapon" and p in d.get("professions",[]) and d.get("slot")==s["slot"] and canon(d.get("weapon_type"))==canon(w)):
        print("WEAPON_REFERENCE_UNQUALIFIED",p,w,s["id"],d.get("type"),d.get("slot"),flush=True)
for i in sorted(supplemental):
    d=skills.get(i,{})
    print("WEAPON_REFERENCE_CONDITIONAL",i,d.get("name"),d.get("type"),d.get("slot"),d.get("specialization"),d.get("weapon_type"),d.get("flags"),flush=True)
for p in professions:
    print("WEAPON_REFERENCE_PROFESSION",p["id"],sum(x[0]==p["id"] for x in weapon_rows),sum(specs.get(i,{}).get("elite",False) for i in p["specializations"]),flush=True)
print("WEAPON_REFERENCE_TRAITS",[(i,d.get("name")) for i,d in sorted(traits.items())],flush=True)
a,b=skills.get(9087,{}),skills.get(15834,{})
diff=sorted(k for k in set(a)|set(b) if k!="id" and a.get(k)!=b.get(k))
print("WEAPON_REFERENCE_SHIELD_DIFFERENT_FIELDS",diff,flush=True)
# The self-identifying chat link legitimately differs for distinct IDs.
print("WEAPON_REFERENCE_SHIELD_NONIDENTITY_EQUAL",bool(a and b) and not (set(diff)-{"chat_link"}),flush=True)
assert set(skills)==({s["id"] for p,w,s in weapon_rows}|supplemental)
assert len(specs)==len({i for p in professions for i in p["specializations"]})
