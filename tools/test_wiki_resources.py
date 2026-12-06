import copy
import json
import tempfile
import unittest
from unittest.mock import patch
from pathlib import Path
import wiki_resources as w

class Resources(unittest.TestCase):
    def test_untrusted_resource_boundaries(self):
        self.assertTrue(w.wiki_url("https://wiki.guildwars2.com/api.php"))
        for url in ("http://wiki.guildwars2.com/api.php", "https://wiki.guildwars2.com.evil.test/", "https://wiki.guildwars2.com@evil.test/"):
            self.assertFalse(w.wiki_url(url))
        self.assertEqual(w.cpp_string("hello"), '"hello"')
        self.assertNotIn(chr(10), w.cpp_string("line\nnext"))
        self.assertNotIn(chr(0), w.cpp_string("a\0b"))
    def test_seed_and_generation(self):
        obj=w.load(w.SEED)
        with tempfile.TemporaryDirectory() as d:
            w.generate(obj,Path(d))
            self.assertEqual(len((Path(d)/"WikiFractalScales.inc").read_text().splitlines()),100)
            self.assertEqual(len((Path(d)/"WikiEventEvidence.inc").read_text().splitlines()),len(w.EVENT_PHASES))
            facts=(Path(d)/"WikiVaultObjectiveFacts.inc").read_text()
            self.assertIn('Defeat 10 Enemies in the Janthir Region',facts)
            fallback=(Path(d)/"WikiEventFallback.inc").read_text()
            self.assertIn('1795620600,"[&BEcAAAA=]"',fallback)
            events=(Path(d)/"WikiEventEvidence.inc").read_text()
            live=obj["datasets"]["event_timers"]["phase_evidence"]["Fire Elemental"]
            fire=next(row for row in events.splitlines() if row.lstrip().startswith('s.evidence.emplace("Fire Elemental"'))
            self.assertIn(f'{live["destination_verified"]},{w.cpp_string(live["destination_segment"])},{live["destination_revision"]}',fire)
            self.assertNotEqual(live["destination_verified"],1795620600)
    def test_vault_objective_facts(self):
        old=w.load(w.SEED)["datasets"][w.VAULT_FACTS]["data"]
        raw="<h2>Daily</h2><h3>PvE</h3><table>"+ "".join(
            "<tr><td>"+r["title"]+"</td><td>10</td></tr>"
            "<tr><td>Region can be accessed with the "+r["expansion"]+
            " expansion.</td><td></td></tr>" for r in old)+"</table>"
        self.assertEqual(w.parse_vault_facts(raw,old),old)
        with self.assertRaises(ValueError):
            w.parse_vault_facts(raw.replace("PvE","WvW"),old)
        with self.assertRaises(ValueError):
            w.parse_vault_facts(raw.replace("Visions of Eternity","unknown"),old)
        with self.assertRaises(ValueError):
            w.validate_vault_facts(old+old)
        with tempfile.TemporaryDirectory() as d:
            w.generate(w.load(w.SEED),Path(d))
            self.assertIn("Visions of Eternity",(Path(d)/"WikiVaultObjectiveFacts.inc").read_text())
    def test_vault_partial_fact_ages(self):
        entry=w.load(w.SEED)["datasets"][w.VAULT_FACTS]
        old=entry["data"]
        now=entry["last_success"]+1
        raw="<h2>Daily</h2><h3>PvE</h3><table>"+ "".join(
            "<tr><td>"+r["title"]+"</td><td>10</td></tr>"
            "<tr><td>Region can be accessed with the "+r["expansion"]+
            " expansion.</td><td></td></tr>" for r in old[:1])+"</table>"
        rows=w.extract_vault_facts(raw)
        self.assertEqual(rows,old[:1])
        merged,complete=w.merge_vault_observation(entry,rows,now)
        self.assertFalse(complete)
        self.assertEqual(merged["data"],old)
        self.assertEqual(merged["last_success"],entry["last_success"])
        self.assertEqual(merged["fact_ages"],[now]+entry["fact_ages"][1:])
        obj=w.load(w.SEED)
        obj["datasets"][w.VAULT_FACTS]=merged
        with tempfile.TemporaryDirectory() as d:
            w.generate(obj,Path(d))
            self.assertIn(str(now),(Path(d)/"WikiVaultObjectiveFacts.inc").read_text().splitlines()[0])
            self.assertIn("1779093000",(Path(d)/"WikiWeeklyRaidModifiers.inc").read_text())
    def test_freshness(self):
        self.assertTrue(w.due({"last_attempt":0},1,30))
        self.assertFalse(w.due({"last_attempt":100},100+29*w.DAY,30))
        self.assertTrue(w.due({"last_attempt":100},100+30*w.DAY,30))
        self.assertFalse(w.due({"last_attempt":100},100+w.DAY-1,1))
        self.assertTrue(w.due({"last_attempt":100},100+w.DAY,1))
        import json
        self.assertEqual(json.loads(w.MANIFEST.read_text())["build_interval_days"],1)
    def test_tables(self):
        raw="<table>"+"".join("<tr><td>%d</td><td>A</td><td>B</td><td>C</td></tr>"%i for i in range(1,16))+"</table>"
        self.assertEqual(len(w.parse_daily(raw)),15)
        with self.assertRaises(ValueError):
            w.parse_daily(raw.replace("<td>15</td>","<td>16</td>"))
    def test_wikitext_schedules(self):
        data=w.load(w.SEED)["datasets"]["fractals"]["data"]
        rows="\n".join(", ".join(row["daily"]) for row in data["sets"])
        raw="{{#arraymap:\n"+rows+"\n|\\n|$set|"
        self.assertEqual(w.parse_daily(raw),[r["daily"] for r in data["sets"]])
        rec="\n".join(",".join(str(x[0]) for x in row["recommended"]) for row in data["sets"])
        self.assertEqual(w.parse_recommended("{{#arraymap:\n"+rec+"\n|\\n|$set|"),[[x[0] for x in r["recommended"]] for r in data["sets"]])
        groups={}
        for i,name in enumerate(data["scales"],1):
            groups.setdefault(name,[]).append(i)
        raw="\n".join("| "+name+" = "+", ".join(map(str,ids)) for name,ids in groups.items())
        raw+="\n"+"\n".join("| "+" | ".join(map(str,ids))+" = "+name for name,ids in groups.items())
        self.assertEqual(w.parse_scales(raw),data["scales"])
    def test_fractal_dependency_promotion_gate(self):
        checked=w.load(w.SEED)["datasets"]["fractals"]
        changed=copy.deepcopy(checked)
        changed["data"]["sets"][0],changed["data"]["sets"][1]=changed["data"]["sets"][1],changed["data"]["sets"][0]
        changed["last_success"]+=1
        changed["last_attempt"]=max(changed["last_attempt"],changed["last_success"])
        w.validate("fractals",changed["data"])
        selected=w.select_fractal_baseline(checked,changed)
        self.assertEqual(selected["data"],checked["data"])
        self.assertEqual(selected["last_success"],checked["last_success"])
        self.assertEqual(selected["last_attempt"],changed["last_attempt"])
        for entry in (checked,changed):
            data=entry["data"]
            # Exercise the actual refresh path with complete, internally
            # consistent schedule/map observations, not a malformed table.
            responses=([row["daily"] for row in data["sets"]],
                [[n for n,_ in row["recommended"]] for row in data["sets"]],data["scales"])
            with patch.object(w,"fetch_page",side_effect=responses):
                with self.assertRaisesRegex(ValueError,"index/dependencies"):
                    w.refresh("fractals",checked["data"])
        # The ordinary CLI generation path also rejects previously restored
        # unqualified changed state, even when its success stamp is newer.
        obj=w.load(w.SEED)
        obj["datasets"]["fractals"]=changed
        with tempfile.TemporaryDirectory() as d:
            state=Path(d)/"state.json"
            state.write_text(json.dumps(obj))
            generated=Path(d)/"generated"
            baseline=Path(d)/"baseline"
            w.generate(w.load(w.SEED),baseline)
            with patch("sys.argv",["wiki_resources.py","--state",str(state),"--generate",str(generated)]):
                w.main()
            for name in ("WikiFractalSets.inc","WikiFractalScales.inc","WikiRotationMetadata.inc"):
                self.assertEqual((generated/name).read_bytes(),(baseline/name).read_bytes())
    def test_event_snapshot(self):
        entry=w.load(w.SEED)["datasets"]["event_timers"]
        events=entry["data"]
        links=entry["chatlinks"]
        self.assertEqual(links["Fire Elemental"],"[&BEcAAAA=]")
        self.assertEqual(links["Claw of Jormag"],"[&BHoCAAA=]")
        self.assertEqual(links["Battle for the Jade Sea"],"[&BKIMAAA=]")
        invalid=copy.deepcopy(links)
        invalid["Fire Elemental"]="[&BEcAAAB=]"
        with self.assertRaises(ValueError):
            w.validate_event_links(invalid)
        del invalid["Fire Elemental"]
        with self.assertRaises(ValueError):
            w.validate_event_links(invalid)
        self.assertEqual(events["Shackles of the Ancients"][0],75)
        self.assertEqual(events["Forged with Fire"][:3],[0,60,120])
        self.assertEqual(len(events["Depths of Cruelty"]),8)
        broken=copy.deepcopy(events)
        del broken["Tequatl the Sunless"]
        with self.assertRaises(ValueError):
            w.validate("event_timers",broken)
    def test_native_event_partial_and_build_retention(self):
        raw={"events":{}}
        for group,name,label in w.EVENT_PHASES:
            event=raw["events"].setdefault(group,{"segments":{},"sequences":{"partial":[],"pattern":[]}})
            key=str(len(event["segments"])+1)
            event["segments"][key]={"name":name}
            if label=="Fire Elemental":
                event["segments"][key]["chatlink"]="[&BEcAAAA=]"
            event["sequences"]["pattern"].append({"r":int(key),"d":1})
        for event in raw["events"].values():
            event["segments"]["0"]={"name":None,"unknown":"retained tolerance"}
            event["sequences"]["pattern"].append({"r":0,"d":120-len(event["sequences"]["pattern"])})
        raw["events"]["voe-eg"]["sequences"]["partial"]=[{"r":0,"d":75}]
        projected=w.parse_events(json.dumps(raw))
        self.assertTrue(projected["complete"])
        self.assertEqual(projected["chatlinks"]["Fire Elemental"],"[&BEcAAAA=]")
        self.assertEqual(projected["phases"]["Fire Elemental"]["location"],71)
        self.assertEqual(projected["timers"]["Shackles of the Ancients"][0],75)
        wrapped={"parse":{"title":"Widget:Event timer/data.json","revid":123,"wikitext":{"*":json.dumps(raw)}}}
        self.assertEqual(w.parse_events(json.dumps(wrapped),True)["timers"],projected["timers"])
        del raw["events"]["voe-eg"]
        partial=w.parse_events(json.dumps(raw))
        self.assertFalse(partial["complete"])
        old=w.load(w.SEED)["datasets"]["event_timers"]
        stamp=old["last_observed"]+1
        merged=w.merge_event_observation(old,partial,stamp)
        self.assertFalse(merged["complete"])
        self.assertEqual(merged["last_success"],old["last_success"])
        self.assertEqual(merged["phase_evidence"]["Shackles of the Ancients"],old["phase_evidence"]["Shackles of the Ancients"])
        self.assertEqual(merged["phase_evidence"]["Fire Elemental"]["verified"],stamp)
        self.assertEqual(merged["chatlinks"]["Megadestroyer"],old["chatlinks"]["Megadestroyer"])
        if old["chatlinks"]["Megadestroyer"]:
            self.assertEqual(merged["phase_evidence"]["Megadestroyer"]["destination_verified"],
                             old["phase_evidence"]["Megadestroyer"]["destination_verified"])
        self.assertEqual(w.merge_event_baselines(old,merged)["phase_evidence"],merged["phase_evidence"])
        # Valid classified destination with an unsupported schedule. All
        # timer observations are unusable, but the existing link is useful.
        for event in raw["events"].values():
            event["sequences"]={"partial":[],"pattern":[]}
        group,name,_=next(p for p in w.EVENT_PHASES if p[2]=="Fire Elemental")
        fire=next(s for s in raw["events"][group]["segments"].values() if s.get("name")==name)
        fire["chatlink"]="[&BEgAAAA=]"
        raw["events"]["unclassified"]={"segments":{"1":{"name":"Unclassified phase","chatlink":"[&BEgAAAA=]"}}}
        wrapped={"parse":{"title":"Widget:Event timer/data.json","revid":124,"wikitext":{"*":json.dumps(raw)}}}
        destination_only=w.parse_events(json.dumps(wrapped),True)
        self.assertEqual(destination_only["timers"],{})
        self.assertEqual(set(destination_only["destinations"]),{"Fire Elemental"})
        self.assertFalse(destination_only["complete"])
        next_entry=w.merge_event_observation(merged,destination_only,stamp+1)
        self.assertEqual(next_entry["data"],merged["data"])
        self.assertEqual(next_entry["last_success"],merged["last_success"])
        previous=merged["phase_evidence"]["Fire Elemental"]
        current=next_entry["phase_evidence"]["Fire Elemental"]
        for field in ("verified","segment","kind","revision"):
            self.assertEqual(current.get(field),previous.get(field))
        self.assertEqual(next_entry["chatlinks"]["Fire Elemental"],"[&BEgAAAA=]")
        self.assertEqual(current["destination_verified"],stamp+1)
        self.assertEqual(current["destination_revision"],124)
        self.assertEqual(current["destination_segment"],destination_only["destinations"]["Fire Elemental"]["segment"])
        self.assertEqual(w.merge_event_baselines(old,next_entry)["phase_evidence"],next_entry["phase_evidence"])
        # Duplicate exact source names invalidate only that destination;
        # an invalid segment key cannot hide the ambiguity.
        raw["events"][group]["segments"]["duplicate"]={"name":name,"chatlink":"[&BEcAAAA=]"}
        with self.assertRaisesRegex(ValueError,"No usable classified event facts"):
            w.parse_events(json.dumps(raw))
        del raw["events"][group]["segments"]["duplicate"]
        fire["chatlink"]="[&BEgAAAB=]"
        with self.assertRaisesRegex(ValueError,"No usable classified event facts"):
            w.parse_events(json.dumps(raw))
        # Build-generated evidence carries the independent destination age.
        obj=w.load(w.SEED)
        obj["datasets"]["event_timers"]=next_entry
        with tempfile.TemporaryDirectory() as d:
            w.generate(obj,Path(d))
            self.assertIn("[&BEgAAAA=]",(Path(d)/"WikiEventEvidence.inc").read_text())
            self.assertIn(str(stamp+1),(Path(d)/"WikiEventEvidence.inc").read_text())
    def test_invalid_snapshot(self):
        data=copy.deepcopy(w.load(w.SEED)["datasets"]["fractals"]["data"])
        data["sets"][0]["recommended"][0][0]=100
        with self.assertRaises(ValueError):
            w.validate("fractals",data)

if __name__=="__main__":
    unittest.main()
