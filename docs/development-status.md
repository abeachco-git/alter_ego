# Development status

Current checkpoint summary, not a development log. Read this file at assignment start; consult only task-relevant historical evidence. Replace superseded checkpoints rather than append a running narrative. Detailed reports and exact hashes are retained in [the immutable 2026-12-07 evidence ledger](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md) and [earlier evidence](https://github.com/abeachco-git/alter_ego/blob/b29a710d41e261c2881688005fcdce04eebb90c2/docs/development-status.md). Use [roadmap](roadmap.md) for approved outstanding engineering, [live acceptance](live-acceptance.md) for host scenarios and [release checklist](release-checklist.md) for distribution gates.

## Current verified baselines

Active development is on `experiment/composable-loadouts`; main is the tested integration/seed publication branch. This is recorded delivery evidence, not a claim that the moving HEAD has passed CI.

| Baseline | Recorded verification |
| --- | --- |
| Experimental runtime | Latest recorded verified A1 checkpoint: `4ac16ef32fb5fe802df6176381585da4222380ae`, [Windows #1455](https://github.com/abeachco-git/alter_ego/actions/runs/48087841824), 49/49 native, sanitizer/SQLite/binary/notices and all three associated seed/dependency workflows passed. Independently downloaded and verified artifact `16178838624`; lead audit and live host acceptance pending. Not verification of moving HEAD or unrelated packages. |
| Main integrated delivery | [Windows #1378](https://github.com/abeachco-git/alter_ego/actions/runs/47727452879), commit `1a1c9be90850496f5f3b977881ed7866d194345b`; all runtime gates and independent DLL verification passed. Not a public DLL release. |
| Recurring seed lifecycle | `2c6b9113627d08a8951a11a561931c6936493f8d`, [Wiki #90](https://github.com/abeachco-git/alter_ego/actions/runs/47733387184) and exact runtime/seed/dependency gates passed; synchronized `85b7bcd4532ef4c1b31ab669a624e43c48353823` passed eight main/experimental workflows. #1389 is rejected for blocking initial game startup despite CI. |

## Refresh engine — Package A1 delivery (2026-12-08)

Owner-authorized recovery of `f5159cfe2c914334609bf0ae0b7fd263807fd9b8` from baseline `f0d8cd83a923cc09315ba093e059f3c4c6fa2843`; [complete reviewed diff](https://github.com/abeachco-git/alter_ego/compare/f0d8cd83a923cc09315ba093e059f3c4c6fa2843...4ac16ef32fb5fe802df6176381585da4222380ae). A-02 Commerce neutral/mixed outcomes and retained retry evidence; A-03 Wiki transport-qualified attempts, future-clock recovery and bounded scheduling; A-04 transport-qualified public catalog attempts and independent discovery/upgrade ownership; A-05 typed achievement name-index/group/category outcomes and shared definition evidence. All four implemented, offline-qualified and delivered for independent lead audit. A2–A4 not started by this assignment. No schema/dependency change, main merge, seed acquisition or publication. Existing Vault/Clears reset semantics unchanged.

Exact runtime `4ac16ef32fb5fe802df6176381585da4222380ae`: [Windows #1455](https://github.com/abeachco-git/alter_ego/actions/runs/48087841824) 49/49 native, ASan/UBSan, reproducible SQLite benchmark, 104 fixed embedded assets, Windows x64 UCRT, version and notices; [public seed #583](https://github.com/abeachco-git/alter_ego/actions/runs/48087841833), [Wiki seed #194](https://github.com/abeachco-git/alter_ego/actions/runs/48087841870), [dependency #1420](https://github.com/abeachco-git/alter_ego/actions/runs/48087841895) all passed. [Artifact 16178838624](https://github.com/abeachco-git/alter_ego/actions/runs/48087841824/artifacts/16178838624) independently retrieved: archive CRC and SHA-256 `812b6e68118cd0f5e01246a0f1eae1f6aad1ffcde937f92d2cecc46a09dbcd6d`; DLL 9,606,656 bytes SHA-256 `d1df5589825fed28b564d41c198cd8ddf86cddd6a46ebaa4478dacfe8756a96f`, PE32+ x64, UCRT imports, GetAddonDef export, embedded version 1.1.2.1455 / attempt 1 / exact commit and run; both notices matched repository blobs. Live GW2/Nexus exercise not performed. Independent lead acceptance pending.


### Refresh engine — Package A1.1 lead corrections (qualification pending)

Implementation checkpoint [`abd62e67e0c4668674619ac59eb49aef454b2319`](https://github.com/abeachco-git/alter_ego/commit/abd62e67e0c4668674619ac59eb49aef454b2319): separate neutral interruption from genuine incomplete source evidence, preserve earlier failure/retry and original partial-row clocks, and correct achievement-group coverage and neutral worker ownership. No reopening accepted Commerce price accounting or Wiki special-event work. [Windows #1456](https://github.com/abeachco-git/alter_ego/actions/runs/48094435573) failed on an unused fixture alias; [`1cfe752f8041d4b4dcb2c70a272e5e1488fe8e3b`](https://github.com/abeachco-git/alter_ego/commit/1cfe752f8041d4b4dcb2c70a272e5e1488fe8e3b) corrected compilation. [Windows #1457](https://github.com/abeachco-git/alter_ego/actions/runs/48097010354) and #1458 reproduced the same fixture failure at the second mixed-outcome pet freshness invalidation: timestamp 150 preceded the first recovery at 160. Lead-directed [`51417738acbdfdd9973ff3c827483a8f0d614422`](https://github.com/abeachco-git/alter_ego/commit/51417738acbdfdd9973ff3c827483a8f0d614422) uses 150/160 and 170/180, rolls back fixture-only state, and explicitly asserts stale failure cannot invalidate newer coverage. Production timestamp protection unchanged. Full initial A1.1 ArenaNet #585, Wiki #196 and dependency #1422 passed. Exact corrected runtime [Windows #1459](https://github.com/abeachco-git/alter_ego/actions/runs/48099474522) pending; ArenaNet #588 and Wiki #199 passed admission with compilation skipped on proven fixture-only impact, dependency #1425 passed. Do not treat those skips as waiving prior failure. DLL retrieval/independent verification and lead acceptance remain outstanding. No A2–A4, schema/dependency changes, new live scan, publication or main merge.

## Refresh engine — Package A2.1 focused lead corrections (qualification pending)

Lead accepts A2 at `44241133cd585d3658b8c6a6caff72f2ea715085`, [Windows #1462](https://github.com/abeachco-git/alter_ego/actions/runs/48103772308), with 49/49 native regression suites and applicable CI/artifact independently verified by the lead. A2.1 distinguishes unkeyed setup/deadline failures from neutral admission without network entry or pacing reservation; retains typed neutral Wiki event outcomes across retrieval, fallback and worker release, preserving prior real retry evidence. Existing section_refresh and database_core production-helper fixtures extended; exact A2.1 CI and independent artifact qualification outstanding. No A3, new seed acquisition/publication, schema, dependency or main changes.

## CI maintenance — independent seed dependency admission (2026-12-08)

Owner-approved checkpoint [`bd8e9c0a4d9fed96600307aed708dcb07970c94b`](https://github.com/abeachco-git/alter_ego/commit/bd8e9c0a4d9fed96600307aed708dcb07970c94b). Both seed workflows now use the same conservative before/after compiler/configure classifier and docs-only preflight. Wiki admission includes its actual startup-regression configuration separately from strict standalone generator isolation. Existing explicit authorization and production schedules unchanged; `[seed-verify]` forces offline qualification of both without requesting acquisition. Applicable gates and published-archive compatibility requirements documented in AGENTS, CI, regression and release guides; a separate automated compatibility-only workflow was not added.

Targeted verification: [ArenaNet #587](https://github.com/abeachco-git/alter_ego/actions/runs/48098740578), [Wiki #198](https://github.com/abeachco-git/alter_ego/actions/runs/48098740645) (both offline and HTTP native cases, replay, fallback equivalence and artifact), [dependency #1424](https://github.com/abeachco-git/alter_ego/actions/runs/48098740665) passed. [Windows #1458](https://github.com/abeachco-git/alter_ego/actions/runs/48098740614) passed `ci.seed_dependency_classifier` in 45.74 s; the overall Windows run failed solely at the independently tracked A1.1 pet fixture (48/49). Subsequent exact fixture-only commit `51417738acbdfdd9973ff3c827483a8f0d614422` produced [ArenaNet #588](https://github.com/abeachco-git/alter_ego/actions/runs/48099474369) and [Wiki #199](https://github.com/abeachco-git/alter_ego/actions/runs/48099474497) successful admission skips; both logs explicitly report exclusion of every changed compiler/configure and qualified non-compiler input. This establishes both admitted and skipped paths without new live acquisition. Targeted CI maintenance qualification passed; integrated Windows delivery is independently tracked under A1.1.

<a id="package-e--production-publication-and-integrated-delivery"></a>
[Production publication and exact delivery evidence](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L456)

Eight independent Rev 1 owners; AE1N/AE1K replace retired AE1P. Three production archives independently retrieved and verified against exact original manifests, hashes, SQLite integrity and native imports:

| Production input | Published generation | Download |
| --- | --- | --- |
| ArenaNet Standard (default) | [#474](https://github.com/abeachco-git/alter_ego/actions/runs/47728864593) | [Standard](https://github.com/abeachco-git/alter_ego/releases/download/public-seed-v1/public-seed-standard.zip) |
| ArenaNet Full | #474, same #433 input pair | [Full](https://github.com/abeachco-git/alter_ego/releases/download/public-seed-v1/public-seed-full.zip) |
| Wiki Reference | [#81](https://github.com/abeachco-git/alter_ego/actions/runs/47727452908), #74 replay | [Wiki](https://github.com/abeachco-git/alter_ego/releases/download/wiki-reference-v1/wiki-reference.zip) |

These are pinned verified generations, not assurances that future scheduled publications match their hashes. Four residual Wiki gaps are accepted as partial coverage. Main-only recurring ArenaNet weekly and Wiki 30-day collection are separately owner-authorized; no new manual acquisition or publication authority. Rollback retains retired AE1P pair and #1286 DLL; use [unloaded reset procedure](storage.md#clean-public-cache-reset-and-rollback).

## Active engineering checkpoints

### Vault event reminders (engineering delivered)

Exact runtime `ea72fa5da949fbcd7f5d8ef6c4678ff98c865a14`: [Windows #1444](https://github.com/abeachco-git/alter_ego/actions/runs/47918139207), 49/49 native regression suites, ASan/UBSan, SQLite benchmark, embedded resources/version, UCRT and notices checks passed. [ArenaNet #567](https://github.com/abeachco-git/alter_ego/actions/runs/47918139084), [Wiki #177](https://github.com/abeachco-git/alter_ego/actions/runs/47918139078) and [dependency #1403](https://github.com/abeachco-git/alter_ego/actions/runs/47918139258) passed. Independently retrieved [artifact 16103602725](https://github.com/abeachco-git/alter_ego/actions/runs/47918139207/artifacts/16103602725): ZIP 6,297,340 bytes, SHA-256 `0787e4bc78fae13dfd15cbedf5a123624fd075b18ce69c855910c734616afe53`; DLL 9,569,792 bytes, SHA-256 `541e840b69bcc07a8b05c29466c574b75621dc2a59b3d573a2cd178e2e906d56`. Archive CRC, PE32+ x64, UCRT imports without MSVCRT, GetAddonDef export, embedded version 1.1.2.1444 / attempt 1 / exact run and commit, and license/notices Git blobs verified. Session-only UTC occurrence identity and monotonic snooze; local immutable schedule qualification; protected stacked render notification and optional Windows sound; callback-drained teardown. Native state, menu and preference fixtures passed. Initial #1443 fixture compilation failure corrected in #1444 without weakening tests. Independent portable reminder-core ASan/UBSan harness passed; synthetic empty-state admission measured approximately 1.9 ns per iteration with zero allocations, excluding snapshot acquisition and rendering. Live Nexus acceptance remains outstanding, including actual popup input/focus, waypoint copy, Windows audio and host unload. No main merge or public release.

### Startup efficiency — closed 2026-12-08

**Owner closure (2026-12-08):** Startup efficiency Packages A/A1, B/B1/B2 and C/C1 are qualified, tested and accepted by the owner; engineering and live acceptance are closed. Final recorded runtime checkpoint `facda44fe6665e52130a7dcc760ac9ed8d59ffec`: [Windows #1452](https://github.com/abeachco-git/alter_ego/actions/runs/47976122154), [ArenaNet #579](https://github.com/abeachco-git/alter_ego/actions/runs/47976122289), [Wiki #189](https://github.com/abeachco-git/alter_ego/actions/runs/47976122195) and [dependency #1415](https://github.com/abeachco-git/alter_ego/actions/runs/47976122174) passed. Windows passed the opt-in production startup benchmark and required native, sanitizer, SQLite, UCRT, resource/version and notice gates. [DLL artifact 16132431095](https://github.com/abeachco-git/alter_ego/actions/runs/47976122154/artifacts/16132431095) is recorded by Actions (ZIP SHA-256 `78e422e2f428655c8c98c7093c56412fea3fdedc540962dd8b9cce84ed00e5ef`); this documentation closure does not independently re-download or verify its bytes. Owner acceptance is not a claim of separately recorded scenario-specific host timings. Retain historical evidence and regression contracts in [startup efficiency](startup-efficiency.md); reopen only for concrete new defects or separate approval.

### Startup efficiency Package A (historical evidence)

Lead accepts `4e41bc3d7d732043cbab34714aaa3fb09c5e63ee`, [Windows #1409](https://github.com/abeachco-git/alter_ego/actions/runs/47846351633), exact artifact 16072248444 (archive SHA-256 c3b202c673ce38990315bd3852d447e503536e90320b4a2f04f893f8d4849313), 46/46 native regressions, ASan/UBSan, SQLite, UCRT, resources/version/notices and independent delivery. Baseline `1ddee87b7808551eec0273caf5e724f4f9651fc1`. Standard combined projection median 507.481 -> 158.750 ms, peak 36676 -> 24132 KiB; Full 509.201 -> 159.068 ms, peak 36688 -> 24144 KiB. Five warm-cache independent native Debug processes per mode; not total startup or Windows timing. Inputs and explicitly transferred requirements retained in [startup efficiency](startup-efficiency.md). A1 engineering checkpoint (prior to final owner closure): `26d7690aa32f64af16c0d9d5f8a6bf7a317f3890`, [Windows #1412](https://github.com/abeachco-git/alter_ego/actions/runs/47853431092), 47/47 native tests, sanitizer, SQLite, production category benchmark, UCRT/resources/version/notices and exact seed/dependency gates passed. [Artifact 16074798358](https://github.com/abeachco-git/alter_ego/actions/runs/47853431092/artifacts/16074798358) independently retrieved and verified; DLL 9,427,968 bytes, SHA-256 `4b39834531d08d80d0ed705903afb3b5443a58050ec43425570133a6471e827b`. All eight timing boundaries, shared category publication/rebuild and malformed Commerce regression gaps corrected. Both production profiles have 50 categories/10,582 memberships; isolated allocation probe showed 473 -> 470 calls with no meaningful live rebuild regression. Complete host/installation qualification explicitly transferred in [handoff](startup-efficiency.md). No B/C architecture changes or live acceptance claimed.

### Startup efficiency Package B (lead accepted)

**B1 accepted by lead:** `7834e7329e716e608e5c0351221969ad91cb68b3`, [Windows #1436](https://github.com/abeachco-git/alter_ego/actions/runs/47896877342), 49/49 native regression suites, [ArenaNet #555](https://github.com/abeachco-git/alter_ego/actions/runs/47896877254), [Wiki #165](https://github.com/abeachco-git/alter_ego/actions/runs/47896877338), [dependency #1391](https://github.com/abeachco-git/alter_ego/actions/runs/47896877179) all passed; matching [artifact 16093638607](https://github.com/abeachco-git/alter_ego/actions/runs/47896877342/artifacts/16093638607) independently verified by lead (Actions ZIP SHA-256 `0b66df0e1f3bc3e64896129b48a5b8d4c236c32a9072de71cecde416e6dc3d50`). [B1 contract](startup-efficiency.md#package-b1--lead-accepted-1436).

**B2 lead accepted (2026-12-07):** Exact runtime `92044abaa0706ac4096872a67c82e4dc34d89fae`: [Windows #1439](https://github.com/abeachco-git/alter_ego/actions/runs/47904760003) passed 49/49 native suites, ASan/UBSan, required SQLite benchmark, embedded resources/version, x64/UCRT and distribution notices. [ArenaNet #560](https://github.com/abeachco-git/alter_ego/actions/runs/47904759957), [Wiki #170](https://github.com/abeachco-git/alter_ego/actions/runs/47904759914) and [dependency #1396](https://github.com/abeachco-git/alter_ego/actions/runs/47904759900) all passed; Wiki host recovery and relationship-only seed fallback equivalence passed offline, with source acquisition and publication jobs skipped. Independently retrieved [artifact 16097807269](https://github.com/abeachco-git/alter_ego/actions/runs/47904760003/artifacts/16097807269): ZIP 6,282,660 bytes, SHA-256 `745a961808c31d83623f2cfd9e360c3b732979daa96646a1bfb73669999cf884`; DLL 9,551,360 bytes, SHA-256 `f0d730edca921457913dd6046425275692ab712797bf50462426941d4b9183ea`. Archive CRC, PE32+ x64, UCRT imports (no MSVCRT), GetAddonDef export, embedded version 1.1.2.1439 / attempt 1 / run 47904760003 / exact runtime commit and license/notices Git blob identity independently verified. Engineering and lead acceptance complete; subsequent owner closure is recorded above. [B2 evidence and C handoff](startup-efficiency.md#package-b2--failure-isolation-corrections-qualified-1439).


Exact runtime commit `7dfb29b577666ec2abcca523a8bb77bfdfb17d4f`, [Windows #1416](https://github.com/abeachco-git/alter_ego/actions/runs/47864718401), 47/47 native regressions, required ASan/UBSan, SQLite benchmark, resource/version/UCRT/notices checks passed. [ArenaNet #530](https://github.com/abeachco-git/alter_ego/actions/runs/47864718423), [Wiki #140](https://github.com/abeachco-git/alter_ego/actions/runs/47864718240) and [dependency #1366](https://github.com/abeachco-git/alter_ego/actions/runs/47864718499) passed. [Artifact 16081185039](https://github.com/abeachco-git/alter_ego/actions/runs/47864718401/artifacts/16081185039) independently retrieved and verified: ZIP 6,194,659 bytes, SHA-256 `1e6f77f83921a2fd82c8250ae8fc07e1144dc90e94e976fead9b44d3c7515817`; DLL 9,436,672 bytes, SHA-256 `d05d3a6e2ac0f6d373dfe26828af30e94917187646c28a8d6f282ce8e6e7d1f5`; PE32+ x64/UCRT, GetAddonDef, version 1.1.2.1416 and exact commit/run identity verified. License and notices match Git blobs. Early qualified Quick Access, separate core admission before achievement definitions and Skinventory catalog/mapping, dependency-fenced tabs and demand, optional-failure isolation and partial-startup save/unload implemented. Subsequent engineering candidates: `40e495d69c2300811b511d81d9daaf1cbed40be2` ([Windows #1420](https://github.com/abeachco-git/alter_ego/actions/runs/47868106930)) decouples Wiki installation and consumers from core admission; `5754e77ff37a714abc05684b3c52ff5b936b17ba` ([Windows #1422](https://github.com/abeachco-git/alter_ego/actions/runs/47869264201)) adds non-preemptive visible-demand priority. Both passed exact CI. Verified development delivery #1422 (commit `5754e77ff37a714abc05684b3c52ff5b936b17ba`): 48/48 native, ASan/UBSan, SQLite, resources/version/UCRT/notices, ArenaNet #537, Wiki #147 and dependency #1373 passed. [Artifact 16081383848](https://github.com/abeachco-git/alter_ego/actions/runs/47869264201/artifacts/16081383848) independently retrieved: ZIP SHA-256 `a6e519f5c1604f92745638b8d1413ecb685f2671593cdc219c4d18394be90ec8`, DLL 9,438,720 bytes SHA-256 `61aa8812a11ff53a1476a0e2a99b1b404744a4c2694130dabaf74a323479b469`; x64/UCRT, notices and exact build identity verified. Verified #1424: `c30aebb91d855f5a228bdfc186b3a6be26516c8a`, [Windows run](https://github.com/abeachco-git/alter_ego/actions/runs/47874366283), 48/48 native and all required gates; [artifact 16084821379](https://github.com/abeachco-git/alter_ego/actions/runs/47874366283/artifacts/16084821379), ZIP SHA-256 `ae2738860d4bc001f8813535bb3cc74903b96183f90df4571b56ca2140c8db3d`, DLL 9,447,424 bytes SHA-256 `4fd9145459d13ebaed3c7384be480dbb8fd808e96e086f1a695b44b246f3d999`. Exact embedded version/run/commit, PE32+ x64/UCRT and notices verified. Early shell and compact saved-loadout admission precede ArenaNet. Next increment stages qualified private observations and identities before public seed/reference work; full enriched core still waits for its reference prerequisites. At these earlier checkpoints, Early Options, mixed-owner and production-size timing/memory qualification remained outstanding. B2 #1439 superseded these checkpoints; final owner closure is recorded above. [Detailed evidence and remaining work](startup-efficiency.md#package-b--core-and-optional-catalog-readiness-increment).

<a id="ordinary-refresh-presentation-correction--initial-implementation"></a>
[Full initial implementation evidence](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L548)

Ordinary refresh correction remains active. Separate retained coverage, activity, failure evidence and eligibility. Initial implementation removes false item-map/Shopping coverage warnings, uses immutable Inventory/Statistics coverage, retains prior verified data and errors on local deferral, and shares conservative stock eligibility; never infer affordability or shortage from failed/missing data. Preserve [reset-sensitive policy](freshness.md#reset-sensitive-exceptions-owner-directive-2026-12-07).

<a id="refresh-admission-follow-up-audit"></a>
[Prior follow-up audit and reproductions](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L540)

Roster neutral outcomes, superseded repair ticket baselines, speculative activity persistence, cleanup and progress retirement were corrected in source. #1398 failed compilation on a new aggregate string initializer; explicit initialization and retry-deadline assertion were required. Skin ownership/non-reset achievement deferral follow-up is in the ordinary correction. Exact-commit CI and independent DLL delivery remain outstanding in the recorded evidence; inspect current HEAD and workflows before repeating corrections. No full shared-consumer audit closure claimed.

<a id="acquisition-identity-reconciliation--currency-component-checkpoint"></a>
[Currency qualification evidence](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L552)
<a id="acquisition-identity-reconciliation--implementation-checkpoint"></a>
[Current implementation evidence](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L556)

Owner-approved retained #71 evidence and production #81/#474 catalogs only; preliminary replay recovered 3,120 dungeon currency components per profile, zero repeat writes; conflicting identity vetoed. Wallet aliases, structured restrictions/archive classification, canonical page corroboration and worker-side same-skin projection are implementation checkpoints. Full replay, production-size before/after coverage and performance, exact CI and independently verified development seed/DLL delivery remain pending. No main merge, new live collection or public seed replacement.

## Closed engineering and owner disposition

<a id="statistics-mosaic-package-cc1-offline-qualified-candidate-host-acceptance-deferred"></a>
### Statistics mosaic — engineering closed; host acceptance deferred

Production integration and persistence corrections: [#1434](https://github.com/abeachco-git/alter_ego/actions/runs/47895506537) at `9a99578cb4b8ba406bd1179944b0e5f727f69239` passed 49/49 native and 17/17 pinned upstream checks, sanitizers, SQLite, binary and dependency/seed gates. Expanded production interaction and SQLite restart qualification, preserving concurrent startup changes, at `b2f5fe28154fd52e0d29eb8696d980a09438be65`, [Windows #1437](https://github.com/abeachco-git/alter_ego/actions/runs/47897040030), passed the same Windows/native/upstream/sanitizer/SQLite gates; [ArenaNet #556](https://github.com/abeachco-git/alter_ego/actions/runs/47897040013) and [dependency #1392](https://github.com/abeachco-git/alter_ego/actions/runs/47897040074) passed; [Wiki #166](https://github.com/abeachco-git/alter_ego/actions/runs/47897040056) passed. [Artifact 16094249973](https://github.com/abeachco-git/alter_ego/actions/runs/47897040030/artifacts/16094249973) independently retrieved: ZIP 6,279,610 bytes, SHA-256 `b211fa3c007e39371580ae6e22ff4b29a39e37b752d2b0c76cae7ba8d021c54c` matches Actions digest; DLL 9,546,240 bytes, SHA-256 `7c87924824e338e9b002411364e3eb140230521789eb565e9c82c2f4d5ba6147`. Six members passed ZIP integrity; PE32+ x64, UCRT, GetAddonDef, embedded 1.1.2.1437 and exact commit/run identity verified; LICENSE, notices and rotations match committed blobs. Accepted core/adapter blobs unchanged.

Production fixture now drives native move/resize and measured-settlement oracle, exact one-write commit, Escape and cancellation on scope/content/font/viewport/departure, disclosure, actual Collapse/Expand All, Full Width/Automatic, Hide/Show, default reset, sorting, character navigation/context callback, narrow-column preference cache, stable native IDs, large-fixture scroll access and visible overflow checks. Shared production settings decoder/writer is exercised with real SQLite close/reopen, injected save failure and retry, durable-state recovery, malformed extension preservation/reset, and frozen pre-mosaic reader compatibility. #1437 timed drag and resize at 0.409/0.431 ms mean with zero writes; two settlement frames, one save (2.856 ms peak including persistence). Idle/reflow/content preparation and comparative timing are recorded in [grid evidence](dashboard-grid.md). Prior #1433 typed storage is superseded; see rollback procedure there. All eleven cards use existing renderers and accepted adapter, no schema revision, main merge or release.

Lead accepted #1437 and owner authorized engineering closure on 2026-12-07. A/A1, B/B1 and C/C1 are closed; no further implementation package is required. The owner deferred actual Nexus acceptance (formerly Package D). Specialized offline sequences for scrolled drag/resize, both directions across measured table-scroll thresholds and all style/partial-data combinations were not separately executed; the lead accepted the residual qualification limits. These are not passed assertions or an active engineering assignment. See [deferred host acceptance](live-acceptance.md) and [production grid contract and evidence](dashboard-grid.md#c1-expanded-production-evidence--1437).

Earlier accepted geometry/adapter checkpoints: [A1 #1415](https://github.com/abeachco-git/alter_ego/actions/runs/47859868309), [B1 #1429](https://github.com/abeachco-git/alter_ego/actions/runs/47877339480). Full intermediate verification and source fingerprints remain in [geometry/adapter evidence](dashboard-grid.md) and the [pre-closure status snapshot](https://github.com/abeachco-git/alter_ego/blob/4c39680b695b362d3c6da58bbc7851d39f072a29/docs/development-status.md).

Wiki program A–E (including D1, development vendor seed and D2), D3 startup/selected diagnostic corrections and Statistics dashboard are closed on the roadmap. [Owner acceptance](live-acceptance.md) dated 2026-12-07 closes delivered live work; it is not evidence of each individual scenario or quantitative host measurement. Do not reopen without a concrete defect or new approval. #1391 moved startup preparation to joined workers, #1392 corrected selected acquisition diagnostics, #1396 corrected transport deferral/activity, and #1397 corrected Statistics drag/stacking. Older artifact gaps and intermediate failure reports are historical, not a demand to rebuild superseded DLLs. Do not assert independent retrieval of an old artifact where it was not recorded.

Known limitations: actual host timing/unload guarantees, full TSan, 20-character authenticated batch coverage and exceptional weapon/Revenant identity variants were not independently established. Source qualification and separate release gates remain distinct. No runtime, seed or distribution authorization is granted by this status file.

## Historical evidence index

Existing section links below resolve to the original pinned records. Consult only if relevant; do not load the ledger routinely.

<a id="package-a--public-database-foundation"></a> [Package A — public database foundation](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L5)

<a id="package-b--shared-seed-infrastructure"></a> [Package B — shared seed infrastructure](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L17)

<a id="package-b-corrective-follow-up-b8"></a> [Package B corrective follow-up (B8)](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L29)

<a id="package-c1--wiki-source-investigation"></a> [Package C1 — Wiki source investigation](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L35)

<a id="current-experimental-baseline--2026-12-05"></a> [Current experimental baseline — 2026-12-05](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L39)

<a id="current-reference-initialization-evidence"></a> [Current reference initialization evidence](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L70)

<a id="current-reference-efficiency-work"></a> [Current reference efficiency work](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L76)

<a id="current-seed-evidence"></a> [Current seed evidence](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L82)

<a id="collection-disclosure-verification"></a> [Collection disclosure verification](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L86)

<a id="outstanding-artifact-delivery"></a> [Outstanding artifact delivery](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L90)

<a id="outstanding-acceptance-and-limitations"></a> [Outstanding acceptance and limitations](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L94)

<a id="lead-agent-review"></a> [Lead-agent review](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L102)

<a id="historical-evidence"></a> [Historical evidence](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L106)

<a id="hybrid-seed-package-b-implementation"></a> [Hybrid seed Package B implementation](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L111)

<a id="package-c2a--wiki-acquisition-foundation-corrected-implementation-and-delivery-verified-owner-accepted"></a> [Package C2a — Wiki acquisition foundation (corrected implementation and delivery verified; owner accepted)](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L116)

<a id="package-c2b--wiki-reference-persistence-verified-implementation-and-delivery"></a> [Package C2b — Wiki reference persistence (verified implementation and delivery)](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L128)

<a id="package-c2b--lead-audit-corrections-verified-delivery-and-lead-accepted"></a> [Package C2b — Lead audit corrections (verified delivery and lead accepted)](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L138)

<a id="package-c2c--existing-consumers-lead-accepted"></a> [Package C2c — existing consumers (lead accepted)](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L149)

<a id="package-c3--wiki-seed-generation-and-integration"></a> [Package C3 — Wiki seed generation and integration](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L171)

<a id="c3-lead-audit-corrections"></a> [C3 lead audit corrections](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L184)

<a id="package-d--acquisition-and-progress-assistance-verified-runtime-delivery"></a> [Package D — acquisition and progress assistance (verified runtime delivery)](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L194)

<a id="owner-approved-shopping-extension--verified-delivery"></a> [Owner-approved Shopping extension — verified delivery](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L206)

<a id="lead-audit-corrections-and-depth-clarification--verified-runtime-delivery"></a> [Lead audit corrections and depth clarification — verified runtime delivery](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L220)

<a id="d1-reviewed-resource-evidence--verified-partial-delivery"></a> [D1 reviewed resource evidence — verified partial delivery](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L256)

<a id="d1-local-contextual-qualification--verified-offline-delivery"></a> [D1 local contextual qualification — verified offline delivery](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L264)

<a id="d1-canonical-amount-and-wallet-class-follow-up--verified-offline-delivery"></a> [D1 canonical amount and wallet-class follow-up — verified offline delivery](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L274)

<a id="d1-pragmatic-completion--verified-delivery-lead-audit-pending"></a> [D1 pragmatic completion — verified delivery; lead audit pending](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L284)

<a id="d1-lead-audit-corrections--verified-runtime-delivery"></a> [D1 lead-audit corrections — verified runtime delivery](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L296)

<a id="d1-completed-bulk-pilot--host-replay-implementation-checkpoint"></a> [D1 completed bulk pilot — host replay implementation checkpoint](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L304)

<a id="d1-final-lead-correction--verified-delivery-ready-for-lead-review"></a> [D1 final lead correction — verified delivery, ready for lead review](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L308)

<a id="development-vendor-seed--input-audit-incomplete"></a> [Development vendor seed — input audit (incomplete)](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L316)

<a id="development-vendor-seed--independent-arenanet-input-verification-wiki-replay-pending"></a> [Development vendor seed — independent ArenaNet input verification (Wiki replay pending)](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L326)

<a id="development-vendor-seed--verified-delivery"></a> [Development vendor seed — verified delivery](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L337)

<a id="d2--native-performance-qualification-and-verified-delivery"></a> [D2 — native performance qualification and verified delivery](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L359)

<a id="package-e--offline-qualification-checkpoint-2026-12-06-open"></a> [Package E — offline qualification checkpoint (2026-12-06; OPEN)](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L392)

<a id="package-e--independent-wiki-client-staging-and-replay-bound-historical-implementation-checkpoint"></a> [Package E — independent Wiki client staging and replay bound (historical implementation checkpoint)](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L446)

<a id="package-e--pinned-final-inputs-host-qualification-and-production-lifecycle"></a> [Package E — pinned final inputs, host qualification and production lifecycle](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L450)

<a id="recurring-production-activation--2026-12-06"></a> [Recurring production activation — 2026-12-06](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L476)

<a id="package-e--recurring-lifecycle-lead-audit-corrections"></a> [Package E — recurring lifecycle lead audit corrections](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L480)

<a id="1297--1378-upgrade-documentation-audit"></a> [#1297 → #1378 upgrade documentation audit](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L488)

<a id="d3--dll-1389-rejected-blocking-initial-game-startup"></a> [D3 — DLL #1389 rejected: blocking initial game startup](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L492)

<a id="d3--startup-correction-implementation-checkpoint"></a> [D3 — Startup correction implementation checkpoint](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L501)

<a id="d3--selected-acquisition-diagnostic-correction-implementation-checkpoint"></a> [D3 — selected acquisition diagnostic correction (implementation checkpoint)](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L507)

<a id="achievement-guildjen-search"></a> [Achievement GuildJen search](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L513)

<a id="statistics-smart-card-dashboard"></a> [Statistics smart-card dashboard](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L517)

<a id="refresh-admission-and-api-activity-correction"></a> [Refresh admission and API Activity correction](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L525)

<a id="statistics-dashboard-corrective-layout-and-drag-interaction"></a> [Statistics dashboard corrective layout and drag interaction](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L533)

<a id="owner-live-acceptance-and-roadmap-closure--2026-12-07"></a> [Owner live acceptance and roadmap closure — 2026-12-07](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L560)


## Consistency program — A3 shared status migration (source candidate; qualification pending)

A2.1 input checkpoint `c656bbcce60b071e86da937db4d164dea9ed3366` ([Windows #1464](https://github.com/abeachco-git/alter_ego/actions/runs/48107170646), [ArenaNet #594](https://github.com/abeachco-git/alter_ego/actions/runs/48107170768), [Wiki #205](https://github.com/abeachco-git/alter_ego/actions/runs/48107170620), [dependencies #1431](https://github.com/abeachco-git/alter_ego/actions/runs/48107170869) completed successfully as of A3 source work; independent A2.1 artifact/lead acceptance remains deferred). A3 migrates Skinventory and Achievements to shared scopes and independent optional diagnostics, retains exact ownership request receipts and prior per-credential failures, and distinguishes missing pinned definitions from active retrieval. Existing manual/demand paths and reset-sensitive Clears/Vault remain unchanged. Native and Windows qualification, exact artifact retrieval, equivalent-consumer review and independent lead acceptance remain outstanding. No A4 or live seed acquisition/publication authorized.
