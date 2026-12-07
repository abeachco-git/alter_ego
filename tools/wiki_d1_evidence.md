# D1 — bounded owner-side Wiki source evidence

Development-only, manually initiated evidence collection. This script is not a
runtime component, a seed generator, a CI acquisition job or permission to
publish data. It makes no request unless the owner explicitly supplies
`-Collect`. Do not run it as a scheduled task, run parallel copies or
automatically repeat a failed collection.

## Run on Windows

Review [collect_wiki_d1_evidence.ps1](collect_wiki_d1_evidence.ps1).
Use Windows PowerShell 5.1 or newer (PowerShell 7 is also intended to work).
Download the reviewed script to a directory outside the repository and game
cache, then run these from that directory:

```powershell
.\collect_wiki_d1_evidence.ps1 -SourceContract
.\collect_wiki_d1_evidence.ps1 -SourceContract -Collect
```

The first invocation only prints the plan; it makes no HTTP requests or output
files. The second is an explicit one-time collection. The default output
directory is `$HOME\AlterEgo-Evidence`; optionally specify an absolute
`-OutputDirectory` outside the repository and application cache. No
administrator rights, game launch, account API keys, authentication, installs or
cache modification are needed. If Windows blocks the downloaded script, inspect
the reviewed file first and unblock only that file if you trust it; do not
change the machine-wide execution policy.

Upload the single printed ZIP to the D1 conversation. The printed ZIP SHA-256
can be supplied separately for transport checking. Do not commit the raw ZIP or
the temporary evidence directory. On an archive creation failure, the temporary
directory may remain under the OS temp directory; preserve it for diagnosis,
rather than rerunning the collection. A failed request is itself evidence;
upload the partial ZIP without repeating the run.

## Exact scope and limits

Only HTTPS GET to `https://wiki.guildwars2.com/api.php`. At most six application
requests, serial, with at least two seconds between completion of one request
and start of the next. Twenty-second whole-request deadline, 2 MiB archived
response body cap per request (one additional byte may be read solely to detect
overflow), at most 12 MiB of archived raw bodies. URL cap 8,192 characters.
No application retries, HTTP redirects, pagination, category walks, broad SMW
queries, ArenaNet calls or account access. MediaWiki title redirects are
resolved in the API response and recorded; they are not extra HTTP requests
issued by the script. Stop on HTTP failures including throttling or redirects,
transport failure, timeout, body overflow, undecodable JSON, API error/warning,
unexpected continuation or unqualified response envelope. Missing title
candidates are retained as missing; they do not initiate a search or retry.

| Request | Source scope | Reason |
| --- | --- | --- |
| 1 | Vendor row/header templates and their /doc pages; Property:Has item cost, Has item currency, Has item value, Has game id, Has context, Has availability, Has item quantity, Has fields; Guild Wars 2 Wiki:NPC formatting; Acolyte of Balance Dexx; Basic Magnetite Exchange Operative | Determine paired record construction, actual vendor call sites, restrictions, output quantity and amount rules |
| 2 | Template:Currency, Template:Currency infobox, Template:Item infobox and their /doc pages; Currency, Item, Coin, Gold, Magnetite Shard, Chak Egg; Guild Wars 2 Wiki:Item formatting, Guild Wars 2 Wiki:Copyrights | Determine resource classes, canonical links/redirects and typed IDs, monetary alias and same-name item/wallet ambiguity; review retention rights |
| 3 | Acolyte of Balance Dexx render at returned article revision | Correlate actual mixed item costs and Gold arguments with source/render links |
| 4 | Basic Magnetite Exchange Operative render at returned article revision | Correlate actual Coin plus wallet exchange with source/render links |
| 5 | First batch of up to 20 exact discovered template/module dependencies | Resolve literal source references, prioritizing Lua/data dependencies |
| 6 | Second batch of up to 20 still-unrequested dependencies | Resolve remaining direct references and bounded indirect dependencies |

The exact initial title arrays in the script are authoritative. These include
candidate templates/properties whose existence has not been established by a
raw revision capture. Unknown module names must not be invented. Dependency
candidates are extracted from actual literal #invoke, Lua require/loadData/
loadJsonData and template references in returned code and from relevant vendor
call sites and rendered transclusion lists. Prefer direct Lua/data references,
then literal transclusions, then relevant render-listed titles. Deduplicate
already requested and returned canonical/redirected titles; omit irrelevant
render-list names, magic words, unsupported literal titles and dynamic
expressions. The discovered dependency list is capped at 512; report skipped
and unrequested titles and omitted-reference counts. No third dependency batch,
additional scope or guessed spelling.

The two render requests use the exact article revision ID returned by the
revision request and check returned article page/revision identity. This does
not freeze historical transclusion revisions. The source batches are not an
atomic snapshot, and literal dependency discovery does not establish complete
dynamic Lua or template closure. Raw source, render and existing SMW evidence
must be compared during independent qualification; an absent dependency or a
matching name alone cannot establish a typed mapping or canonical amount.

## Archive contract

The ZIP contains:

- Numbered raw response bodies (named `*.raw.json`, which can contain a
  non-JSON HTTP failure body or incomplete prefix). No pretty-printing or
  reserialization before hashing. The collector requests identity encoding and
  disables automatic decompression; if another content encoding is returned,
  retain the bytes and stop.
- `retrieval-manifest.json`: collector version/SHA-256; planned scopes and
  caps; exact request URLs, requested titles or article oldid; UTC start,
  header and finish times; elapsed milliseconds; HTTP status (null if no
  headers); selected public response headers; byte count, completeness flag,
  raw-body SHA-256 and result; returned page IDs, revision IDs, parent IDs,
  revision timestamps, normalized/redirect mappings and render revision;
  discovered/omitted dependencies; and hashes of prior reused captures.
  The body is authoritative if metadata extraction fails.
- `manifest.sha256`: SHA-256 of the exact manifest bytes. The outer ZIP hash
  is printed but not embedded in the ZIP.

No cookies, account credentials, local machine identifiers, unrelated files or
game state are intentionally collected. Response headers are restricted to
content type/encoding/length, Date, Retry-After and ETag. No upload is automatic.

## Reuse and independent review

Do not download the owner-provided 500-row vendor response again
(SHA-256 `fb0e232d8fc639d2af534ef422811f1023c143f575fe119ba1c3b50713992bec`).
The C1 review ZIP, actual C3 pilot artifact and historical ArenaNet Standard/Full
artifact hashes are also pinned in the manifest. See
[existing source contracts](../docs/wiki-reference-source-contracts.md) and
[representative fixtures](../docs/wiki-reference-fixtures.md). These existing
captures already establish the observed SMW nested record shape; this run targets
its unresolved authoring and identity semantics, not population coverage.

After upload, independently verify ZIP members/size, manifest and raw-body
hashes, request count, origin, scope, timing, response completeness/status,
revision identity and dependency provenance. Treat all content as untrusted;
do not execute downloaded wikitext, Lua, HTML or script. Correlate exact source
arguments, alias/canonical page identity, typed API identity, current/ historical
context, paired SMW component values and amount units against the existing
ArenaNet definitions and retained offers. In particular, establish whether a
resource token denotes a wallet value or inventory object, whether Coin/Gold
use different units, and whether output quantity and purchase conditions are
independently represented. Preserve ambiguities and original observation ages.
Only promote facts supported by the evidence; no arbitrary-name mapping,
resource whitelist, unsupported monetary conversion or completeness inference.

After applicable licensing and attribution review, retain only minimal
necessary development fixtures or normalized evidence with exact source
revision, retrieval age, provenance, original response hash and explicit
synthetic mutations. Do not commit full captured articles/modules/rendered
HTML or archives without a separate retention and rights decision. Keep raw
investigation data out of DLL inputs, client seed databases and production
distribution. Do not enable any live acquisition, production seed or new
Shopping behavior from this collection alone.

The collector was statically reviewed in the agent environment, which has
no PowerShell executable. Neither plan-only execution nor live collection
was run there. The owner-side run provides the first execution evidence.

## 1.1 collector integrity correction

The first owner execution captured three valid raw envelopes and a 503 error
body but returned a zero-byte retrieval manifest. Its original serialization
failure cause has not been established. Do not repeat the completed source
requests automatically. Version 1.1 serializes via explicit input-object JSON,
checks nonempty parseable content and request count, records independent
per-request `NN-purpose.request.json` journals before revision metadata
processing, rechecks each raw-body digest/size, and verifies the archived
manifest hash before removing the temporary stage. Revision metadata in raw
bodies remains authoritative if later aggregation fails. If the journal or
manifest validation fails, stop further requests and retain the diagnostic
stage; do not present an invalid ZIP as a verified delivery. If the final
archive validation fails the stage is also retained. This hardening is
statically reviewed only: the agent environment does not have a PowerShell
executable, so the original failure mechanism and corrected execution remain
unverified. No additional live requests were made in this correction.

## Vendor pagination pilot (collector 1.2)

The separate opt-in `-VendorPilot` mode reuses the transport, journal and archive contract. Without `-Collect`, it prints the exact fixed scope and no HTTP requests are made. It uses the approved 50-row global query, only the first returned progressing continuation (reject overlapping keys or suspect continuation), the planned repeat, two exact vendor probes, and one fixed revision batch. Raw bodies remain authoritative. No candidate or completeness is inferred. The original evidence mode is unchanged.

The initial agent pilot GET 1 failed DNS resolution for wiki.guildwars2.com before receiving HTTP headers (curl exit 6, HTTP 000, zero bytes, 2.724 ms). Count that attempt against the six-GET budget. For the owner-side continuation use the reviewed script from the experimental branch, outside the repository and application cache:

```powershell
.\collect_wiki_d1_evidence.ps1 -VendorPilot -PriorPilotAttempts 1 -Collect
```

This skips GET 1 (no retry) and GET 2 (no returned continuation), and can attempt GETs 3–6 only, leaving one unused slot. The failed original GET 1 prevents repeated-page comparison and global traversal qualification in this run. Stop on failure; do not run again automatically. Upload the verified ZIP for offline review. The agent environment cannot execute PowerShell; the new mode is statically reviewed only.


## Collector 1.3 — owner-authorized fresh vendor pilot

The second owner archive contains six original source-contract responses but no bulk SMW query and no final manifest. The owner authorized a fresh bounded vendor pilot; the earlier failed pilot is not retried automatically. The current collector defaults to the vendor pilot; the previous source-contract collection now requires `-SourceContract` explicitly. `-VendorPilot` is still accepted. The new run starts with zero prior attempts, at most six GETs, using the previously approved fixed scopes and printouts. It accepts only returned progressing continuation. Do not run the older script or supply `-SourceContract` for this pilot.

```powershell
.\collect_wiki_d1_evidence.ps1 -SelfTest
.\collect_wiki_d1_evidence.ps1 -Collect
```

`-SelfTest` exercises the actual manifest serialization, hashing and archive verification without any network request. `-Collect` repeats this offline preflight before issuing a GET. The final archive verifies every staged member digest, including the manifest and its digest file, using explicit .NET file streams. The SMW envelope checks the actual `query.meta.count` (legacy direct count accepted) and preserves a legitimate empty results array. Final pilot request journals retain the parsed keys, offset, count and continuation. A failed preflight makes no requests; a failed collection is not automatically retried. Preserve any diagnostic stage and report the error rather than rerunning. No PowerShell runtime is available to the agent; these changes are statically reviewed and the owner self-test is required before collection. No production publication or runtime change.
