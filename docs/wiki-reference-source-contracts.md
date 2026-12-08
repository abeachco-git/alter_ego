# Wiki Reference — approved source and qualification contracts

Owner-approved C1 design, 2026-12-05. Investigation pinned to e5eefbb08c5afa888258a3b6792c16ff384dd37d. This specifies logical contracts, not an implemented schema, authorized live scan or qualified production dataset. Implementation and deployment gates are tracked in [roadmap](roadmap.md); evidence and mutations are in [representative fixtures](wiki-reference-fixtures.md). Existing implementation remains documented in [freshness](freshness.md) and [ownership audit](wiki-ownership-foundation-audit.md).

## Ownership and approved dataset classification

Wiki is a first-class reference source with independent AE1K Rev 1 ownership in cache/public_wiki.db. ArenaNet AE1N is authoritative for its own definitions; cross-owner associations use exact typed identities. Retain the other six owners, artwork separation and private account contracts. Live Wiki is discovery authority; ordinary reads use qualified local observations, including imported seed data, with stale-while-revalidate. Preserve all existing embedded fallback coverage; do not embed new acquisition datasets or the whole seed. Approval of intended inclusion is not proof of source qualification or distribution eligibility.

| Dataset | Disposition and benefit | Source/qualification |
| --- | --- | --- |
| Vendor offers, currency and item exchanges | Seed + on-demand refresh; Items, Skins, Shopping, reverse currency lookup | SMW offers; identities, conditions, full costs and availability; representative evidence only |
| Containers | Seed qualified relations + on-demand refresh; contents and origins | SMW contains; choice confirmed, guaranteed/random and parent mappings still need qualification |
| Skin and item acquisition | Seed qualified supplementary relations + demand refresh | SMW and bounded existing page parsing; exact typed mapping; ArenaNet unlock/recipe/reward definitions stay authoritative |
| Collections and sets | Seed qualified membership + demand refresh | SMW context and page membership; collection ID mapping and objective semantics outstanding |
| Supplementary achievement acquisition/requirements | Seed qualified Wiki-only relations + demand refresh | Distinguish requirement, reward and membership; use existing ArenaNet achievements when available |
| Event schedules and destinations | Seed + dataset refresh; Clears/Vault | Structured timer JSON; existing parser only recognizes known phases |
| Daily raid bounties | Seed + dataset refresh; forecasts | Template switches, anchors and dependencies |
| Daily/recommended fractals and scales | Seed + dataset refresh; forecasts, scale lookup | Template arrays, paired scale map and anchors |
| Vault objective facts and qualified destinations | Seed + dataset refresh; objective assistance | Scoped objective template facts, event/geography relationships; preserve authored guidance |
| Active special events | Runtime only; Achievements | Existing dated-window source, six-hour success policy |
| Weekly raid rotations | Defer seed until qualified; preserve existing compiled rotation | Underlying templates/anchor outstanding |
| Mystic Forge, miscellaneous drops | Defer until qualified | Source semantics not established |
| ArenaNet recipes/definitions, artwork | Existing owners | No duplicated definitions or image payloads |
| General article mirroring | Exclude | Not required for actionable reference |

All included datasets target compact, normalized useful facts during Wiki outages; no comprehensive crafting planner, mirrored pages or stored full acquisition paths. Normal attribution in existing THIRD_PARTY_NOTICES.txt; applicable redistribution requirements remain a distribution gate, addressed proportionately when enabling datasets, not a broad C1 research blocker.

## Owner-approved freshness and acquisition coordination

| Dataset | Success interval | Failure retry |
| --- | --- | --- |
| Vendor offers/exchanges | 30 days | 24 hours |
| Containers | 30 days | 24 hours |
| Collections/sets | 30 days | 24 hours |
| Skin/item acquisition | 30 days | 24 hours |
| Event schedules | 7 days | 24 hours |
| Raid/fractal rotations | 7 days | 24 hours |
| Vault reference facts | 7 days | 24 hours |
| Active special events | 6 hours | 1 hour |

These are target runtime policies, not claims that the code already implements them. Wiki bulk seed every 30 days; ArenaNet Standard default and Full optional every seven days. Schedules, budgets, publication and success/coverage evidence are independent; no matching generation date required.

C2a reuses RefreshPrimitives.h (TimedEligibility, RetryUntil, stagger), RefreshEngine.h (ClaimIds, coalescing, release, retry restoration), AutoRefreshPolicy.h (account/automatic admission, manual intent and view demand), BackgroundWorkers.h (cancellation and unload), ApiActivity.h (already separates Wiki and ArenaNet traffic) and PublicCatalogCache.h timing wrappers. WikiFreshness::Due has different retry behavior; consolidate only with equivalence tests, not a mechanical substitution. Existing Wiki event busy/status and WikiImage metadata worker admission are overlap candidates; artwork policy remains independent. Registry currently keys dataset+uint32; use exact typed source/dataset/entity or scope keys without hashing names into fake game IDs. Preserve existing public/manual/keyless admission, cancellation and idle policy. A paused/cancelled-before-transport claim is not a failed attempt. Independent Wiki budget must not block ArenaNet, and vice versa. No second freshness engine, unconditional polling, render I/O or new work while idle outside authorized policy.

Distinguish bounded dataset discovery, selected-entity relationship refresh and dependent identity resolution. Ordinary browsing/filtering hundreds of items/skins must not initiate one request each. Meaningful selection/explicit demand, batching, bounded request and response limits, coalescing and cooldowns are mandatory. A seed with qualified recent facts satisfies demand. A rotation mismatch may trigger earlier bounded revalidation subject to cooldown/coalescing; no repeated per-frame attempts. Source revisions may reverify an unchanged directly sourced scope only if previously qualified, exact source identity and all material dependencies are unchanged; source modification time is not observation time. SMW query hash is not a revision token. Avoid two requests for already-small datasets when one is cheaper.

## Source contracts: SMW

GET https://wiki.guildwars2.com/api.php with action=ask, format=json and URL-encoded query. Exact tested queries:

```text
[[Sells item::Chest of Raider's One-Handed Weapons]]|?Sells item|?Sells item.Has game id=Item ID|?Has vendor|?Has vendor.Located in=Location|?Has vendor.Has availability=Vendor availability|?Has availability=Offer availability|?Has item quantity|?Has item cost|?Has vendor section|limit=20
[[Contains item::Assaulter's Blade]]|?Contains item|?Contains item.Has game id=Item ID|?Has contained item quantity|?Has contained item chance|?Has contained item notes|?Has availability|limit=20
[[Is part of collection::Bioluminescence]]|?Has context|?Has game id|?Is part of collection|?Is part of collection.Has game id=Collection ID|?Has skin|?Has skin.Has game id=Skin ID|limit=20
```

Validate query.printrequests labels/types/keys, query.results keyed by exact source fulltext/subobject, printout arrays, namespace/existence, bounded IDs and values, query.meta.count/offset, warnings/errors and top-level query-continue-offset. Follow returned continuation only within approved scope/budget; detect duplicate/conflicting identities, repeated/nonprogressing offsets and scope drift. No continuation and count consistency are necessary but not sufficient proof of authoritative complete coverage. Missing fields, explicit empty arrays, malformed data, explicit qualified empty scope and unknown coverage are different. Redirects require qualified canonical page identity; display names are not IDs. Do not zip independent chained arrays. Subobject ordinals may change with edits; preserve exact source evidence and semantic relation identity, canonicalize unordered costs, distinguish independent conditional offers and avoid false changes from reordering.

Vendor: exact offer/source scope, sold item and vendor page refs, independently reported vendor and offer availability, positive quantity, complete paired cost components, section/conditions and locations where present. _num game IDs/quantity; _rec costs contain nested _txt item arrays for Has item value and Has item currency. Components within one offer are AND; offers are alternatives. Coin units require qualified mapping. Validate amount syntax and currency/item typed identity; retain unresolved cost reference. Missing vendor location/status for portable exchange is not proof of historical or current vendor. Retain source-reported historical offers when useful, not archived prices/versions/previous payloads. Distinguish current, historical, unknown independently. Never infer coordinates. Forward item→offers, reverse vendor/currency/item→offers. Five sample offers for 86151; all five current offers, two physical vendors current, three portable exchanges with absent vendor status/location; reordered costs equivalent.

Container: exact parent source page/subobject and child page/typed identity, quantity text, explicit selection/chance and optional notes/availability. Sample parent Chest of Raider's One-Handed Weapons#contains29, child Assaulter's Blade 85825, quantity "1", chance "Choice"; parent 86151 supported by independent vendor sold-item page observation, not directly provided by container response. Choice is not guaranteed. Random/guaranteed shapes and quantity variants require additional qualification; no inferred probability. Forward parent→contents and reverse child→origins. A child-filter response is not complete parent contents.

Collections/sets: exact member page and Has context, numeric ID only within confirmed type, collection/set page and independent mapping to ArenaNet achievement when supported. Sample 20 rows (15 Skin, five Item), continuation 20, every Collection ID empty; Luminescent Boots Skin item 67798 and multiple armor skin IDs. Membership does not imply required objective, objective ordinal or unlock. Preserve distinct typed relations; no joining by guessed title or pairing independently returned arrays. Forward/reverse membership; unknown association is not missing membership. Set identity and supplemental achievement semantics require qualification. Preserve ArenaNet default skin/unlock, recipe and typed reward associations via AcquisitionQuery.h; Skinventory shopping uses Commerce evidence, not assumed Wiki purchasability. WikiImage's legacy text acquisition/set/vendor parser and WikiMetadataCache remain usable until equivalent qualification and UI coverage; do not treat guessed name page search as typed evidence.

## Source contracts: existing reference datasets

The owner supplied one batched MediaWiki GET action=query, format=json, formatversion=2, prop=revisions, rvprop=ids|timestamp|content, rvslots=main, redirects=1, six titles. Validate exact requested page identity or qualified redirect, namespace, revision and content slot, no missing/invalid page or API errors. Existing action=parse and raw JSON/wikitext/rendered-table fallbacks remain usable when qualified. No page revision can certify an unobserved dependency or partial parse.

| Page | Page ID / revision | Contract |
| --- | --- | --- |
| Template:Daily Raid Bounties | 412854 / 3222810 | Enumerate ordered switch columns and modulo, verify contiguous sets and date anchor/current membership |
| Template:Daily Fractal Schedule | 200492 / 3222797 | Enumerate ordered daily sets and declared cycle |
| Template:Daily Recommended Fractal Schedule | 227687 / 3222811 | Enumerate ordered sets/tier slots; align with daily sets and scale map |
| Template:Fractal info | 276231 / 3195627 | Bidirectional scale/name mapping, supported tiers and bounds; reject incoherent duplicates |
| Widget:Event timer/data.json | 386688 / 3217039 | Discover groups/categories/segments and bounded sequence steps; independently qualify schedule and destination |
| Wizard's Vault/List of objectives | 368905 / 3218121 | Scoped objective template rows, period/track/title/reward, optional ID, supplemental requirements |

Raid source has four 6/12-day columns; fractal sources 15 triples, scales 1–100, four scales/name. Current parsers and ClearsRotation.h/FractalScales.h use fixed sizes and compiled normalized caches. Qualify actual shape, dependencies (day of year index not retrieved), resets and anchors; preserve unique current ArenaNet membership reconciliation and suppress ambiguous forecasts; no silently truncating new shapes. Immutable snapshots and derived-cache invalidation after publication; no changed presentation. Weekly raid effects retain the authored eight-wing order and anchor via the generated fallback; live source remains deferred.

Event source contains 45 groups/151 segments, including non-event and downtime phases; 103 links/89 chatlinks. Existing WikiEventInterpreter.cpp uses 27 registered phases, checks bounded step duration and references, daily cycles; extend discovery separately from classification/presentation, preserve unknown supported observations without automatically showing all phases. Exact group/segment/name/source, schedule kind and source revision, independently qualified optional chatlink/location and ArenaNet geography timestamps; no inferred waypoint/teleport. Internal version v5.4 does not establish every minor change. Existing source/phase merge, partial retention and embedded baseline in WikiEventStore/WikiEventCache remain canonical. Unsupported schedule semantics do not become valid timers.

Vault objective page: 128 rows, 13 explicit IDs, 12 distinct values. ID 276 is shared by Castora and Janthir enemy objectives. Qualify period/track/title/reward/optional ID against ArenaNet definitions; do not collapse variants, infer entitlement or assume Special coverage from Daily/Weekly headings. Source explicit expansion facts and qualified event/geography links supplement ArenaNet; independently authored destination advice is not replaceable by mere membership. Current HTML parser and four expansion facts remain fallback. Recognize newly qualified labels without guessing expansions.

## C2c consumer integration

The existing event interpreter now separates exact segment discovery from the 27-phase presentation registry; unsupported schedule semantics retain independently qualified identities and destinations but are never admitted as timers. Runtime maintains independent destination evidence (original age, segment, revision and origin), retains previously qualified locations on omission, and persists normalized discovery from the same bounded event response. Existing immutable classified snapshots and authored approaches remain the presentation interface. Writable Wiki Rev 1 opens transactionally upgrade the exact prior layouts. The current layout adds positive timer and destination classification separately from retained discovery. A malformed segment with a duplicate exact source name still blocks classification for that observation. Startup and fallback projection retain qualified neighboring facts and independently aged earlier evidence. The native build adapter and runtime use the same exact destination qualification for the 27 classified fallback phases. Destination-only observations retain prior timer and schedule age; ambiguous/unclassified destinations cannot enter the embedded registry. C2a's seven-day interval applies to runtime events. C3 seed publication remains excluded.

Raid/fractal and Vault reference reads use immutable Wiki snapshots published after durable normalized storage. Each approved consumer page has a separately coalesced, bounded exact-page acquisition through the existing Wiki lane, seven-day complete-scope eligibility and 24-hour actual-attempt retry; view departure or unload cancels authority, including admission-queue and pacing waits and the last pre-transport check. Partial facts retain their own revision and observation age. Conflicting newer rotation facts suppress unsupported forecasts without deleting the last coherent table; independently qualified scales remain usable. Exact contextual Vault facts are supplementary to ArenaNet's actual objectives and never imply entitlement. Optional malformed IDs remain unresolved.

The documented Day of year index semantics skip February 29 in non-leap years and reset annually ([template documentation](https://wiki.guildwars2.com/wiki/Template:Day_of_year_index)). This does not qualify the current raw dependency revision or actual transclusion/index expression. Neither runtime nor the build generator may advance complete fractal schedule coverage or promote changed rotations without that evidence. Legacy CI-restored fractal state without qualified dependency provenance cannot supersede the reviewed checked-in fallback; retain its original age and actual attempt history. A raid rotation can requalify only when its exact current ArenaNet membership confirms the existing ordered cycle/UTC anchor; a new cycle remains gated. Existing fallback forecasting remains labeled unverified and available when no contradictory evidence exists. No new production source or bulk acquisition authorized.

## Exact existing embedded fallback inventory (preserve)

Audited checked-in assets/reference/wiki/manifest.json and rotations.json, tools/wiki_resources.py generated outputs and consuming headers/source. Existing four enabled datasets:

| Capability | Baseline and generated interfaces | Consumer |
| --- | --- | --- |
| Daily raid bounty forecast | raid_bounties: four columns, twelve normalized days (two six-day cycles repeated); WikiRaidBounties.inc | ClearsRotation.h / Clears.cpp |
| Daily and recommended fractal forecast | fractals: 15 sets, three daily names and three recommended scale/name pairs each; WikiFractalSets.inc | ClearsRotation.h / Clears.cpp |
| Fractal scale/tier lookup | same fractals snapshot: scales 1–100; WikiFractalScales.inc | FractalScales.h / Clears.cpp |
| World boss/meta start times and destinations | event_timers: 27 phases, start lists and source chatlinks, metadata/evidence and fallback outputs WikiEventTimers.inc, WikiEventMetadata.inc, WikiEventEvidence.inc, WikiEventFallback.inc; WikiEventPhaseIdentities.inc exact mapping | WikiEventCore, WikiEventStore, Clears, VaultAssistance |
| Vault explicit expansion access | vault_objective_facts: four original baseline rows; WikiVaultObjectiveFacts.inc (per-fact original observation age) | VaultObjectiveFacts.h / Clears.cpp |
| Weekly raid modifiers | same authored eight-wing order, Monday 08:30 UTC, anchor 2026-05-18 and next-wing offset; WikiWeeklyRaidModifiers.inc generated from manifest, live source disabled | WeeklyRaidModifiers.h / Clears.cpp Emboldened and Call of the Mists |
| Authored Vault assistance | Training, Gather, MetaRaw, MatchRaw in VaultAssistance.h: training/hero challenges, gathering/fishing/home/guild, regional events and meta approaches including unscheduled chains, world bosses, group events, defiance/dodge/combo, jumping puzzles, mini-dungeons, rifts, regional enemies and renown hearts; exact existing notes, links and alternatives | VaultAssistanceUI and Clears |

Exact 27 event labels: Svanir Shaman Chief; Megadestroyer; Fire Elemental; The Shatterer; Great Jungle Wurm; Shadow Behemoth; Claw of Jormag; Inquest Golem Mark II; Tequatl the Sunless; Battle in Tarir; King of the Jungle; Dragon's Stand; Path to Ascension; Maws of Torment; Forged with Fire; Aetherblade Assault; Kaineng Blackout; Gang War of Echovald; Battle for the Jade Sea; Wizard's Tower; Defense of Amnytas; Of Mists and Monsters; A Titanic Voyage; Hammerhart Rumble!; Secrets of the Weald; Shackles of the Ancients; Depths of Cruelty.

C3 freezes the qualified normalized state retrieved from the verified #1319 Actions archive. It preserves the five shipped Vault expansion facts, including Janthir, and the original event and raid verification evidence. Static approaches have independent provenance in the resource manifest. All 11 outputs match #1319 offline.

The manifest's skin_acquisition, currency_acquisition, weekly_raid_rotations, specialization_descriptions and festival_reference entries are disabled as generated datasets; do not mistake them for existing generated fallbacks. Active special events are retained runtime dated observations, not embedded current-event data. Existing fixed artwork, raid encounter aliases/catalog, ArenaNet data and application logic remain outside this migration; preserve all functional behavior. C2c establishes generated fallback interfaces for existing coverage only, preserves authored assistance even where new structured information is less capable, preserves original observation ages, and verifies equivalent coverage before retiring any mechanism. C3 generates those same fallback scopes offline from qualified normalized reference data, not a complete embedded seed. No newly introduced vendor/container/collection/set/general item acquisition embedded copy. Eventually remove ordinary DLL build's live Wiki dependency only after verified offline equivalence; any reduction requires explicit owner approval.

## Qualification and persistence

| Observation | Acceptance |
| --- | --- |
| Qualified complete | Add/replace qualified facts and advance applicable success/coverage |
| Qualified partial | Add/replace individually supported facts; retain missing prior fields and ages, no complete-scope advance |
| Explicitly empty | Accept only when source proves authoritative intended scope and absence; SMW removal/empty gate still open |
| Unavailable, invalid or cancelled | Keep prior content/success/coverage; actual attempted transport follows approved cooldown; cancellation before transport is not an attempt |
| Qualified fact with unresolved ArenaNet association | May be seed-eligible if useful and source itself qualified; retain exact Wiki identity/candidates and separate mapping state |
| Ambiguous or insufficiently qualified observation | Not automatically distributable; never overwrite qualified mapping or invent ID; keep minimal host qualification evidence |
| Authoritative removal | Explicit qualified removal/availability or independently qualified newer replacement scope with established removal semantics; until established no absence-based deletion |

Historical availability is a useful current source fact, not a version archive. Retain explicit source-reported historical routes; unknown/missing is neither historical nor deletion. If one record stamp covers several fields and incomplete update loses facts, preserve prior record and stamp; independent field/relation times only where materially useful. Keep attempts separate from success, scope coverage and source revisions. Share portable parsers, validators, writers and typed merge between runtime and host. Indexed forward/reverse queries; independent cross-owner transactions, no extra owner or duplicate full paths. Host detailed observation evidence, manifests and difference reports stay host-only; lightweight client metadata only. Use Package B StageSeedRefresh, typed merge, owner-specific verifier, archive/checksum and publication recovery; newer qualified local observations win. No production schema or acquisition implemented here.

## Evidence and cost

Four owner-run responses on December 5, 2026 in wiki-audit.zip (SHA-256 1b16de4d10954d4a3b1467adab1d56060c40bc90d59ffcdde7aedeee4988a193), independently parsed offline. Vendor 7913 bytes, 5 rows, HTTP 200, 0.715591 s end-to-end (SMW 0.165094 s); container 1518 bytes, 1 row, SMW 0.045134 s; collection 11960 bytes, 20 rows continuation 20, SMW 0.041962 s; revision batch 120526 bytes, six pages, no continuation. Total 141917 response bytes. Other end-to-end timings unavailable. These are not production cost/throughput or normalized storage measurements. See representative reduced source fixtures; no additional Wiki requests.

## Outstanding qualification and assigned gates

- C2a: bounded request scopes, source-specific limits/backoff and admission; source-specific completeness/error/empty contracts (no authoritative SMW absence without evidence); shared freshness equivalence, typed claims and cancellation.
- C2b: qualified identities/redirects, collection achievement associations and set semantics; guaranteed/random container shapes, currency units, ambiguity and exact typed associations; source-specific removal and merge regression. Unresolved facts and unqualified observations must remain distinct. Use existing fixtures and defer unproved behaviors rather than inventing evidence.
- C2c: rotation anchor and template dependencies, complete dynamic discovery/classification, contextual duplicate Vault IDs, actual consumer and fallback equivalence. Weekly raid rotation source remains deferred until qualified.
- C3: explicitly authorized bounded pilot before bulk enablement; cap requests/pages, serial pacing, stop on throttling and respect cancellation; measure actual elapsed time/bytes/coverage, pagination stability, rate limits, retry budgets, normalized size and compressed archive size. No assumption that 500 rows is optimum or production coverage. Complete source-specific gates not resolved earlier, applicable notices/redistribution requirements, offline/independent seed validation and actual dependency isolation. No production source enabled solely because classification approved. No pilot authorized in C1.
- E: integrated production qualification and authorized deployment under existing release gates, no repeated unnecessary scans.

Regression targets: actual shape and synthetic mutations in [fixtures](wiki-reference-fixtures.md), malformed/warning/empty/partial responses, availability and costs, source/identity conflicts, explicit qualified absence, retained original age, independent source failure, claim release/restart cooldown/manual retry, bounded browsing, forward/reverse query correctness, seed import priority, embedded offline equivalence, changed rotations and unsupported anchors, new event classification and duplicate Vault variants. Extend tests/clears_rotation.cpp, tests/vault_assistance.cpp, tests/section_refresh.cpp, tests/auto_refresh_policy.cpp, tools/test_wiki_resources.py and tests/public_seed_regression.h as appropriate. C1 fixtures are evidence, not executed production regressions.

## Retained earlier exploratory SMW evidence

The following preserves the useful original handoff measurements, shapes and limitations. The earlier broad scan bodies and exact full filter have not been independently recovered; targeted examples above now independently establish vendor and choice response shapes, but random containment remains exploratory. This evidence is not approval of full-catalog access.

## Evidence and provenance

The owner supplied live Semantic MediaWiki (SMW) action=ask JSON samples during the December 5, 2026 design discussion. The vendor samples below were re-parsed from the original supplied files, not estimated from screenshots. Original supplied filenames/hashes are for identification, not repository paths. The large payload need not be committed to the repository; use minimal representative fixtures.

| Supplied file | Bytes (including supplied formatting) | SHA-256 |
| --- | ---: | --- |
| Pasted text(10).txt | 12761 | c545314ff2c5a96d450aaa4449178d5ed2e741458cd1736884abe8eeb1b3fcb5 |
| Pasted markdown.md | 583868 | fb0e232d8fc639d2af534ef422811f1023c143f575fe119ba1c3b50713992bec |

The second file is a JSON response in a Markdown fence; the first is raw JSON. Both had a nonfatal main warning about unrecognized parameter utm_source. Do not send tracking parameters. Do not equate a nonfatal warning with a complete successful observation; qualify transport, structure, pagination and scope independently.

## Previously discussed targeted relationship cases

These are the design-discussion findings already recorded in the roadmap; the original targeted JSON bodies were not available for independent re-parsing in this handoff. Treat them as leads and reconstruct minimal fixtures only after checking the actual payload/source.

- Assaulter's Blade (85825): explicit container choice relation; preserve the exact item ID and choice/guarantee distinction.
- Chest of Raider's One-Handed Weapons (86151): five vendor offers were observed; retain separate offer identities and the 150000 copper + 250 Magnetite Shards cost components as jointly required costs.
- Glorious Raiders Cache: random containment; do not equate a possible drop with a deterministic unlock.
- Broad container response: earlier discussion established paginated container relationship output, but bulk coverage, exact parent-item identity, quantities, guaranteed versus choice versus chance, and deletion/completeness semantics still require source qualification. Do not invent a schema based on a single example.

## Vendor bulk query — verified response findings

The endpoint under investigation was https://wiki.guildwars2.com/api.php (action=ask, JSON). The 10-result response had continuation offset 10, query meta count 10, offset 0 and reported server query time 0.148579 seconds. The 500-result response had continuation offset 500, count 500, offset 0, reported query time 6.265515 seconds, and query hash 543a50b3717d34b988c4d15f45dca59b. These are server-reported query times, not end-to-end timings, sustained throughput or an estimate of full-catalog cost.

The following printout specification reconstructs the useful part of the larger query from its returned printrequests; the original full request URL and filter expression were not independently recovered. Verify exact query syntax/filters before using it. Use URL encoding rather than concatenating unsafe inputs.

```text
?Sells item
?Sells item.Has game id=Item ID
?Has vendor
?Has vendor.Located in=Location
?Has vendor.Has availability=Vendor availability
?Has availability=Offer availability
?Has item quantity
?Has item cost
?Has vendor section
limit=500
offset=0
```

SMW result objects are keyed by exact subobject identity, e.g. `"Assassin"#vendor1` through `#vendor3`. Each contains printouts (arrays), fulltext, fullurl, namespace, exists, displaytitle. In printrequests, page-valued fields are _wpg, IDs and quantities are _num, availability/section are _txt, costs are _rec. Chained properties use mode 4. In the first response both direct offer and chained vendor availability had the identical label "Has availability"; this obscured which value came from which relationship. Explicit distinct labels in the larger response resolved that collision.

| Observation in 500-result page | Count |
| --- | ---: |
| Offers (SMW subobjects) | 500 |
| Distinct vendor page references | 23 |
| Distinct sold-item page references | 430 |
| Distinct returned game IDs | 431 |
| Current vendor AND current offer | 441 |
| Current vendor BUT historical offer | 59 |
| Exactly one game ID (all offers) | 441 |
| Missing game ID (all offers) | 58 |
| Multiple game IDs (all offers) | 1 |
| Exactly one game ID (current offers only) | 412 |
| Missing game ID (current offers only) | 28 |
| Multiple game IDs (current offers only) | 1 |
| Distinct sold-item page references among current offers | 414 |
| Offers with multiple cost components (all / current) | 177 / 164 |
| Total cost components | 723 |
| Rows lacking quantity / cost | 0 / 0 |

These counts cover only a single page, not the Wiki as a whole. No population extrapolation. The final key in this page was Adisa#vendor37. Pagination must use the returned continuation, detect repeated/nonprogressing offsets, and never treat this page as full coverage.

All 500 vendor availability values were Current, but 59 corresponding offers were Historical. Filtering or qualifying only the vendor would therefore admit obsolete offers. Do not silently treat missing availability as Current; preserve independent vendor and offer states. Multiple location references may exist, and a page/location is not by itself proof of a particular in-game vendor ID or coordinate.

## Representative field shapes (abbreviated projections of actual observations)

These deliberately omit unrelated fullurl/namespace/displaytitle fields and nested metadata on some examples; not full wire fixtures.

Historical offer example: `"Assassin"#vendor1`, sold item Child's Trick-or-Treat Bag, ID 67389, vendor Current, offer Historical, quantity 1, cost 10 Piece of Candy Corn, section General, two location refs (Trader's Forum and Village of Smokestead). Distinct subobjects on the same page must not be collapsed.

Current multi-component offer: `"Gravedigger" Fim#vendor1`, Petite Statue of Joko the Immortal, ID 85826, quantity 1, Pact Vanguard, both availability values Current. Its actual nested cost field is:

```json
[
  {
    "Has item value": {"label":"Has item value","key":"Has_item_value","typeid":"_txt","item":["50000"]},
    "Has item currency": {"label":"Has item currency","key":"Has_item_currency","typeid":"_txt","item":["Coin"]}
  },
  {
    "Has item value": {"label":"Has item value","key":"Has_item_value","typeid":"_txt","item":["625"]},
    "Has item currency": {"label":"Has item currency","key":"Has_item_currency","typeid":"_txt","item":["Volatile Magic"]}
  }
]
```

Interpret nested records without flattening or losing currency/value pairing. Values are text arrays here, unlike numeric game IDs/quantities. Validate exact bounded nonnegative quantities and currency/item identity, normalize Coin units only with qualified evidence, and preserve raw evidence for unresolved cost types. Treat the cost list for one offer as AND, subject to source qualification.

Missing ID: Abella#vendor2 offers Bell Pepper, Item ID [], quantity 1, cost 6 Karma, current vendor/offer. Abella#vendor10 refers to the same exact sold-item page and returns [12235]. Across this particular page, all 28 current offers missing an ID had a single candidate ID elsewhere for the same exact fulltext reference (including any observed candidates from the page). This is a promising identity reconciliation approach, not proof of correct resolution: verify exact canonical page identity/redirects, unambiguous qualified item mapping and ArenaNet evidence; do not join on guessed display names or propagate historical/ambiguous mappings. Never claim the 28 are already resolved.

Ambiguous ID: Acolyte of Balance Dexx#vendor3 offers Local Writ of Renown with Item ID [102833,105849], quantity 1, cost 1 Leyspring Hollows Renown Token; both availability values Current. Do not choose the first ID or duplicate the offer to both items without independent qualification. Retain unresolved evidence and both candidates.


## Structured reference persistence (C2b)

Owner clarification: qualify independently meaningful fields and links, not entire records. A bounded, exact source-anchored relationship can be useful without a numeric ID, cost list, availability, location or optional fields. A malformed adjacent row or descriptor does not invalidate qualified neighboring rows/fields. An unknown envelope, API error or unqualified warning still cannot establish trustworthy evidence. Missing or malformed fields are not removal authority, and do not restamp previously qualified values.

- `WikiReferenceStore` and `WikiReferenceParser` are canonical compiled portable implementations in `ae_wiki_data_core`. `WikiDatabase.h` exposes the classified connection without runtime workers; `WikiCacheSchema.h` is the existing runtime owner adapter. The C2a typed scope and qualification helpers are extracted without changing registry behavior. Existing ArenaNet `AcquisitionQuery` and legacy WikiImage/metadata consumers remain unchanged.
- `wiki_relationship` stores exact typed endpoint page references, numeric mappings only when independently qualified, source subobject key, source observation and separately aged endpoint associations. The candidate table retains ambiguous numeric evidence without creating candidate links. Older qualified mappings survive incomplete/conflicting evidence with original age; newer ambiguity is separately observable. Cost references preserve exact source text, amount, source key, optional independently proven item/currency mapping and separate mapping age. No ArenaNet definition copies, raw SMW response, history log, or additional embedded source data.
- `wiki_relationship_fact`, `wiki_relationship_cost`, and `wiki_relationship_location` retain individual evidence and age. Costs within a qualified complete list are jointly required; alternatives stay separate. Partial cost lists are not totals. A newer partial update may preserve older components with their old ages and lose complete-list qualification if values change. A newer fully qualified list for an identified offer can replace its components only when every retained incoming component was observed at or after the list timestamp, no later than the relationship observation, with coherent source provenance. A newer recheck of an unchanged component can retain an earlier valid list timestamp; independent mapping ages are not cost-list proof. Inconsistent staged completeness markers are downgraded without discarding independently valid component facts; older staged lists cannot remove fresher components. Current/Historical/unknown offer and vendor availability remain independent. Choice container semantics are explicit; container quantity is source text, not a probability or guarantee. Vendor quantities and cost amounts accept unambiguous integral formatting (including ordinary grouped commas and surrounding whitespace); ID rules remain exact.
- Subobject ordinals are provenance, not global semantic IDs. Reconcile identical complete semantic offers and unordered cost components first across a batch; identical partial evidence is reusable only at the same exact source key. Compatibility of incomplete observations is not semantic identity, even after other alternatives have matched. A singleton at the same source key may update independently qualified existing components without adding a new partial component to a nonempty prior list; a disjoint or competing partial row stays separately qualified, with unknown compound completeness. Separately retained source rows are not proof that their offer identities are distinct. A new complete list with overlapping evidence may replace a uniquely identified older list under the independent age/provenance gate. Never form a compound by unioning partial rows; retain both prior evidence and the independent incoming observation and report conflicts when competing evidence is recognized. Do not infer retirement from omission, or authoritative scope coverage from a final page.
- `ByEndpoint`, `ByCost`, `ByCostReference` use indexes and return owned data from coherent read transactions. Typed item/skin/currency IDs never collide; unresolved relationships are discoverable by exact Wiki page/reference. `AssociateEndpoint` / `AssociateCost` accept only separately qualified exact identity proof from the caller, never a guessed name join. A dependent mapping's timestamp is not the price or membership age.
- `MergePortable` validates a staged classified Wiki database and reconciles typed rows in bounded groups and one destination transaction. Preserve newer local fields and original source ages. Local attempts are not imported; the scope age table distinguishes newest qualified observation, coverage and local attempt. Current targeted SMW evidence has no authoritative complete/empty/removal scope gate; coverage remains zero. Host packaging, distribution manifests and reporting belong to C3 and not this runtime library.
- Supported targeted sources: vendor sold-item query with paired nested cost components, container child query and source-supported choice semantics, and exact collection membership with separately typed Skin/Item context. Direct page-valued `Has skin` references on an exact Item-context collection member are independently qualified as supplementary item-to-skin associations. They retain each exact source collection context independently (including across staged batches with identical endpoint pages), exact page links and independently verified IDs; the chained skin-ID array is never paired by position. These associations do not imply unlock methods or requirements. The relationship vocabulary reserves set, other supplementary acquisition and achievement requirement/reward semantics, but no unqualified parser or writer is enabled for them. Collection IDs/chained skin arrays do not establish paired achievement/objective/unlock mappings; random/guaranteed container probability/selection, unsupported quantity and conditional offer semantics, exact aliases/redirects, and complete/empty/removal authority remain explicit qualification gates. Legacy text acquisition remains available. No broad live investigation or production seed admission follows from these offline tests.


## C3 pilot and seed eligibility

The owner approved one bounded development pilot. It requests one batched MediaWiki revision response for the six exact source pages above and the Day of year index dependency, then at most two pages of 20 rows for each of the three exact C1 SMW scopes. The command caps the run at nine requests, keeps one request in flight, waits at least two seconds between requests, enforces a 20-second and 2 MiB ceiling per response and performs no automatic retry. It stops the pilot on access denial, throttling, a transport failure or exhausted budget, and stops an affected scope on invalid or repeated continuation while retaining independently qualified neighbors. HTTP status, elapsed time and response bytes, qualified and rejected rows, missing typed endpoint/cost mappings and pagination are reported as host evidence. Absence and final pages carry no retirement authority. The index page revision by itself does not qualify the source dependency expression or changed coherent fractal cycles.

The development archive includes only normalized linked facts, exact source identities, typed values and original observation ages. Free-form containment notes or conditions, source markup and page bodies stay out of the archive. Source pages, histories and applicable copyright notices are identified in THIRD_PARTY_NOTICES.txt. The Wiki terms distinguish original contributor material available under GFDL from ArenaNet/NCSoft material retained under their separate rights. Before first public redistribution, Package E must confirm the actual dataset selection and compilation are eligible under the applicable terms and fulfill any source, attribution and license obligations. Pilot transport approval does not approve public distribution.


The completed pilot confirmed five bounded successful requests and actual continuation from offset 0 to 20 for the collection scope. It observed the raw Day of year index revision `2631702`; that identifies the dependency page but leaves its current call-site/index semantics unqualified. The live pilot also confirmed raid revision `3222810` and exact page ID. The matching C1 source response (SHA-256 `b4af867316c95aaf5e5e2ff7cc025e854584157a3fd860fdce4fc6e00c8f9671`) was replayed offline after correcting the separate encounter-link parsing. All 36 ordered source facts were recovered with the pilot recheck age. No complete coherent raid or fractal forecast was admitted from this evidence. See [C3 measurements](development-status.md#package-c3--wiki-seed-generation-and-integration).

### Cost association evidence after Package D audit

The retained SMW vendor record is a paired amount and exact text token, not a typed ID. Neither an ArenaNet display-name match nor a matching Wiki title alone establishes the token identity. Preserve per-offer `AssociateCost`; independently qualified contract-wide token evidence can enter through `AssociateCostToken` with exact typed ID, actual observation age and proof source. Existing mapping columns persist that provenance; merge may reuse explicit token proof for the same exact token only when stored typed associations agree. A conflicting mapped identity prevents reuse. Seed imports retain the proof and original economic age; no embedded currency/material whitelist and no new schema. Offline fixtures use the actual captured vendor record plus labelled synthetic independent identity evidence; they do not establish actual new token mappings. New bounded source qualification is an explicit outstanding gate. No catalogue-wide live discovery or Shopping identity requests.

### D1 reviewed cost evidence (development; source gates remain open)

Retained vendor records use textual nested resource references. Indexed [vendor table row documentation](https://wiki.guildwars2.com/wiki/Template:Vendor_table_row) and [NPC formatting](https://wiki.guildwars2.com/wiki/Guild_Wars_2_Wiki:NPC_formatting) describe multiple costs and copper-denominated Coin. [Magnetite Shard](https://wiki.guildwars2.com/wiki/Magnetite_Shard) and [Research Note](https://wiki.guildwars2.com/wiki/Research_Note) describe wallet resources and their same-name grant items; [Chak Egg](https://wiki.guildwars2.com/wiki/Chak_Egg) distinguishes item 72205 and [Obsidian Shard](https://wiki.guildwars2.com/wiki/Obsidian_Shard) identifies item 19925. The recovered historical ArenaNet catalogue corroborates the typed IDs but is not a current split-owner seed. The local Wiki host did not resolve and the direct revision request was inaccessible through the web reader. Indexed documentation is not a fresh revision capture and does not qualify all custom or historical template variants. In particular, Gold must remain unresolved absent independently qualified denomination semantics. No new experimental live scan succeeded.

Reviewed development replay can explicitly supply a bounded cost-identity observation alongside the vendor observations, using a separately verified and digest-pinned ArenaNet standalone database. See the tool inventory for the exact input. This is an operator-reviewed evidence admission adapter, not an automatic name or revision interpreter. Exact offer evidence requires vendor, sold-item page, cost source key and amount; broader token evidence requires independent contract-wide proof. The adapter corroborates the typed ID and canonical name, rejects unsupported units, isolates malformed records and contradictory associations, and retains the original economics and ages. No client-side raw data, new owner, automatic retrieval or catalogue is added. Seed import propagates consistent global proofs to cached offers not included in the seed. Contradictory stored typed identities suppress global token interpretation in consumer projections while preserving raw prices and independent contextual proof.

The automated source-template/redirect/dependency interpretation, qualified noncanonical amount units, current split-owner coverage, selected-entity dependent live qualification and production evidence admission remain outstanding. The reviewed development input is not proof of full live source qualification, redistribution eligibility or a production seed.

### Local contextual qualification (D1 continuation)

The indexed [vendor table row contract](https://wiki.guildwars2.com/wiki/Template:Vendor_table_row) documents named exchange resources, simultaneous components and an exact item ID override for sold items. [NPC formatting](https://wiki.guildwars2.com/wiki/Guild_Wars_2_Wiki:NPC_formatting) explicitly defines Coin amounts as copper. The retained actual 500-row response includes independently typed items sold by the same vendor as cost references (Acolyte of Balance Dexx #vendor14–18 and other current offers). The shared local qualifier requires an exact same-vendor current sold-item witness and corroborating ArenaNet identity, or the documented literal Coin convention with corroborating native currency identity. Known alternate exact item/currency names and conflicting aliases veto inference. This does not qualify arbitrary names, plural variants, Gold denomination, overlapping wallet/grant items, historical/custom source variants or catalogue-wide completeness. Independent reviewed proofs remain available for those. Existing field and identity ages are retained without restamping prices. Contradictory same-vendor witness or typed cost evidence suppresses contextual mappings in consumer projections, not the raw observation. Selected-detail local workers and explicit offline seed replay share the qualifier, using existing owners and generation fences; Shopping performs no identity discovery or Wiki acquisition. No additional client persistence or source requests. Direct revision retrieval on both official hostnames was inaccessible; no live template response was admitted.

The owner requested a bounded local source-revision collection to overcome agent connectivity limitations. See [D1 manual evidence protocol](../tools/wiki_d1_evidence.md) for exact roots, dependency discovery, request ceiling and archive contract. The evidence collector does not qualify new resource identities or authorize production admission; retain the existing gates until the archive is independently reviewed.

## Owner capture 2026-12-06 — partial source qualification

The owner uploaded the 64,250-byte evidence ZIP (SHA-256
`4245ce9c920186a41ddf27690e4018b8f088d21cc91d22d5b9a2587899db79ec`).
All ZIP members passed CRC verification. Three bodies contain valid revision or
render envelopes. The fourth is an HTML error page reporting a 503 backend
fetch failure. The manifest is zero bytes, and its checksum is the empty-file
digest; therefore the exact HTTP statuses, timings, retrieval time, request
URLs and collector digest cannot independently be established. The archive
filename suggests a UTC start time but is not a verified observation
timestamp. No dependency response was captured. Do not rerun the full scope
automatically or restamp old observations. The independent body SHA-256
digests, embedded source revisions and reduced factual findings are retained in
[`tests/fixtures/wiki_d1_source_evidence.json`](../tests/fixtures/wiki_d1_source_evidence.json).

### What is qualified

- Vendor row revision 3189652 constructs a record of amount and textual
  resource token, splits AND components on plus, splits amount/resource at the
  first space and normalizes the first letter of the resource. Property
  revisions 696743, 1213360 and 2341597 confirm a paired record containing two
  text fields. Output quantity is independently numeric and defaults to one.
  Neither a cost record nor the general currency-render template establishes a
  typed game ID by itself.
- Currency template revision 3189602 explicitly branches for Coin, Gold,
  Silver and Copper; Coin revision 3184243 defines the denomination conversion.
  NPC formatting revision 3214675 confirms Coin arguments use copper. Dexx
  revision 3219554 and its render agree with all 73 retained Dexx sold-item
  page/subobject and unordered cost pairs, including all 22 Gold components.
  Gold costs in those matched paths are gold denominations (10,000 copper per
  unit), not raw copper. Silver and Copper conversion semantics are documented
  but no standalone Silver/Copper token occurs in the retained wire. A new
  qualified amount representation must preserve the raw token/value and its
  age, guard overflow on conversion, use the canonical wallet ID 1 for
  arithmetic, and combine same-typed AND components after conversion. The
  current canonical-only replay adapter is not authorized to admit Gold as
  an unconverted Coin amount.
- Currency revision 3180010 explicitly separates wallet, character, guild and
  inventory token classes. Extracting the 58 listed wallet article targets
  from that section (not other sections) yields 54 exact names in the
  recovered historical ArenaNet catalogue. Nine of those exact names occur
  in the earlier 500-offer response: 496 of 723 components, including 454
  current-offer/current-vendor components. These are class/candidate counts,
  not new production mappings, complete catalogue coverage or additional
  disjoint coverage on top of prior D1 measurements. The retired AE1P
  catalogue corroborates the example IDs but cannot serve as a current AE1N
  distribution input.
- Magnetite Shard revision 3175208 explicitly describes wallet storage while
  also declaring service item 77378; wallet currency 28 is independently
  present in the historical catalogue. Research Note is explicitly in the
  wallet class and has two grant-item IDs in the catalogue. Chak Egg revision
  3188099 identifies exchange token item 72205, not the same-name event item
  69062. The actual Dexx rendered resource links corroborate the earlier
  independently typed same-vendor item witnesses for Chromatic Sap, Raw
  Enchanting Stone, Shadowstone Fragment and Shadowstone Research Data.
  Conversion of an inventory object into a different wallet resource is
  acquisition information, not immediate stock of that resource. Wallet class
  evidence does not automatically establish which of overlapping historical
  or contextual offers uses an inventory object rather than the wallet.
- Actual vendor templates expose `Has requirement`, `Is purchasable during
  collection`, and daily, weekly, seasonal, character and total purchase
  cap properties. Header revision 3191503 also propagates the section
  requirement. The existing targeted SMW request does not retrieve these
  seven fields. There are 39 rendered Dexx rows with visible restriction
  indications among the 73 matching rows, including the ambiguous Local Writ
  of Renown, a total cap plus collection gate for Upgraded Hologram Emitter,
  and per-character recipes. A missing restriction in today's parser/query
  is not evidence of unrestricted availability. Future query qualification
  can request these properties with existing relationship fields in the
  same SMW request, once the actual response descriptors/empty semantics are
  independently checked. Purchase eligibility and stock affordability stay
  separate, with unknown prerequisites or remaining cap explicitly unknown.

### Next gates and evidence hygiene

The generalized identity path must use exact source-linked wallet class,
canonical article/alias evidence and independently corroborated typed
definitions, or qualified contextual item proof. The class list is
development evidence, not a hardcoded currency whitelist. Distinguish
singular/plural and canonical redirects (including Trade Contracts and
Antiquated Ducat); do not infer token equivalence merely from a similar
name. Unresolved character/guild/unsupported resources remain unknown.
The vendor result-format/notes templates, inventory subtemplates, monetary
and token dependencies, and restriction-property wire descriptions were not
captured. A rendered oldid pins the vendor article but not every transcluded
revision. Do not infer complete dependency closure or fresh transport
provenance. No new live retrieval, current-profile qualification, production
admission or runtime behavior is established by this checkpoint.

Copyrights revision 2907689 distinguishes original contributor material
under GFDL 1.3 from separately owned ArenaNet/NCsoft material. The retained
fixture is an independently authored factual projection (identifiers,
numeric facts, source links, relationships and qualification boundaries),
not a copy of template source, article prose, HTML, images or source
archives. Its revision links identify provenance and contributor histories.
Raw owner evidence remains outside the repository, DLL and client seeds.
Applicable redistribution rights and attribution for any future production
data remain an explicit gate.

### D1 canonical amounts and reviewed resource-class interpretation

The existing Wiki relationship owner now retains the raw cost token and amount
with the mapping age and an explicit unit multiplier. Only the documented
monetary denominations of Coin admit noncanonical multipliers (Silver=100,
Gold=10000; Copper/Coin=1); no arbitrary unit conversion is accepted. Existing
Rev 1 exact-layout verification distinguishes the added column from prior
classified and earlier layouts. The database identity and schema revision remain
AE1K Rev 1. Writable opens use ordinary transactional Rev 1 reconciliation;
prior standalone seeds remain inspectable/importable. Owner clarification:
no special downgrade support, backup requirement or new revision mechanism
is required in experimental development. Legacy noncanonical
mappings without a valid unit are suppressed in consumer projections. The
shared WikiMethod projection checks overflow and sends canonical amounts to
the existing typed AND-resource aggregation, stock/affordability and gold
total helpers. Raw economic amounts and their observation ages are unchanged.
The selected-detail/local host qualifier recognizes the exact documented
denominations of the standard vendor record and corroborates Coin against
the ArenaNet catalogue; conflicting literal item/currency names veto inference.
Shopping only reads local projections and does not discover resources or
initiate requests.

The explicit reviewed host replay also accepts a bounded Currency revision
envelope as optional `wallet_source` in its cost-identities response. It
interprets the literal Wallet currencies section (exact page identity, one
revision, explicit article link or item-icon title preceding its description),
not an embedded list. A reviewed `type: wallet` record omits numeric ID and
requires independently qualified exact offer context and canonical linked
page/name present in that class. The typed ID is resolved against the
verified digest-pinned ArenaNet catalogue. Membership alone does not resolve
overlap, ambiguous names, redirects or a token's actual contextual use.
The prior explicit typed proof mechanism remains supported. No raw class
page content or resource catalogue enters a client database or the DLL.
The owner capture's missing retrieval manifest precludes fabricating a
fresh observation age or admitting the archive as a production replay.
Regression input uses reduced source structure and synthetic test clocks.
The independent restriction property wire descriptors, dependent templates,
other exact aliases, actual current AE1N seed coverage and D2/D3 remain
unqualified. No new live acquisition or production activation.

### D1 pragmatic automated resource and restriction qualification

Owner accepts useful partial coverage instead of exhaustive source discovery.
The ordinary selected vendor path and the host seed replay share a portable
literal wallet-class interpreter. The source is the exact Currency article
(page ID 11880), its returned revision, and independent explicit wallet-list
article links. The interpreter accepts explicit canonical names, linked display
aliases, and a literal plural suffix; excludes File links and other storage
classes; and retains conflicting positive aliases as ambiguous. No compiled
resource catalogue, generic stemming, or name-case guessing. The bounded
normalized wallet facts in the existing AE1K Rev 1 owner carry reference,
canonical title, original observation age and exact revision. Missing or
malformed observations retain older valid facts. A separate local-only attempt
watermark prevents repeated class requests; attempts are never imported into
a seed. Class-only qualified seed observations are useful and verifiable.

For a current vendor row, an exact resource token under the vendor link
contract may match a unique explicitly classified wallet name. Corroborate
that name against the verified ArenaNet currency definition, with aliases and
same-name item definitions as ambiguity checks. A same-name consumable is
not an independent exchange item if the complete definition establishes
Currency/Immediate subtype or explicit add-to-wallet use; other overlaps,
including Guild Commendation's legacy generic item, stay unknown. Exact
literal alias conflicts are vetoes. Existing independently typed same-vendor
item witnesses, Coin denomination conversion, reviewed proof, checked raw
amounts and typed AND-resource aggregation remain. No user-per-offer approval
is required for these automatic paths. Original economic observations are not
restamped by a class or catalogue observation. Persisted class alias
contradictions suppress affected local mappings, not independent neighbors.
New catalogue definitions or aliases invalidate selected acquisition
projections; existing persisted mappings are not comprehensively requalified
against every subsequent catalogue revision.

The existing approved host revision batch includes Currency with no added
HTTP request. Explicit replay can carry the same revision response; a verified
local AE1N `--identity-catalog` enables automatic resource corroboration in
replay or explicitly authorized pilot generation. Without that catalogue
retain source facts and raw costs. No automatic live pilot, publication or
schedule activation. Runtime selected vendor acquisition can request one
exact class dependency only after a legitimately admitted vendor request
supplies nonmonetary costs, within the existing eight-request visit and
two-dependency budgets, selected visibility/worker cancellation and retry
policy. The shared class age bounds repeat attempts. No agent live retrieval
was performed and no Shopping code admits this dependency. Shopping only
uses cached one-level vendor, personal stock and TP alternatives.

Vendor source-template revision 3189652 declares seven restriction properties.
The shared targeted SMW query requests these fields in the existing request.
Independently accept exactly described page-valued single requirement or
collection links and exact positive integral caps for daily, weekly, seasonal,
per-character and total limits (numeric or digit/grouped integral text).
Reject wrong/duplicate descriptors and ambiguous, nonpositive or malformed
values. Persist each supported field with independent source key and age in
the relationship owner's normalized restriction facts. Present labels through
the existing method detail for Browser and Shopping. Missing/unsupported
fields do not imply unrestricted availability, and a published limit is not
remaining personal allowance; actual eligibility stays unknown except known
historical availability. Multiple/free-form requirements, different wire
types, account-specific remaining limits and other unsupported semantics
are deferred. Raw restrictions/source prose, source bodies and personal
purchase state do not enter the client seed. Positive cap/page descriptor
tests are reduced synthetic wire fixtures grounded in the captured template
contract, not a claim that the uncaptured live SMW restriction descriptors
were independently observed.

The existing exact-layout Rev 1 mechanism admits the prior layouts and
adds the normalized class/restriction tables in an ordinary transaction.
No new database, revision number, backup or downgrade mechanism. Batch
merge now caches token lookups, portable traversal reuses its prepared
relationship reader, and projection avoids redundant amount-schema
detection. Selected/seed proof persistence memoizes repeated class and
vendor conflict checks; the existing generation invalidation includes
currency definitions and item aliases. Comprehensive actual profile
measurements remain D2.

Independent offline cross-check of the retained 500-offer/723-component
SMW capture against Currency revision 3180010 and historical AE1P
definitions (not current AE1N and not fresh production replay): literal
class extraction yields 64 canonical page names and 100 exact reference
names including linked aliases. Of 651 current components, 248 monetary,
160 wallet-class, and 50 same-vendor item witness components pass the
corroboration rules: 458/651 (70.35%), 458/723 (63.35%) overall. 193
current remain unknown (77 wallet/item ambiguity, 116 other unmatched
or unsupported contexts); 72 noncurrent components intentionally remain
unqualified by the current-offer heuristic. In particular 9 literal
Trade Contracts aliases qualify, 2 internal-case Trade contract
references do not. This is independent rule-based historical evidence
measurement, not native 500-offer replay or current production coverage.
Regression fixtures exercise actual captured pilot and representative
Dexx structures with reduced synthetic clocks and catalogue records.
Defer broader exact alias/item page qualification and unsupported
restriction variants; no extra investigation needed to deliver this
practical foundation.


### D1 audit correction contract — selective Shopping and bounded host qualification

A retained typed endpoint with a conflicting candidate at least as new as the association is evidence only; all typed consumer joins must use the shared qualified endpoint predicate. The raw page, candidate evidence, independent economics and their original observation ages remain available. A newer independent endpoint proof may resolve a dispute; missing or equal-age evidence cannot. Numeric sold-item IDs are selected from deterministic local ArenaNet item-to-skin associations before Shopping's 16,384 relevant-offer budget. Nonhistorical relevant offers take precedence over historical quotes; coverage remains explicitly bounded. Shopping never admits Wiki acquisition, including manual refresh. Current purchase comparison requires both vendor and offer availability Current; either Historical means historical, otherwise retain Unknown and display the quote without counting it as a confirmed purchase. Stock and Trading Post behavior are unchanged.

Host-only cost qualification walks stable row-ID keyset pages of 256 offers, with continuation at the existing 8,192 examined-component cap. The previous 16,384 global host limit is a reported threshold, not a silent truncation. The report includes examination, skip, mapping, unresolved and deferred counts; zero candidates is not evidence of complete coverage. The stage is isolated and cancellable; a cancelled generation is replayed from its unchanged source inputs and verified baseline rather than publishing an incomplete stage or advancing unseen scope timestamps. No extra client mapping catalogue, persistent cursor or source retrieval is introduced. Pilot wire qualification and measured coverage remain separate.

### Second owner source-contract capture — 2026-12-06

Owner archive `AlterEgo-D1-Wiki-Evidence-20261206T153300Z-c7b2a0f7.zip`, 131,522 bytes, SHA-256 `70228ae2e47b31d3cefc494435e39fcf4c8efed3c7b01555e5e817ae4c5207af`: ZIP CRC and all six response-body hashes matched the individual request journals. All six report HTTP 200, complete JSON, 289–1,553 ms, 2.027–2.106 seconds between requests, and 912,627 response bytes in aggregate. The archive lacks retrieval-manifest.json and manifest.sha256 contains only a filename with no digest; the collector version, overall plan and archive completeness are not independently proven. Retain as partial development evidence, not a qualified seed. This is the original revision/render collection, not the separate bulk SMW pilot; no global query, continuation or repeat was captured. No additional requests authorized or performed by the agent.

The four revision batches contain 61 distinct nonmissing article revisions and seven missing documentation/template pages. The two renders match the captured article revision IDs: Dexx 3219554 (73 vendor rows, no gray class), Magnetite 3195286 (188 vendor rows, one gray class). These are observed rendered rows, not an authoritative offer count or current availability assertion. Vendor row 3189652 and header 3191503, result format 3189653, Currency 3189602, Coin 3189599 and notes 3189655 corroborate paired amount/resource records, plus-separated simultaneous costs, distinct denomination dispatch, copper-denominated Coin, inherited header requirements, and seven restriction properties. Dexx vendor3 shows a four-per-day cap and a heart-incomplete condition; an Upgraded Hologram Emitter row displays a total cap of one and a collection condition. Magnetite vendor1 links 75 Magnetite Shards and Coin at 150,000 copper (15 gold). Magnetite Shard article 3175208 describes a wallet currency and grant item 77378, while Chak Egg 3188099 describes inventory token 72205. The Gold redirect to Coin and actual denomination rendering independently corroborate existing monetary normalization; no new typed association is inferred from a name or item ID alone. The rendered dependency closure remains incomplete and transclusions are not atomically revision-pinned. No live SMW restriction descriptors, current AE1N identity corroboration, bulk scope completeness or personal eligibility can be inferred.

Raw archive remains outside the repository and client distribution. Body SHA-256 values in request order: `33fcef5cfc3f3c7affd60e1a67b5337f17bd1db6281aa63895ee575a05b4df34`, `1e1c8318ed8bfb09a0df1c182760edfb0226214c64e12f5bfff249600702327b`, `4898deee3c69b2115d32772cc74589999369362805346a112b843918a8fcf13c`, `4b63a1c5837b52de019cf1da2554300fcb8dd13ba04e092acfe06418c751a8e1`, `c15dca99ae684df442c9cbb0778006d45bb2d078c74b6ae5456d920522718b1f`, `5871f71710234c818b6ece5f72e6c7f80cab285bc9418b8de5ab2f85f96f447c`. No production admission or new runtime parser inferred from these records.

### Completed D1 vendor-index pilot — 2026-12-06

Owner-authorized fresh six-request pilot, collector 1.3, archived at 15:46:57–15:47:17 UTC: 44,973-byte ZIP SHA-256 `74fa140e2bb894904a1d15dab6e82bcb087b092766ce6dc6cfa04909ef796821`, manifest SHA-256 `177f23778c652b7bb4877427bbe18222cee66a345116c4086d6ecbe6c6c0ed32`. CRC, complete manifest, exact request URLs/scopes, journals, raw-body sizes and digests independently checked. Six HTTP 200 responses, 441,205 raw bytes, 401–2,456 ms per request, 2.029–2.068 seconds between requests, no stop reason. Revision journal precedes revision metadata extraction; the manifest and raw response preserve that metadata. The collection ran successfully from a pinned script file; the prior interactive-paste run lost its temporary bodies and is not evidence. No further HTTP requests needed or made.

The global first page returns 50 rows and continuation 50; the second returns 50 different keys and continuation 100. The repeated first page has identical ordered offer rows, descriptors and continuation, differing only in timing metadata. Targeted Dexx and Magnetite pages each return 50 additional keys and continuation 50. All five SMW pages use the same exact descriptors; total 250 observed rows, 200 distinct keys (50 repeated), no cross-page overlap except the planned repeat. 135 distinct sold pages, 170 current/current and 30 current/historical offers; 374 paired cost components across 68 exact resource tokens, 132 multi-component offers and 30 offers with multiple locations. All rows have one vendor and one sold page with matching vendor subobject parent. 33 rows have no ID and one has multiple IDs (Local Writ of Renown, 102833/105849); all 33 missing-ID rows have a single candidate elsewhere on the exact sold page. This is candidate evidence, not automatic identity proof. No whole-Wiki count, retirement or complete-scope authority is inferred.

Actual `Has requirement` descriptor is direct `_txt` (23 populated rows, including plain names, fragments and compound wikitext conditions), not a direct page descriptor. Keep unsupported text unresolved; do not fabricate achievement links or eligibility. Actual `Is purchasable during collection` is `_wpg` (two populated rows); daily and total purchase caps are direct `_num` (one daily cap, two total caps); the remaining caps are empty in this sample. Currency 3180010, vendor row 3189652, Chak Egg 3188099, Magnetite Shard 3175208, Trade Contract 3075601, and copyrights 2907689 were returned; Trade Contracts redirects to Trade Contract. This is actual evidence for the supported collection/cap descriptors and independent class/alias interpretation, not a guarantee of personal eligibility or a complete set of restrictions.

An explicit host-only offline bulk replay path groups exact sold-page relationships and reuses the targeted parser/typed merge, checks original raw response SHA-256 and fixed query/offset, retains original source metadata, rejects conflicting duplicate keys and treats repeats as diagnostics without renewing ages. It retains page-only economics and candidate IDs; active numeric associations require an independently verified, digest-pinned current-layout AE1N catalogue with an exact complete item definition match. Contradictory candidate sets are not promoted. Coverage stays partial; no client bulk request, added schema, schedule activation or production admission. Lead confirms native Wiki #37 passed and isolated verified AE1N replay/startup import produced 197 offers, 162 typed sold-item associations, 221 mapped cost components and 22 skins with current direct offers. Independently generated current AE1N profile coverage remains outstanding. The final identity merge correction retains existing contradiction age/source when newer unresolved singleton evidence agrees with the retained ID; it cannot reactivate an old typed join without independent qualification. Raw archive/replay remain outside the repository and client distribution. The owner-side ZIP was independently converted offline to a replay JSON (SHA-256 `021dd65276bf46e3af80e000963bded9d49c4377245a6effedbe547ea1c8f1dd`); conversion is not native seed generation.

### Permanent bulk collector prefix and row qualification policy

The fresh journal's case-policy transition records `exclude_leading_space: true`. All three dataset cursors share this policy: root subdivision omits only the leading-space prefix, retains numbers, quotes, apostrophes, hyphens, periods and parentheses, and preserves spaces within subsequent-character prefixes. Group subdivision respects the same exclusion. Older journals without this flag retain their original query order and replay exactly; targeted repairs do not rewrite historical policy. Production 30-day generation must use the fresh policy. Bulk vendor pages must still satisfy envelope, continuation, applicable prefix and overlap checks; individual unsupported identities, including historical Gem Store subobjects, are excluded by the existing typed interpreter rather than causing neighboring qualified records to be discarded. Residual namespace gaps are not authoritative absence.

### Qualified production evidence

The first production Wiki archive uses the saved #71 capture (673 accepted pages, 158,815 distinct raw keys, four accepted residual source gaps) and the verified C3/D1 baseline. Both exact #433 AE1N identity catalogues independently produce the same canonical AE1K database, verified in [Wiki #74](https://github.com/abeachco-git/alter_ego/actions/runs/47721918810). The merged database contains 148,258 normalized relationships and preserves all 245 previous C3/D1 relationship identities, independent event/rotation/Vault facts and original evidence ages. No general reacquisition or unknown/ambiguous identity promotion is permitted. Stored compact structured public facts and exact source identities derive from the Guild Wars 2 Wiki community's documented source pages and Semantic MediaWiki responses; see [Wiki copyright](https://wiki.guildwars2.com/wiki/Guild_Wars_2_Wiki:Copyrights) and [third-party notices](../THIRD_PARTY_NOTICES.txt). The publication does not establish exhaustive coverage, personal purchase eligibility or blanket redistribution rights. Raw responses, account data, copied guide prose and artwork are not distributed in the seed. See the [production lifecycle](public-seed.md#recurring-wiki-production-lifecycle) for the separate activation and recovery contract.

### Explicit wallet alias reconciliation

The shared local qualifier considers the canonical title and every independently captured alias for that same wallet resource as a single evidence group. Exactly one verified ArenaNet currency ID is required across the group; conflicting aliases and non-grant inventory objects veto inference. No guessed plural, source restamping, or unit conversion is introduced. The retained Currency evidence links `Tale of Dungeon Delving` and `Tales of Dungeon Delving`; the production catalogue identifies wallet 69. A later conflicting alias suppresses contextual projections while retaining original cost facts.

### Structured dungeon requirements and archive subpages

Retained #71 vendor wire evidence uses a direct `_txt` requirement, including `the explorable mode of [[The Ruined City of Arah]] 5 times`. Admit only the structured linked dungeon/count grammar as a normalized condition (no arbitrary text or markup in the seed); page-valued requirements remain independently typed. The original observation time and source key are retained. Other free-form conditions remain unresolved. The same capture explicitly names `/historical` subpages (including the Arah vendor) whose offer status may be Current; the archived vendor-page convention independently suppresses such offers. Singleton direct skin links retain a chained ID as a candidate only; multi-valued arrays are never zipped.

### Exact endpoint and skin-level page reconciliation

Offline host qualification examines retained typed item/skin pages across vendor, container, collection and direct skin-association relationships. A complete exact catalogue name with one verified ID and no contrary typed evidence may qualify previously missing endpoints; a typed skin page may use the explicit `(skin)` disambiguation only when no literal name exists. Existing qualified endpoints and original fact ages remain intact. For deterministic same-skin equipment variants, existing acquisition workers use the same exact catalogue candidates, require all complete candidates to identify the same skin and veto incompatible retained numeric or direct skin evidence. Vendor, container and collection rows can be projected by page at the skin level without assigning a purchased-item ID or introducing a second persisted schema. Inventory's numeric exact-item queries remain typed. Shopping remains bounded and local-only.


### B1 supplemental skin descriptions

Preview artwork never admits legacy acquisition metadata. Selected skin detail with no retained description or useful structured Wiki method may admit a bounded exact-skin-ID infobox lookup through existing policy and scope claims. No fuzzy search, set-page vendor scrape, legacy cost parsing or currency artwork admission. Existing compatibility rows are preserved without advancing their verification ages. Descriptive values are not offers. Vendor reference actions use the visible exact relationship subject, including Shopping projection. Legacy nearest-waypoint guesses are not qualified destinations.

A narrow retained location waypoint fallback is permitted for Trade Commons, Ligacus Aquilo and Fort Marriner only when the actual visible vendor relationship reports that exact location page and `Geography::ResolveLocation` independently confirms the original curated chat link, map, type and exact eponymous waypoint name. The action is a labeled location fallback, not exact vendor coordinates. No name substring or nearest-point search.

### Package B — shared Commerce and resource presentation

Selected market methods and Shopping share the portable ProjectMarketPurchase over ProjectMarketListing, accepting only an exact positive-stamp tradeable observation with positive sell price and quantity. Retained past quotes are visible but not current comparable purchases; future-clock evidence is stale informational only. Skin quotes retain oldest mapped candidate coverage; derived newest stamp detects any future observation without persisting a new field or changing price admission. Exact candidate identity must match the cache key. ResourceProgress and PurchaseEvaluation preserve independent stock/eligibility evidence, account/credential isolation and immediate-purchase scope; no unknown balance is displayed as zero or partial shortage. Personal availability suffix uses semantic state, not offer eligibility. Cultural estimates and historical exclusion retain B1/B1.1 rules. No source acquisition or schema change.
