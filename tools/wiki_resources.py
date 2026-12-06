#!/usr/bin/env python3
"""Bounded build-only Wiki data refresh; offline compilation uses validated snapshots."""
import argparse
import copy
import json
import re
import time
import tempfile
import subprocess
import sqlite3
import os
import urllib.parse
import urllib.request
from html.parser import HTMLParser
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SEED = ROOT / "assets/reference/wiki/rotations.json"
MANIFEST = ROOT / "assets/reference/wiki/manifest.json"
BASE = "https://wiki.guildwars2.com"
MAX_BYTES = 4 * 1024 * 1024
UA = "AlterEgo-Diagnostic/1.0"
DAY = 86400

def write(path, value):
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(mode="w", encoding="utf-8", dir=path.parent, delete=False) as out:
        out.write(value)
        tmp = Path(out.name)
    tmp.replace(path)

def wiki_url(url):
    parts = urllib.parse.urlsplit(url)
    return (parts.scheme == "https" and parts.netloc == "wiki.guildwars2.com"
            and not any(ord(c) <= 32 or ord(c) == 127 or c == "\\" for c in url))

class WikiRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        if not wiki_url(newurl):
            raise ValueError("Unexpected Wiki redirect destination")
        return super().redirect_request(req, fp, code, msg, headers, newurl)

def cpp_string(value):
    # Emit literal UTF-8 bytes; fixed three-digit octal escapes cannot absorb
    # following digits or introduce arbitrary C++ source tokens.
    return '"' + ''.join(
        '\\%03o' % b if b < 32 or b >= 127 or b in (34, 92) else chr(b)
        for b in value.encode("utf-8")
    ) + '"'

def get(path):
    req = urllib.request.Request(BASE + path, headers={"User-Agent": UA})
    if not wiki_url(req.full_url):
        raise ValueError("Unexpected Wiki URL")
    with urllib.request.build_opener(WikiRedirect()).open(req, timeout=15) as response:
        if not wiki_url(response.geturl()):
            raise ValueError("Unexpected Wiki response origin")
        data = response.read(MAX_BYTES + 1)
        if response.status != 200 or not data or len(data) > MAX_BYTES:
            raise ValueError("Unexpected HTTP payload")
    return data.decode("utf-8")

def api(**params):
    obj = json.loads(get("/api.php?" + urllib.parse.urlencode(dict(params, format="json"))))
    if "error" in obj:
        raise ValueError(str(obj["error"])[:300])
    return obj

class Tables(HTMLParser):
    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.tables, self.stack = [], []
    def handle_starttag(self, tag, attrs):
        if tag == "table":
            self.stack.append([[], None, None])
        elif self.stack:
            t = self.stack[-1]
            if tag == "tr":
                t[1] = []
            elif tag in ("td", "th") and t[1] is not None:
                t[2] = []
    def handle_data(self, data):
        if self.stack and self.stack[-1][2] is not None:
            self.stack[-1][2].append(data)
    def handle_endtag(self, tag):
        if not self.stack:
            return
        t = self.stack[-1]
        if tag in ("td", "th") and t[2] is not None:
            t[1].append(" ".join("".join(t[2]).split()))
            t[2] = None
        elif tag == "tr" and t[1] is not None:
            t[0].append(t[1])
            t[1] = None
        elif tag == "table":
            self.tables.append(t[0])
            self.stack.pop()

def tables(html):
    p = Tables()
    p.feed(html)
    return p.tables

def fetch_page(page, parser, prop="text"):
    try:
        obj = api(action="parse", page=page, prop=prop)
        raw = obj["parse"][prop]["*"]
        result = parser(raw)
        print(page + ": API payload validated", flush=True)
        return result
    except Exception as exc:
        print(page + ": API failed validation (" + str(exc)[:180] + "); trying HTML", flush=True)
    raw = get("/wiki/" + urllib.parse.quote(page.replace(" ", "_"), safe=":/"))
    result = parser(raw)
    print(page + ": HTML fallback validated", flush=True)
    return result

def numbered(table, width):
    return [r for r in table if len(r) == width and r[0].isdigit()]

def clean_name(s):
    s = s.strip()
    if not s or len(s) > 100 or any(ord(ch) < 32 for ch in s):
        raise ValueError("Invalid name")
    return s

def array_rows(raw, numeric=False):
    match = re.search(r"\{\{#arraymap:\s*\n(.*?)\n\|\\n\|\$set\|", raw, re.S)
    if not match:
        raise ValueError("Missing schedule array")
    rows = [[x.strip() for x in line.split(",")] for line in match[1].strip().splitlines()]
    if len(rows) != 15 or any(len(row) != 3 for row in rows):
        raise ValueError("Expected 15 triples")
    return [[int(x) for x in row] if numeric else [clean_name(x) for x in row] for row in rows]

def parse_raid(raw):
    if "{{#switch: $set" in raw:
        cols = []
        for section in raw.split("{{#switch: $set")[1:]:
            body = section.split("}}",1)[0]
            rows = re.findall(r"^\s*\|\s*(\d+)\s*=\s*\[\[Daily Raid Bounties#Raid Bounty: ([^|\]]+)\|Raid Bounty:\]\]", body, re.M)
            if len(rows) not in (6,12) or [int(n) for n,_ in rows] != list(range(1,len(rows)+1)):
                raise ValueError("Incomplete raid switch")
            cols.append([clean_name(x) for _,x in rows]*(12//len(rows)))
        if len(cols)!=4:
            raise ValueError("Expected four raid switches")
        return cols

    cols = []
    for t in tables(raw):
        rows = numbered(t, 2)
        if len(rows) not in (6,12) or [int(r[0]) for r in rows] != list(range(1,len(rows)+1)):
            continue
        if not all(r[1].startswith("Raid Bounty: ") for r in rows):
            continue
        col = [clean_name(r[1].removeprefix("Raid Bounty: ")) for r in rows]
        cols.append(col * (12//len(col)))
    if len(cols) != 4:
        raise ValueError("Expected four complete raid bounty columns")
    return cols

def parse_daily(raw):
    if "{{#arraymap:" in raw:
        return array_rows(raw)
    for t in tables(raw):
        rows = numbered(t, 4)
        if [int(r[0]) for r in rows] == list(range(1,16)):
            return [[clean_name(x) for x in r[1:]] for r in rows]
    raise ValueError("Expected fifteen daily fractal rows")

def parse_recommended(raw):
    if "{{#arraymap:" in raw:
        return array_rows(raw, True)
    for t in tables(raw):
        rows = numbered(t, 4)
        if [int(r[0]) for r in rows] != list(range(1,16)):
            continue
        result = []
        for r in rows:
            row = []
            for x in r[1:]:
                m = re.fullmatch(r"(\d+)\s*[-–—]\s*(.+)", x)
                if not m:
                    raise ValueError("Malformed recommended fractal")
                row.append([int(m[1]), clean_name(m[2])])
            result.append(row)
        return result
    raise ValueError("Expected fifteen recommended rows")

def parse_scales(raw):
    # The template publishes both name->scales and scales->name. Validate
    # the complete bijection in both directions before using it.
    forward, reverse = {}, {}
    for name, nums in re.findall(r"^\s*\|\s*([A-Za-z][^=|\n]*?)\s*=\s*(\d+(?:\s*,\s*\d+){3})\s*$", raw, re.M):
        for n in map(int,nums.split(",")):
            if n in forward:
                raise ValueError("Duplicate scale")
            forward[n] = clean_name(name)
    for nums, name in re.findall(r"^\s*\|\s*(\d+(?:\s*\|\s*\d+){3})\s*=\s*([^|\n{}<>]+?)\s*$", raw, re.M):
        for n in map(int,nums.split("|")):
            if n in reverse:
                raise ValueError("Duplicate reverse scale")
            reverse[n] = clean_name(name)
    if set(forward) != set(range(1,101)) or forward != reverse:
        # HTML documentation fallback exposes 100 numbered list entries.
        # Accept only a complete unambiguous map, never a partial table.
        class Lists(HTMLParser):
            def __init__(self):
                super().__init__(convert_charrefs=True)
                self.active=None
                self.rows=[]
            def handle_starttag(self,tag,attrs):
                if tag in ("li","ul") and self.active is None:
                    self.active=[]
            def handle_data(self,data):
                if self.active is not None:
                    self.active.append(data)
            def handle_endtag(self,tag):
                if tag in ("li","ul") and self.active is not None:
                    self.rows.append(" ".join("".join(self.active).split()))
                    self.active=None
        p=Lists()
        p.feed(raw)
        forward={}
        for row in p.rows:
            m=re.fullmatch(r"(\d{1,3})\s*=\s*(.+)",row)
            if m and 1<=int(m[1])<=100:
                n=int(m[1])
                if n in forward and forward[n]!=m[2]:
                    raise ValueError("Conflicting HTML scale")
                forward[n]=clean_name(m[2])
        if set(forward)!=set(range(1,101)):
            raise ValueError("Expected complete scale mapping")
    return [forward[i] for i in range(1,101)]

# One source phase registry, shared with the portable C++ interpreter.
EVENT_PHASES = [json.loads("[" + row[1:-2] + "]") for row in
                (ROOT / "src/WikiEventPhaseIdentities.inc").read_text(encoding="utf-8").splitlines()
                if row]
_event_tool_dir = None

def event_tool(mode, raw):
    global _event_tool_dir
    if _event_tool_dir is None:
        directory = tempfile.TemporaryDirectory(prefix="ae-wiki-event-")
        binary = Path(directory.name) / ("ae-wiki-event.exe" if os.name == "nt" else "ae-wiki-event")
        try:
            subprocess.run([os.environ.get("AE_WIKI_HOST_CXX", "g++"), "-std=c++17",
                            "-I", str(ROOT / "lib"),
                            str(ROOT / "tools/wiki_event_tool.cpp"),
                            str(ROOT / "src/WikiEventInterpreter.cpp"),
                            str(ROOT / "src/ChatLink.cpp"), "-o", str(binary)],
                           check=True, timeout=120, capture_output=True, text=True)
        except subprocess.CalledProcessError as exc:
            directory.cleanup()
            raise RuntimeError("Native event helper compilation failed: " + exc.stderr[-4000:]) from exc
        except Exception:
            directory.cleanup()
            raise
        _event_tool_dir = directory
    binary = Path(_event_tool_dir.name) / ("ae-wiki-event.exe" if os.name == "nt" else "ae-wiki-event")
    result = subprocess.run([str(binary), mode], input=raw, text=True, encoding="utf-8",
                            capture_output=True, timeout=30)
    if result.returncode:
        raise ValueError("Native event interpreter: " + result.stderr[:300])
    return json.loads(result.stdout)

def parse_events(raw, wrapped=False):
    result=event_tool("--wrapped" if wrapped else "--raw", raw)
    if not result["timers"] and not result["destinations"]:
        raise ValueError("No usable classified event facts: " + "; ".join(result["issues"])[:300])
    return result

def fetch_events():
    page="Widget:Event timer/data.json"
    try:
        params=dict(action="parse",page=page,prop="wikitext|revid",format="json")
        data=parse_events(get("/api.php?"+urllib.parse.urlencode(params)),True)
        print(page+": API phase projection validated",flush=True)
        return data
    except Exception as exc:
        print(page+": API failed ("+str(exc)[:180]+"); trying raw JSON",flush=True)
    return parse_events(get("/wiki/Widget:Event_timer/data.json?action=raw"))

def validate_event_links(links):
    event_tool("--validate-links",json.dumps(links,ensure_ascii=True))

# The following operates on normalized observations only. Raw sequence and
# location interpretation belongs exclusively to the native event tool.
def normalize_event_entry(entry):
    last=entry["last_success"]
    observed=entry.get("last_observed",last)
    complete=entry.get("complete",True)
    if (type(observed) is not int or not 0 < last <= observed <= time.time()+300
            or type(complete) is not bool or complete != (last==observed)):
        raise ValueError("Invalid event observation coverage")
    evidence=entry.get("phase_evidence")
    if evidence is None:
        if observed!=last:
            raise ValueError("Partial event observation without phase evidence")
        # Legacy checked-in snapshots lack segment/revision evidence. Preserve
        # the original verification time; never manufacture source identity.
        evidence={label:{"group":group,"name":name,"segment":"","kind":"","verified":last}
                  for group,name,label in EVENT_PHASES}
    if not isinstance(evidence,dict) or set(evidence)!={p[2] for p in EVENT_PHASES}:
        raise ValueError("Invalid phase evidence coverage")
    for group,name,label in EVENT_PHASES:
        row=evidence[label]
        if not isinstance(row,dict) or row.get("group")!=group or row.get("name")!=name:
            raise ValueError("Invalid phase source identity: "+label)
        stamp=row.get("verified")
        if type(stamp) is not int or not last <= stamp <= observed:
            raise ValueError("Invalid phase verification time: "+label)
        for key in ("segment","kind"):
            text=row.get(key,"")
            if not isinstance(text,str) or len(text.encode("utf-8"))>128 or any(ord(c)<32 or ord(c)==127 for c in text):
                raise ValueError("Invalid optional event evidence: "+label)
        rev=row.get("revision")
        if rev is not None and (type(rev) is not int or not 0 < rev <= 2**63-1):
            raise ValueError("Invalid Wiki revision: "+label)
        if entry["chatlinks"][label]:
            dest=row.setdefault("destination_verified",stamp)
            segment=row.setdefault("destination_segment",row.get("segment",""))
            revision=row.setdefault("destination_revision",rev)
            if (type(dest) is not int or not 0 < dest <= observed or not isinstance(segment,str) or
                len(segment.encode("utf-8"))>128 or any(ord(c)<32 or ord(c)==127 for c in segment) or
                (revision is not None and (type(revision) is not int or not 0 < revision <= 2**63-1))):
                raise ValueError("Invalid independent destination evidence: "+label)
        else:
            for field in ("destination_verified","destination_segment","destination_revision"):
                if field in row:
                    raise ValueError("Destination evidence without link: "+label)
    entry.update(last_observed=observed,complete=complete,phase_evidence=evidence)
    return entry

def merge_event_observation(entry,result,now):
    next_entry=normalize_event_entry(copy.deepcopy(entry))
    if now<=next_entry["last_observed"]:
        return next_entry
    keys=set(result["timers"])
    identities={label:(group,name) for group,name,label in EVENT_PHASES}
    expected=set(identities)
    destinations=result["destinations"]
    if (not isinstance(destinations,dict) or not (keys or destinations)
            or not keys<=expected or not set(destinations)<=expected
            or keys!=set(result["phases"]) or keys!=set(result["chatlinks"])
            or result["complete"]!=(keys==expected)):
        raise ValueError("Invalid normalized event projection coverage")
    for label in keys:
        row=result["phases"][label]
        if (row["group"],row["name"])!=identities[label]:
            raise ValueError("Unexpected schedule identity: "+label)
        # Native adapter retains this legacy schedule-link field; it cannot
        # authorize destination replacement independently of its exact facts.
        if result["chatlinks"][label]!=destinations.get(label,{}).get("chatlink",""):
            raise ValueError("Inconsistent classified destination: "+label)
        evidence={key:row[key] for key in ("group","name","segment","kind")}
        evidence["verified"]=now
        if "revision" in result:
            evidence["revision"]=result["revision"]
        next_entry["data"][label]=result["timers"][label]
        if next_entry["chatlinks"][label]:
            prior=next_entry["phase_evidence"][label]
            for field in ("destination_verified","destination_segment","destination_revision"):
                evidence[field]=prior[field]
        next_entry["phase_evidence"][label]=evidence
    # A destination-only observation must not change schedule evidence,
    # timer content or the complete-scope verification watermark.
    for label,row in destinations.items():
        if ((row["group"],row["name"])!=identities[label]
                or not row["chatlink"] or not row["segment"]):
            raise ValueError("Invalid classified destination identity: "+label)
        next_entry["chatlinks"][label]=row["chatlink"]
        next_entry["phase_evidence"][label].update(destination_verified=now,
            destination_segment=row["segment"],destination_revision=result.get("revision"))
    next_entry["last_observed"]=now
    next_entry["complete"]=result["complete"]
    if result["complete"]:
        next_entry["last_success"]=now
    next_entry.update(source="GW2 Wiki (see manifest)",chatlink_source="GW2 Wiki Widget:Event timer/data.json")
    validate("event_timers",next_entry["data"])
    validate_event_links(next_entry["chatlinks"])
    return normalize_event_entry(next_entry)

def merge_event_baselines(checked,restored):
    out=normalize_event_entry(copy.deepcopy(restored))
    checked=normalize_event_entry(copy.deepcopy(checked))
    for _,_,label in EVENT_PHASES:
        candidate=checked["phase_evidence"][label]
        previous=out["phase_evidence"][label]
        dest=candidate if candidate.get("destination_verified",0)>previous.get("destination_verified",0) else previous
        if candidate["verified"]>previous["verified"]:
            out["phase_evidence"][label]=copy.deepcopy(candidate)
            out["data"][label]=copy.deepcopy(checked["data"][label])
        out["chatlinks"][label]=checked["chatlinks"][label] if dest is candidate else out["chatlinks"][label]
        for field in ("destination_verified","destination_segment","destination_revision"):
            if field in dest:
                out["phase_evidence"][label][field]=dest[field]
            else:
                out["phase_evidence"][label].pop(field,None)
    out["last_success"]=max(out["last_success"],checked["last_success"])
    out["last_observed"]=max(out["last_observed"],checked["last_observed"])
    out["last_attempt"]=max(out["last_attempt"],checked["last_attempt"])
    out["complete"]=out["last_success"]==out["last_observed"]
    return normalize_event_entry(out)


# Only retain structured, independently renderable facts; never copy game/Wiki
# description prose into the distributed snapshot. Exact period/track/title/
# reward keys are required. Unrecognized descriptions remain unsupported.
VAULT_PAGE = "Wizard's Vault/List of objectives"
VAULT_EXPANSIONS = ["End of Dragons","Visions of Eternity","Path of Fire","Heart of Thorns","Secrets of the Obscure","Janthir Wilds"]
VAULT_FACTS = "vault_objective_facts"

class VaultTables(Tables):
    def __init__(self):
        super().__init__()
        self.period = None
        self.track = None
        self.heading = None
        self.context = []
        self.scoped = []
    def handle_starttag(self, tag, attrs):
        if tag in ("h2","h3"):
            self.heading = [tag, []]
        if tag == "table":
            self.context.append((self.period,self.track))
        super().handle_starttag(tag,attrs)
    def handle_data(self, data):
        if self.heading is not None:
            self.heading[1].append(data)
        super().handle_data(data)
    def handle_endtag(self, tag):
        if self.heading is not None and tag == self.heading[0]:
            heading = " ".join("".join(self.heading[1]).split()).removesuffix("[edit]").strip()
            if tag == "h2":
                self.period = {"Daily":0,"Weekly":1,"Special":2}.get(heading)
                self.track = None
            else:
                self.track = heading if heading in ("PvE","PvP","WvW") else None
            self.heading = None
        closing = tag == "table" and bool(self.stack)
        super().handle_endtag(tag)
        if closing:
            self.scoped.append((*self.context.pop(), self.tables[-1]))

def validate_vault_facts(rows):
    if not isinstance(rows,list) or not rows or len(rows)>2000:
        raise ValueError("Missing or excessive Vault fact coverage")
    keys=set()
    for r in rows:
        if set(r)!={"period","track","title","acclaim","expansion"}:
            raise ValueError("Unexpected Vault fact fields")
        if (type(r["period"]) is not int or r["period"] not in (0,1,2)
                or r["track"] not in ("PvE","PvP","WvW")
                or not isinstance(r["title"],str) or not 0<len(r["title"])<=240
                or any(ord(c)<32 for c in r["title"])
                or type(r["acclaim"]) is not int or not 0<r["acclaim"]<=10000
                or r["expansion"] not in VAULT_EXPANSIONS):
            raise ValueError("Invalid Vault fact")
        key=(r["period"],r["track"],r["title"],r["acclaim"])
        if key in keys:
            raise ValueError("Ambiguous Vault fact identity")
        keys.add(key)
    return keys

def extract_vault_facts(raw):
    parser=VaultTables()
    parser.feed(raw)
    rows=[]
    for period,track,table in parser.scoped:
        if period is None or track is None:
            continue
        for i,row in enumerate(table[:-1]):
            if len(row)!=2 or not row[1].isdigit():
                continue
            title,reward=row
            next_row=table[i+1]
            if len(next_row) not in (1,2) or (len(next_row)==2 and next_row[1]):
                continue
            description=next_row[0]
            # Only explicit access requirements, not guessed title patterns.
            match=re.fullmatch(r".{1,100} can be accessed with the ("+
                "|".join(map(re.escape,VAULT_EXPANSIONS))+r") expansion\.",description)
            if match:
                if not reward.isascii() or len(reward)>5:
                    continue
                fact=dict(period=period,track=track,title=title,
                          acclaim=int(reward),expansion=match[1])
                try:
                    validate_vault_facts([fact])
                except ValueError:
                    continue
                rows.append(fact)
                if len(rows)>2000:
                    raise ValueError("Excessive Vault fact coverage")
    # Preserve useful neighboring rows, but don't guess between conflicting
    # expansion facts with the same contextual identity.
    candidates,conflicts={},set()
    for row in rows:
        key=vault_key(row)
        if key in candidates and candidates[key]!=row:
            conflicts.add(key)
        candidates[key]=row
    return [row for key,row in candidates.items() if key not in conflicts]

def parse_vault_facts(raw, old):
    rows=extract_vault_facts(raw)
    keys=validate_vault_facts(rows)
    if not validate_vault_facts(old)<=keys:
        raise ValueError("Previously verified Vault fact coverage missing")
    return rows

def vault_key(row):
    return (row["period"],row["track"],row["title"],row["acclaim"])

def normalize_vault_entry(entry):
    keys=validate_vault_facts(entry["data"])
    # Legacy checked-in and restored snapshots were qualified as one unit.
    if "fact_ages" not in entry:
        entry["fact_ages"]=[entry["last_success"]]*len(entry["data"])
    ages=entry["fact_ages"]
    if (not isinstance(ages,list) or len(ages)!=len(keys)
            or any(type(age) is not int or not 0<age<=time.time()+300 for age in ages)):
        raise ValueError("Invalid Vault per-fact age")
    return entry

def merge_vault_entries(prior, observed):
    prior=normalize_vault_entry(copy.deepcopy(prior))
    observed=normalize_vault_entry(copy.deepcopy(observed))
    facts={vault_key(row):(row,age) for row,age in zip(prior["data"],prior["fact_ages"])}
    for row,age in zip(observed["data"],observed["fact_ages"]):
        key=vault_key(row)
        if key not in facts or age>facts[key][1]:
            facts[key]=(row,age)
    prior.update(data=[row for row,age in facts.values()],
                 fact_ages=[age for row,age in facts.values()],
                 last_success=max(prior["last_success"],observed["last_success"]),
                 last_attempt=max(prior["last_attempt"],observed["last_attempt"]))
    normalize_vault_entry(prior)
    return prior

def merge_vault_observation(entry, rows, now):
    keys=validate_vault_facts(rows)
    complete=validate_vault_facts(entry["data"])<=keys
    result=merge_vault_entries(entry,dict(data=rows,fact_ages=[now]*len(rows),
                last_success=now if complete else entry["last_success"],last_attempt=now))
    return result,complete

def validate(name, value):
    if name == VAULT_FACTS:
        validate_vault_facts(value)
    elif name == "raid_bounties":
        if len(value) != 4 or any(len(col) != 12 for col in value):
            raise ValueError("Invalid raid rotation")
        for col in value:
            for x in col:
                clean_name(x)
        if len(set(value[0])) != 6 or len(set(value[3])) != 6 or len(set(value[1])) != 12 or len(set(value[2])) != 12:
            raise ValueError("Unexpected raid cycle")
    elif name == "fractals":
        sets, scales = value["sets"], value["scales"]
        if len(sets) != 15 or len(scales) != 100:
            raise ValueError("Invalid fractal rotation")
        for x in scales:
            clean_name(x)
        seen = set()
        for row in sets:
            daily, rec = row["daily"], row["recommended"]
            if len(daily) != 3 or len(set(daily)) != 3 or len(rec) != 3:
                raise ValueError("Invalid fractal set")
            key = tuple(sorted(daily))
            if key in seen or not set(daily) <= set(scales):
                raise ValueError("Ambiguous or unknown fractal")
            seen.add(key)
            for i, (n, title) in enumerate(rec):
                if type(n) is not int or not (i*25+1 <= n <= (i+1)*25) or scales[n-1] != title:
                    raise ValueError("Recommended scale/name mismatch")
    elif name == "event_timers":
        if set(value)!={phase[2] for phase in EVENT_PHASES}:
            raise ValueError("Incomplete event coverage")
        for label, starts in value.items():
            if not isinstance(starts,list) or not starts or starts!=sorted(set(starts)) or any(type(n) is not int or not 0<=n<1440 for n in starts):
                raise ValueError("Invalid daily starts: "+label)
    else:
        raise ValueError("Unknown dataset")

def refresh(name, old):
    if name == VAULT_FACTS:
        return fetch_page(VAULT_PAGE, extract_vault_facts)
    if name == "event_timers":
        return fetch_events()
    if name == "raid_bounties":
        result = fetch_page("Template:Daily Raid Bounties", parse_raid, "wikitext")
        # A changed order requires a new verified UTC anchor; never silently
        # combine a different rotation with the existing historical anchor.
        if result != old:
            raise ValueError("Raid rotation changed; verify new UTC anchor before promotion")
        return result
    daily = fetch_page("Template:Daily Fractal Schedule", parse_daily, "wikitext")
    rec = fetch_page("Template:Daily Recommended Fractal Schedule", parse_recommended, "wikitext")
    scales = fetch_page("Template:Fractal info", parse_scales, "wikitext")
    rec = [[[n,scales[n-1]] if type(n) is int else n for n in row] for row in rec]
    candidate={"sets":[{"daily":d,"recommended":r} for d,r in zip(daily,rec)],"scales":scales}
    validate("fractals",candidate)
    # Shape and cross-table agreement alone cannot qualify the current
    # day-of-year dependency, transclusion/index expression or cycle. This
    # matches runtime admission: do not promote or restamp a coherent table.
    if candidate!=old:
        raise ValueError("Fractal rotation changed; qualify index/dependencies before promotion")
    raise ValueError("Fractal facts unchanged; index/dependencies unqualified, retain original age")

def select_fractal_baseline(checked,restored):
    # Pre-correction CI state may have been structurally valid but never
    # dependency-qualified. No trusted promotion metadata exists yet.
    # Preserve the reviewed checked-in fallback and its original age,
    # while retaining actual attempt history to avoid repeated retrieval.
    selected=copy.deepcopy(checked)
    selected["last_attempt"]=max(checked["last_attempt"],restored["last_attempt"])
    return selected

def load(path):
    obj = json.loads(path.read_text(encoding="utf-8"))
    required={"raid_bounties","fractals","event_timers"}
    if obj["schema"] != 1 or set(obj["datasets"]) not in (required,required|{VAULT_FACTS}):
        raise ValueError("Unknown resource schema")
    # Older restored state is compatible; only the new dataset uses the baseline.
    if VAULT_FACTS not in obj["datasets"]:
        if path == SEED:
            raise ValueError("Missing checked-in Vault fact baseline")
        obj["datasets"][VAULT_FACTS]=copy.deepcopy(load(SEED)["datasets"][VAULT_FACTS])
    for name, entry in obj["datasets"].items():
        validate(name,entry["data"])
        if name=="event_timers":
            validate_event_links(entry.get("chatlinks"))
        for key in ("last_attempt","last_success"):
            if type(entry[key]) is not int or entry[key] < 0 or entry[key] > time.time()+300:
                raise ValueError("Invalid resource timestamp")
        if name=="event_timers":
            normalize_event_entry(entry)
        elif name==VAULT_FACTS:
            normalize_vault_entry(entry)
    return obj

def due(entry, now, days):
    return not entry["last_attempt"] or now-entry["last_attempt"] >= days*DAY

def project_seed(obj, database):
    """Overlay the existing embedded scopes from an independently verified seed."""
    data = obj["datasets"]
    with sqlite3.connect(database.resolve().as_uri() + "?mode=ro", uri=True) as db:
        event = db.execute("""SELECT f.saved_at,o.observed_at,o.complete
            FROM reference_freshness f CROSS JOIN wiki_event_observation o
            WHERE f.dataset='wiki_event_timers' AND o.singleton=1""").fetchone()
        if event:
            verified, observed, complete = event
            current = copy.deepcopy(data["event_timers"])
            snapshot = dict(data={}, chatlinks={}, phase_evidence={}, last_success=verified,
                            last_observed=observed, last_attempt=0, complete=bool(complete),
                            source="GW2 Wiki (see manifest)")
            for label, group, name, segment, kind, stamp, revision, link, dest_age, dest_segment, dest_revision in db.execute("""
                SELECT p.label,p.source_group,p.source_name,p.segment,p.schedule_kind,p.verified_at,p.revision,
                    p.chat_link,d.observed_at,d.segment,d.revision
                FROM wiki_event_phase_evidence p LEFT JOIN wiki_event_destination_evidence d USING(label)
                ORDER BY p.label"""):
                snapshot["data"][label] = [row[0] for row in db.execute(
                    "SELECT minute FROM wiki_event_starts WHERE label=? ORDER BY minute", (label,))]
                snapshot["chatlinks"][label] = link or ""
                entry = dict(group=group, name=name, segment=segment, kind=kind, verified=stamp, revision=revision)
                if link:
                    entry.update(destination_verified=dest_age, destination_segment=dest_segment,
                                 destination_revision=dest_revision)
                snapshot["phase_evidence"][label] = entry
            validate("event_timers", snapshot["data"])
            validate_event_links(snapshot["chatlinks"])
            data["event_timers"] = merge_event_baselines(current, snapshot)
        # The embedded Vault fallback has no ArenaNet ID context. Accept
        # only observations already within that interface, with an exact
        # existing key and one consistent requirement. Keep each fact's age.
        vault = data[VAULT_FACTS]
        known = validate_vault_facts(vault["data"])
        groups = {}
        for period, track, title, acclaim, source_id, expansion, stamp in db.execute("""
            SELECT period,track,title,acclaim,source_id,expansion,observed_at
            FROM wiki_vault_fact ORDER BY period,track,title,acclaim,source_id"""):
            key = (period, track, title, acclaim)
            if key in known:
                groups.setdefault(key, []).append((source_id, expansion, stamp))
        rows, ages = [], []
        for key, values in groups.items():
            context_free = [(expansion, stamp) for source_id, expansion, stamp in values if source_id == 0]
            if len(context_free) != 1 or len({value[1] for value in values}) != 1:
                continue
            expansion, stamp = context_free[0]
            rows.append(dict(zip(("period", "track", "title", "acclaim", "expansion"), (*key, expansion))))
            ages.append(stamp)
        if rows:
            data[VAULT_FACTS] = merge_vault_entries(vault, dict(data=rows, fact_ages=ages,
                last_success=vault["last_success"], last_attempt=vault["last_attempt"]))
    # Independent scale and rotation facts cannot promote a coherent
    # fallback with an unqualified anchor or dependency.
    return obj

def generate(obj, out):
    q = cpp_string
    d = obj["datasets"]
    vault=normalize_vault_entry(copy.deepcopy(d[VAULT_FACTS]))
    write(out/"WikiVaultObjectiveFacts.inc","\n".join(
        "    {"+str(r["period"])+","+q(r["track"])+","+q(r["title"])+","+
        str(r["acclaim"])+","+q(r["expansion"])+","+str(age)+"},"
        for r,age in zip(vault["data"],vault["fact_ages"]))+"\n")
    write(out/"WikiVaultFactMetadata.inc","inline constexpr int64_t EmbeddedVerifiedAt = "+str(d[VAULT_FACTS]["last_success"])+";\n")
    write(out/"WikiRotationMetadata.inc",
          "inline constexpr int64_t RaidVerifiedAt = "+str(d["raid_bounties"]["last_success"])+";\n"+
          "inline constexpr int64_t FractalVerifiedAt = "+str(d["fractals"]["last_success"])+";\n")
    raid = d["raid_bounties"]["data"]
    fractals = d["fractals"]["data"]
    write(out/"WikiRaidBounties.inc", "\n".join("    {"+",".join(map(q,col))+"}," for col in raid)+"\n")
    lines = []
    for row in fractals["sets"]:
        rec = row["recommended"]
        lines.append("    {{{"+",".join(map(q,row["daily"]))+"}}, {{"+",".join(str(x[0]) for x in rec)+"}}, {{"+",".join(q(x[1]) for x in rec)+"}}},")
    write(out/"WikiFractalSets.inc","\n".join(lines)+"\n")
    write(out/"WikiFractalScales.inc","\n".join("    "+q(x)+"," for x in fractals["scales"])+"\n")
    # Existing authored eight-wing fallback, not a newly acquired Wiki dataset.
    weekly=json.loads(MANIFEST.read_text())["resources"]["weekly_raid_rotations"]["embedded"]
    if (weekly["anchor_utc"]!=1779093000 or weekly["anchor_index"]!=1
            or weekly["call_offset"]!=1 or weekly["wing_ids"]!=[9128,9147,9182,9144,9111,9120,9156,9181]):
        raise ValueError("Unqualified change to weekly raid fallback")
    write(out/"WikiWeeklyRaidModifiers.inc",
          "inline constexpr int64_t AnchorUtc = "+str(weekly["anchor_utc"])+";\n"+
          "inline constexpr int AnchorIndex = "+str(weekly["anchor_index"])+";\n"+
          "inline constexpr int CallOffset = "+str(weekly["call_offset"])+";\n"+
          "inline constexpr std::array<uint32_t,8> Wings{{"+",".join(map(str,weekly["wing_ids"]))+"}};\n")
    write(out/"WikiEventTimers.inc","\n".join("    {"+q(label)+",{"+",".join(map(str,starts))+"}}," for label,starts in sorted(d["event_timers"]["data"].items()))+"\n")
    policy=json.loads(MANIFEST.read_text())
    write(out/"WikiEventMetadata.inc",
          "inline constexpr int64_t EmbeddedVerifiedAt = "+str(d["event_timers"]["last_success"])+";\n"
          +"inline constexpr int64_t EmbeddedObservedAt = "+str(d["event_timers"]["last_observed"])+";\n"
          +"inline constexpr bool EmbeddedComplete = "+("true" if d["event_timers"]["complete"] else "false")+";\n"
          +"inline constexpr int RuntimeDays = "+str(policy["resources"]["event_timers"]["runtime_interval_days"])+";\n"
          +"inline constexpr Phase Phases[] = {\n"
          +"\n".join("    {"+",".join(map(q,[*phase,d["event_timers"]["chatlinks"][phase[2]]]))+"}," for phase in EVENT_PHASES)
          +"\n};\n")
    rows=[]
    for group,name,label in EVENT_PHASES:
        e=d["event_timers"]["phase_evidence"][label]
        args=",".join(map(q,[group,name,label]))
        rows.append("    s.evidence.emplace("+q(label)+",EmbeddedEvidence({"+args+"},"+
                    str(e["verified"])+","+q(d["event_timers"]["chatlinks"][label])+","+
                    q(e.get("segment",""))+","+q(e.get("kind",""))+","+str(e.get("revision") or 0)+","+
                    str(e.get("destination_verified",0))+","+q(e.get("destination_segment",""))+","+
                    str(e.get("destination_revision") or 0)+"));")
    write(out/"WikiEventEvidence.inc","\n".join(rows)+"\n")
    # Authored approaches retain their own source ages and links across
    # schedule updates. The reviewed #1319 resource snapshot may be newer.
    approaches=policy["resources"]["event_timers"]["static_approaches"]
    stamp=approaches["observed_at"]
    links=approaches["chatlinks"]
    if type(stamp) is not int or not 0<stamp<=time.time()+300:
        raise ValueError("Invalid static approach observation age")
    validate_event_links(links)
    rows=[]
    for group,name,label in EVENT_PHASES:
        args=",".join(map(q,[group,name,label]))
        destination_stamp=stamp if links[label] else 0
        rows.append("    result.emplace("+q(label)+",EmbeddedEvidence({"+args+"},"+
                    str(stamp)+","+q(links[label])+','+q("")+','+q("")+",0,"+
                    str(destination_stamp)+','+q("")+",0));")
    write(out/"WikiEventFallback.inc","\n".join(rows)+"\n")

def probe():
    # One bounded sample per unverified source; no full crawl or promotion.
    probes = [
        ("skin_acquisition", lambda: api(action="ask",query="[[Has skin::+]]|?Has skin|?Has game id|limit=2")),
        ("currency_acquisition", lambda: api(action="ask",query="[[Category:Currencies]]|?Has game id|limit=2")),
    ]
    for name, fn in probes:
        try:
            value=fn()
            if not isinstance(value,(dict,list)) or not value:
                raise ValueError("Empty probe")
            if name!="event_timers" and not value.get("query",{}).get("results"):
                raise ValueError("No semantic rows")
            print("PROBE",name,"VALID",json.dumps(value,ensure_ascii=True)[:1200],flush=True)
        except Exception as exc:
            print("PROBE",name,"FAILED",str(exc)[:300],flush=True)

def main():
    p=argparse.ArgumentParser()
    p.add_argument("--state",type=Path,default=SEED)
    p.add_argument("--generate",type=Path)
    p.add_argument("--refresh",action="store_true")
    p.add_argument("--force",action="store_true")
    p.add_argument("--probe",action="store_true")
    p.add_argument("--qualified-seed",nargs=3,type=Path,metavar=("DB","MANIFEST","VERIFIER"),
        help="project an already qualified, normalized Wiki seed without network access")
    p.add_argument("--write-state",type=Path,help="write a reviewed normalized projection for later builds")
    a=p.parse_args()
    seed=load(SEED)
    try:
        obj=load(a.state)
    except (OSError,ValueError,KeyError,TypeError):
        obj=copy.deepcopy(seed)
    # A newer checked-in seed supersedes older restored CI state.
    for name, entry in seed["datasets"].items():
        if name=="event_timers":
            obj["datasets"][name]=merge_event_baselines(entry,obj["datasets"][name])
        elif name==VAULT_FACTS:
            obj["datasets"][name]=merge_vault_entries(entry,obj["datasets"][name])
        elif name=="fractals":
            obj["datasets"][name]=select_fractal_baseline(entry,obj["datasets"][name])
        elif entry["last_success"] > obj["datasets"][name]["last_success"]:
            obj["datasets"][name] = copy.deepcopy(entry)
    if a.write_state and not a.qualified_seed:
        p.error("--write-state requires --qualified-seed")
    if a.qualified_seed:
        if a.refresh or a.force or a.probe:
            p.error("Seed projection is offline")
        database, manifest, verifier = a.qualified_seed
        subprocess.run([str(verifier.resolve()), "--verify", str(database), str(manifest)], check=True)
        obj = project_seed(obj, database)
        if a.write_state:
            write(a.write_state,json.dumps(obj,indent=2,ensure_ascii=True)+"\n")
    if a.refresh:
        days=json.loads(MANIFEST.read_text())["build_interval_days"]
        now=int(time.time())
        for name,entry in obj["datasets"].items():
            if not a.force and not due(entry,now,days):
                print(name+": fresh attempt; no network",flush=True)
                continue
            entry["last_attempt"]=now
            try:
                result=refresh(name,entry["data"])
                if name=="event_timers":
                    entry.update(merge_event_observation(entry,result,now))
                    print(name+": "+("LIVE COMPLETE" if result["complete"] else "LIVE PARTIAL; previous phases retained"),
                          len(result["timers"]),"phases",flush=True)
                    for issue in result["issues"]:
                        print("  "+issue,flush=True)
                elif name==VAULT_FACTS:
                    merged,complete=merge_vault_observation(entry,result,now)
                    entry.update(merged)
                    print(name+": "+("LIVE COMPLETE" if complete else "LIVE PARTIAL; prior facts retained"),flush=True)
                else:
                    validate(name,result)
                    entry.update(data=result,last_success=now,source="GW2 Wiki (see manifest)")
                    print(name+": LIVE VALIDATED",flush=True)
            except Exception as exc:
                print(name+": RETAINED LAST-KNOWN-GOOD: "+str(exc)[:300],flush=True)
            write(a.state,json.dumps(obj,indent=2,ensure_ascii=True)+"\n")
    if a.refresh:
        write(a.state,json.dumps(obj,indent=2,ensure_ascii=True)+"\n")
    if a.probe:
        probe()
    if a.generate:
        generate(obj,a.generate)

if __name__=="__main__":
    main()
