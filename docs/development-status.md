# Development status

Current checkpoint summary, not a development log. Read this file at assignment start; consult only task-relevant historical evidence. Replace superseded checkpoints rather than append a running narrative. Detailed reports and exact hashes are retained in [the immutable 2026-12-07 evidence ledger](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md) and [earlier evidence](https://github.com/abeachco-git/alter_ego/blob/b29a710d41e261c2881688005fcdce04eebb90c2/docs/development-status.md). Use [roadmap](roadmap.md) for approved outstanding engineering, [live acceptance](live-acceptance.md) for host scenarios and [release checklist](release-checklist.md) for distribution gates.

## Statistics Collections presentation — qualified and delivered (2026-12-10)

Collections uses separate measured, right-aligned Owned and muted Total columns, blank unavailable totals, hover-only completion percentages and concise Finishers, Decorations and Recipes labels. Existing catalogue and freshness semantics remain unchanged. Exact runtime [`dcabc724964d304b202b4e7655f8c7e306c9c462`](https://github.com/abeachco-git/alter_ego/commit/dcabc724964d304b202b4e7655f8c7e306c9c462) passed [Windows #1587](https://github.com/abeachco-git/alter_ego/actions/runs/48639393752), required offline regressions, ASan/UBSan, SQLite, embedded identity, UCRT and distribution checks, [lifecycle #18](https://github.com/abeachco-git/alter_ego/actions/runs/48639393706), [ArenaNet #750](https://github.com/abeachco-git/alter_ego/actions/runs/48639393616), [Wiki #363](https://github.com/abeachco-git/alter_ego/actions/runs/48639393536) and [dependencies #1587](https://github.com/abeachco-git/alter_ego/actions/runs/48639393545).

Independently retrieved [artifact 16452623271](https://github.com/abeachco-git/alter_ego/actions/runs/48639393752/artifacts/16452623271); 6,592,856-byte ZIP passed CRC and matched SHA-256 `0e92aadef9837d7a5a0a1841516375bf529d00469d980ac9cd75e359bfbb6bde`. Verified actual 10,100,224-byte PE32+ x64 UCRT DLL, GetAddonDef, version 1.1.2.1587, attempt 1, run and commit identity, exact committed notices, and DLL SHA-256 `54e63774e23a6604ff291f652173a6b65cada02f6dbfab131c92334fb1f1b3b5`. Delivered ZIP contains DLL and notices. Host visual acceptance remains open; no release or main merge.

## Inline Library editing — qualified and delivered (2026-12-10)

Component, Equipment Set and saved Fashion primary editors occupy the existing Library detail panes, using existing draft, selection, navigation, reference, appearance and transaction helpers. Secondary reference, wardrobe import/capture, name and confirmation workflows remain separate. Exact runtime [`bb7fc36e9d36ff755ea1b8fe26a7226b2210dd5b`](https://github.com/abeachco-git/alter_ego/commit/bb7fc36e9d36ff755ea1b8fe26a7226b2210dd5b) passed [Windows #1582](https://github.com/abeachco-git/alter_ego/actions/runs/48610815182), including required native regressions, ASan/UBSan, SQLite benchmark, embedded identity, UCRT and distribution gates. Exact-commit [lifecycle #13](https://github.com/abeachco-git/alter_ego/actions/runs/48610815161), [ArenaNet #744](https://github.com/abeachco-git/alter_ego/actions/runs/48610815178), [Wiki #357](https://github.com/abeachco-git/alter_ego/actions/runs/48610815363) and [dependency #1581](https://github.com/abeachco-git/alter_ego/actions/runs/48610815166) passed.

Independently retrieved [artifact 16437166799](https://github.com/abeachco-git/alter_ego/actions/runs/48610815182/artifacts/16437166799); 6,556,552-byte archive passed CRC and matched SHA-256 `7fe52782a2d948a12dac00b06f8882d026c24a9048d5f180c924d768b54bbcc0`. Verified actual 10,056,704-byte PE32+ x64 UCRT DLL, GetAddonDef, version 1.1.2.1582, attempt 1, run and commit identity, both exact committed notices, and DLL SHA-256 `47b42c40f895df623c861c853cce1020b72ded5ae5c3a709d7f544122751270a`. Delivered ZIP contains DLL and notices. Engineering removed from roadmap; [owner in-game acceptance](live-acceptance.md) remains open. No main merge or release.

## Owner live acceptance and roadmap reconciliation — 2026-12-10

Owner accepted 64 of 66 functional scenarios without exceptions; only collection counts/account attribution and Search GuildJen were unselected. See [current acceptance](live-acceptance.md). Normal-use D1/D2, Package C, Package E modularization, dashboard, reminders, font controls, refresh and acquisition usage are accepted within that stated scope. Historical detailed scenarios and numerical measurements are not individually asserted. The broader Architecture E investigation remains open.

Font changes (`4dd5ad1d`) and ordinary refresh presentation (`1e970576`) are ancestors of independently verified #1566 (`7d46952c`), with owner acceptance of their functional scenarios; remove both roadmap entries. No independent re-extraction of the older artifacts in this documentation pass. Corrected Wiki reader-contract-2 publication [run 47831460359](https://github.com/abeachco-git/alter_ego/actions/runs/47831460359) succeeded; the [release](https://github.com/abeachco-git/alter_ego/releases/tag/wiki-reference-v2) records verified publication and retains legacy v1. Runtime identity checkpoint `a8f30052` precedes #1566. Owner explicitly closed acquisition identity reconciliation on 2026-12-10; remove the roadmap entry and retire the residual historical coverage/performance and matching development seed evidence reconciliation without asserting those measurements were established. Racial/cultural armor vendor coverage remains a separate open investigation. Statistics initial-layout work (`7aa2186a`, narrow drag follow-up `0f93ba07`, both included in verified #1566) is explicitly closed by owner direction on 2026-12-10 and removed from the roadmap. No separate first/reset-layout result or benchmark is asserted. Statistics collections engineering is qualified in the checkpoint below. Owner in-game acceptance remains open.

**Evidence archive:** [full pre-cleanup development status](https://github.com/abeachco-git/alter_ego/blob/92f9f96ebcfe5687724382109ed3f03dd6648320/docs/development-status.md) preserves every prior checkpoint and detailed measurement.

## Statistics collections — qualified (2026-12-10)

Exact runtime `0d4a4ed6477c395ef71340c968cc19691251eb04` delivers per-account exact identity matching, Wardrobe and Dyes denominators, and visible demand that survives account-worker contention. The [collection contract and qualification matrix](statistics-collections.md) record HTTP 200 from tokeninfo and all 19 authenticated account endpoints, the Standard and Full seed evidence, and the categories that report counts. Both profiles support Wardrobe and Dyes. Full can supply 11 further matching catalogues. Owner [in-game acceptance](live-acceptance.md) remains open.

All 50 local native regressions passed. The matching [Windows #1581](https://github.com/abeachco-git/alter_ego/actions/runs/48586305281) passed required native, sanitizer, SQLite, binary and distribution gates. Exact-commit [lifecycle #12](https://github.com/abeachco-git/alter_ego/actions/runs/48586305309), [ArenaNet #742](https://github.com/abeachco-git/alter_ego/actions/runs/48586305250), [Wiki #355](https://github.com/abeachco-git/alter_ego/actions/runs/48586305259) and [dependencies #1579](https://github.com/abeachco-git/alter_ego/actions/runs/48586305245) passed. Wiki attempt 2 recovered the first runner's package-install failure. A warm local run of the public projection on the published databases measured medians of 12.5 ms on Standard and 14.9 ms on Full with two synthetic accounts, and about 0.02 ms without collection evidence.

Independently retrieved [artifact 16425797141](https://github.com/abeachco-git/alter_ego/actions/runs/48586305281/artifacts/16425797141). The 6,555,683-byte archive passed CRC and matched the published SHA-256 `6eeb3a0b8b71f3caccb1a89b6b79beb226906b792382fcafdee8b441c77119c5`. The 10,054,656-byte DLL SHA-256 is `bef83445fb891faf59d3b264d86930a7dc3d480ebefcc7f18a84fea3892721d7`. PE32+ x64, UCRT imports, GetAddonDef, embedded version 1.1.2.1581, attempt 1, run and commit identity, and both committed notices were verified. The delivery ZIP contains the verified DLL and both notices.

## P0 shutdown safety — owner closed (2026-12-10)

#1569 exact runtime `9b82387628419cb1db5e9cab5311b4c3afc22e83` passed all five workflows; the subsequent runtime checkpoint `a4dd2b75b852e199b2910c21af8703e4ffcb77ea` and diagnostic `47cf4d1346a6b3f6a14e2a74bb491b7f2e8f3568` extend transport/metadata lifetimes and production UCRT testing. [Lifecycle #3](https://github.com/abeachco-git/alter_ego/actions/runs/48459923974) passes MSVC and every UCRT abrupt-exit/recovery scenario but fails the UCRT actual-unmap handle-retention gate. The owner explicitly closed P0 on 2026-12-10 and authorized removal from the engineering roadmap. This is an owner disposition, not a claim that the recorded actual-unmap failure passed, that independent lead qualification occurred, or that a production toolchain change was verified by this checkpoint. Retain [P0 evidence](p0-shutdown-qualification.md) for regression investigation; separate release gates remain unchanged.

<a id="architecture-package-e--engineering-closed-2026-12-09"></a>

## Architecture Package E — modularization subtask closed (2026-12-09)

Independent lead accepted the principal boundaries; final targeted review retained cohesive lifecycle, transaction and synchronization owners. The lead corrected the missing direct comparison include in `ComposableSemantics.h` without restoring the broad graph dependency. Final runtime `7d46952cc2d84b40eff1257a9a2214fd5c0da1d4`, [Windows #1566](https://github.com/abeachco-git/alter_ego/actions/runs/48420276842), [artifact 16342476471](https://github.com/abeachco-git/alter_ego/actions/runs/48420276842/artifacts/16342476471): all four exact-commit workflows passed, including native regressions, ASan/UBSan, SQLite, Windows UCRT, fixed artwork, identity and notices. Independently verified ZIP 6,684,803 bytes SHA-256 `bbc89c04c89ffe6b3bbb267a685d28775ea6261b7b9fdd190e401af17694ae75`; DLL 10,160,128 bytes SHA-256 `64f20756277ad6f82b57977176b0cdcf72212e66d811288895f251ceca5dc8b9`, PE32+ x64, ucrtbase.dll, GetAddonDef, version 1.1.2.1566, exact embedded commit/run and distribution notices.

Six principal implementation files collectively reduced 23,950 → 12,287 lines (48.7%, branch-wide including concurrent changes); 76 → 121 top-level C++ implementation files and 292 → 326 headers. #1563 complete compiler profile measured 114 native and 128 Windows translation units. #1564 profiling stopped during native compilation; final #1566 compiled and tested with native cache 94 hits/20 misses, UCRT 91 hits/38 misses and sanitizer 3 hits/0 misses. No equivalent pre-E timing baseline or complete post-48 dependency graph; no controlled compile or runtime speedup claim. See [closure evidence](package-e-modularization.md) and [architecture](architecture.md#application-responsibility-boundaries-architecture-package-e). Only the modularization/dependency-reduction assignment is closed and removed from the active roadmap; the broader architecture, technical debt and reliability Package E lead investigation remains open. [Modularization normal-use host acceptance](live-acceptance.md) was recorded on 2026-12-10; no exhaustive host audit asserted. No release, main integration or seed publication.

## Runtime performance Package D — engineering closed (2026-12-09)

Owner closes the performance program after independent lead acceptance of D1 and D2. D3 is closed without implementation or further investigation: no substantial additional work is authorized. Artwork and font retention are explicitly excluded from renewed investigation; general background, database/filesystem, extended-session memory and post-startup contention hypotheses do not justify another package. Synchronous render-thread persistence and cooperative network cancellation remain known limitations, not approved work or proven new host regressions. Retain D1 timing and existing lifecycle contracts; reconsider only on concrete evidence and separate owner authorization. No runtime changes, new builds, acquisition, main merge or release publication are required by this closure.

D1: runtime `955b5c8c069ed5e38f780440abe9116f53206766`, [Windows #1494](https://github.com/abeachco-git/alter_ego/actions/runs/48311112033), [artifact 16291651253](https://github.com/abeachco-git/alter_ego/actions/runs/48311112033/artifacts/16291651253). All four exact-commit workflows passed; the lead independently verified ZIP digest and CRCs, PE32+ x64 UCRT import, GetAddonDef export, embedded version 1.1.2.1494/commit/run and notices. DLL 9,721,344 bytes, SHA-256 `07b041425762c7b56ffa5649af7365cd03ed728858efc55f20bab4a75e0ac844`. See [D1 evidence](package-d1-idle-runtime.md). D1 removed from the roadmap; [host scenarios](live-acceptance.md#runtime-performance-d1--outstanding-host-qualification) remain separate.

### D2 — accepted and closed

Runtime `7fc5a98181f8e3eb9337cd2ae01a2ba94b2bea2f`, [Windows #1498](https://github.com/abeachco-git/alter_ego/actions/runs/48329751786), [artifact 16299760203](https://github.com/abeachco-git/alter_ego/actions/runs/48329751786/artifacts/16299760203). Exact-commit 50/50 native cases, sanitizer, SQLite, embedded identity/distribution and ArenaNet #639, Wiki #251, dependency #1476 passed. Actual archive and DLL independently verified; version 1.1.2.1498, 9,736,192-byte DLL SHA-256 `58dc71d3dee581ef96d47250ef070cf4412b4362aa9498d785588868610121f4`. Inventory ownership and selected/physical preparation consolidated; weak roster/order reuse, narrow account display and Compare source reads, duplicate component graphs removed and Used-by index preparation reused. Native 60,000-row retained-failure mutex hold median 22.034 ms to 1.632 us, unchanged selected/physical/Used-by preparation zero allocation calls; two-generation peak remains transient. Owner accepted immediate identity fence. See [full requirements and measurement ledger](package-d2-performance.md#final-qualification--dll-1498-2026-12-09) and [live scenarios](live-acceptance.md#runtime-performance-d2--outstanding-host-qualification). Offline engineering delivered; D2 removed from engineering roadmap. Independent lead source, CI and actual binary review accepted; live host testing remains separate. No D3 or main/release changes.

## Consistency Package C — independent lead accepted and closed (2026-12-09)

Final accepted runtime `d0eea382ab43976a70fe6c3d64f4ae37bc7f3549`, [Windows #1493](https://github.com/abeachco-git/alter_ego/actions/runs/48309284068), [DLL artifact 16288492311](https://github.com/abeachco-git/alter_ego/actions/runs/48309284068/artifacts/16288492311): 49/49 native regression suites, ASan/UBSan qualification, SQLite benchmark, Windows x64 UCRT, embedded version/assets, distribution notices and companion ArenaNet #633, Wiki #245 and dependency #1470 workflows passed. Artifact metadata: ZIP 6,408,426 bytes, SHA-256 `077ea79b4404be501379aa36d9e0312712f6172e3dfa5eac8e7fe7ecfcbc4ab0`. Independent archive/DLL inspection expressly owner-waived; no live host acceptance asserted. C1/C1.1/C1.2 UI presentation, C2/C2.1 workflows, C3 consolidation and C3.1 application-wide dead-code cleanup are lead accepted. See [C1](package-c1-ui-presentation.md), [C2](package-c2-ui-workflow.md), [C3](package-c3-ui-engineering.md) and [dead-code audit](package-c3-1-dead-code-audit.md). The broad lexical audit screened 517 first-party files; 58 obsolete function/method implementations, 16 state/constant definitions and two retired types removed (net 559 source lines, 29,039 bytes). Retain uncertain compatibility and optional paths; no performance or exhaustive reachability claim. Package C removed from roadmap; remaining [host checks](live-acceptance.md#ui-consistency-package-c--outstanding-host-qualification) remain owner-owned. No unrelated roadmap closure, main integration or publication.

## Current verified baselines

Active development is on `experiment/composable-loadouts`; main is the tested integration/seed publication branch. This is recorded delivery evidence, not a claim that the moving HEAD has passed CI.

| Baseline | Recorded verification |
| --- | --- |
| Experimental runtime (consistency program) | Lead-accepted A4 checkpoint `27cb7167972609ed184fb458d90deaec7867254f`, [Windows #1470](https://github.com/abeachco-git/alter_ego/actions/runs/48120874473); exact push workflows successful, prior combined A3.1/A4 lead independently verified the DLL. Not verification of moving HEAD or unrelated packages; live host acceptance remains separate. |
| Main integrated delivery | [Windows #1378](https://github.com/abeachco-git/alter_ego/actions/runs/47727452879), commit `1a1c9be90850496f5f3b977881ed7866d194345b`; all runtime gates and independent DLL verification passed. Not a public DLL release. |
| Recurring seed lifecycle | `2c6b9113627d08a8951a11a561931c6936493f8d`, [Wiki #90](https://github.com/abeachco-git/alter_ego/actions/runs/47733387184) and exact runtime/seed/dependency gates passed; synchronized `85b7bcd4532ef4c1b31ab669a624e43c48353823` passed eight main/experimental workflows. #1389 is rejected for blocking initial game startup despite CI. |

## Consistency program — Package A architectural closure (2026-12-08)

Independent architectural audit pinned to [`9b974761c40ba97609662158550e238f5df0f97e`](https://github.com/abeachco-git/alter_ego/commit/9b974761c40ba97609662158550e238f5df0f97e). **Closed: no substantial new in-scope opportunities established.** The prior combined lead audit accepted A3.1/A4 and all eleven original findings; this review did not repeat their runtime qualification. Exact accepted A4 `27cb7167972609ed184fb458d90deaec7867254f`: [Windows #1470](https://github.com/abeachco-git/alter_ego/actions/runs/48120874473), [ArenaNet #602](https://github.com/abeachco-git/alter_ego/actions/runs/48120874470), [Wiki #213](https://github.com/abeachco-git/alter_ego/actions/runs/48120874526), [dependency #1439](https://github.com/abeachco-git/alter_ego/actions/runs/48120874962) independently rechecked as successful. Prior lead verified DLL SHA-256 `0ff3e536dde4c522b5ec0f3c1fc4e9fb01d91f77bd6808375ca2dd21685c05ea`; artifact `16196340113` confirmed present, not re-extracted in this exploratory audit.

Independent source investigation beyond the original diff:

- **Admission and ownership:** `RefreshEngine.h` (`ClaimIds`, `ClaimScope`, wait/inspect), `RefreshPolicy.h` (`PlanAccountStorage`), `NativeAccounts.cpp` (`InspectStorageScope`, shared broker phases), `CharacterActivity.h` (ticketed session evidence), `PrivateAccountAcquisition.h` (`Admission`, `Execute`), `NativeProgress.h` (`FetchAchievements`), `PublicCatalog.h` (`DatasetAttempt`, `BeginDataset`). The public ID/scope, private credential/endpoint, achievement snapshot and character session keys represent materially different publication/coverage contracts; shared timing and owner-specific claims are appropriate. A universal owner or registry would not eliminate the domain policy and is not justified by a demonstrated duplicated operation.
- **Worker and transport lifecycle:** `BackgroundWorkers.h` (`WorkerGroup`, `CompletedAttempt`, `WaitForQueue`), `ArenaNetAdmission.h`, `ArenaNetTransport.cpp`, `HttpClient.cpp`, `AutoRefreshPolicy.h`, `AutoRefreshCore.h`; sampled actual launch/stop/claim call sites in GW2API, metadata, Native Accounts, Commerce, acquisition, achievements, owned skins, Clears and dllmain. One-shot ownership and transport accounting are shared. A bounded executor or further scheduling changes require measured contention and dependency analysis, not a speculative replacement of accepted worker/admission architecture.
- **Artwork:** `IconManager.cpp` (`Initialize`, `RequestStop`, `Shutdown`, `ProcessRequestQueue`, local/remote workers), `WikiImage.cpp` (corresponding lifecycle, preview/currency work), `ArtworkScheduling.h` (`PopFair`, `Promote`, `Take`, `DrainLocal`), `ArtworkRequest.h`, common `HttpClient` publication. The two owners share primitives but retain intentionally independent source pacing, local qualification, version identities and host texture handoff. Combining them without demonstrated benefit risks head-of-line blocking; no new shared queue abstraction proposed.
- **Status and diagnostics:** `RefreshStatusCore.h`, `RefreshUI.h`, `ApiActivity.h`, `InventoryView.cpp`, `AchievementView.cpp`, `SkinventoryView.cpp`, `SettingsView.cpp` and `dllmain.cpp` (`DescribeCharacterRefresh`, shared Characters/Compare projections and lazy rows). Scope/aggregate presentation, typed activity and transport counting have canonical owners; remaining surface-specific demand/coverage composition is not a demonstrated parallel status engine.

Excluded deliberately: active acquisition identity reconciliation and Package B acquisition/Commerce/data utilization; separately scoped UI, runtime performance and architecture investigations; ordinary refresh presentation follow-up; reset-sensitive Clears/Vault semantics; startup efficiency, hidden-window/Statistics profiling, Wiki incremental acquisition and CI seed dependency admission. Preserve these and all other outstanding roadmap/live-acceptance work. No measured performance claim, exhaustive correctness or data-integrity review, new runtime/seed CI, acquisition, live host exercise or implementation. Existing in-game verification remains separate. The current roadmap already contains no active consistency Package A entry; no roadmap deletion is necessary (unrelated historical Package A references concern other programs). Historical implementation and acceptance evidence below is retained; any pending qualification wording in those historical checkpoints is superseded by this closure for consistency Package A only.

## Consistency program — A4 diagnostic consolidation (historical implementation record)

Superseded by the accepted A4/Package A closure above. Detailed findings, equivalent-consumer review and source checkpoints are retained in the immutable prior revision; do not reopen without evidence.

<a id="a4-original-findings-reconciliation-historical-source-disposition"></a> [Archived checkpoint](https://github.com/abeachco-git/alter_ego/blob/92f9f96ebcfe5687724382109ed3f03dd6648320/docs/development-status.md#a4-original-findings-reconciliation-historical-source-disposition)

<a id="equivalent-consumer-reconciliation"></a> [Archived checkpoint](https://github.com/abeachco-git/alter_ego/blob/92f9f96ebcfe5687724382109ed3f03dd6648320/docs/development-status.md#equivalent-consumer-reconciliation)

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

Exact runtime `ea72fa5da949fbcd7f5d8ef6c4678ff98c865a14`: [Windows #1444](https://github.com/abeachco-git/alter_ego/actions/runs/47918139207), 49/49 native regression suites, ASan/UBSan, SQLite benchmark, embedded resources/version, UCRT and notices checks passed. [ArenaNet #567](https://github.com/abeachco-git/alter_ego/actions/runs/47918139084), [Wiki #177](https://github.com/abeachco-git/alter_ego/actions/runs/47918139078) and [dependency #1403](https://github.com/abeachco-git/alter_ego/actions/runs/47918139258) passed. Independently retrieved [artifact 16103602725](https://github.com/abeachco-git/alter_ego/actions/runs/47918139207/artifacts/16103602725): ZIP 6,297,340 bytes, SHA-256 `0787e4bc78fae13dfd15cbedf5a123624fd075b18ce69c855910c734616afe53`; DLL 9,569,792 bytes, SHA-256 `541e840b69bcc07a8b05c29466c574b75621dc2a59b3d573a2cd178e2e906d56`. Archive CRC, PE32+ x64, UCRT imports without MSVCRT, GetAddonDef export, embedded version 1.1.2.1444 / attempt 1 / exact run and commit, and license/notices Git blobs verified. Session-only UTC occurrence identity and monotonic snooze; local immutable schedule qualification; protected stacked render notification and optional Windows sound; callback-drained teardown. Native state, menu and preference fixtures passed. Initial #1443 fixture compilation failure corrected in #1444 without weakening tests. Independent portable reminder-core ASan/UBSan harness passed; synthetic empty-state admission measured approximately 1.9 ns per iteration with zero allocations, excluding snapshot acquisition and rendering. Owner accepted event reminders, sound, popup and snooze on 2026-12-10; individual focus/unload edge-case results remain unasserted. No main merge or public release.

### Startup efficiency — closed 2026-12-08

**Owner closure (2026-12-08):** Startup efficiency Packages A/A1, B/B1/B2 and C/C1 are qualified, tested and accepted by the owner; engineering and live acceptance are closed. Final recorded runtime checkpoint `facda44fe6665e52130a7dcc760ac9ed8d59ffec`: [Windows #1452](https://github.com/abeachco-git/alter_ego/actions/runs/47976122154), [ArenaNet #579](https://github.com/abeachco-git/alter_ego/actions/runs/47976122289), [Wiki #189](https://github.com/abeachco-git/alter_ego/actions/runs/47976122195) and [dependency #1415](https://github.com/abeachco-git/alter_ego/actions/runs/47976122174) passed. Windows passed the opt-in production startup benchmark and required native, sanitizer, SQLite, UCRT, resource/version and notice gates. [DLL artifact 16132431095](https://github.com/abeachco-git/alter_ego/actions/runs/47976122154/artifacts/16132431095) is recorded by Actions (ZIP SHA-256 `78e422e2f428655c8c98c7093c56412fea3fdedc540962dd8b9cce84ed00e5ef`); this documentation closure does not independently re-download or verify its bytes. Owner acceptance is not a claim of separately recorded scenario-specific host timings. Retain historical evidence and regression contracts in [startup efficiency](startup-efficiency.md); reopen only for concrete new defects or separate approval.

### Startup efficiency Package A (historical evidence)

Superseded by the 2026-12-08 final owner closure above. See [startup efficiency](startup-efficiency.md) and the immutable prior status for exact A/A1/B/B1/B2 measurements, builds and handoffs.

<a id="startup-efficiency-package-b-lead-accepted"></a> [Archived checkpoint](https://github.com/abeachco-git/alter_ego/blob/92f9f96ebcfe5687724382109ed3f03dd6648320/docs/development-status.md#startup-efficiency-package-b-lead-accepted)

<a id="ordinary-refresh-presentation-correction--initial-implementation"></a>
[Full initial implementation evidence](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L548)

Ordinary refresh presentation correction closed by the owner on 2026-12-10; source `1e970576` precedes independently verified #1566. Separate retained coverage, activity, failure evidence and eligibility. Initial implementation removes false item-map/Shopping coverage warnings, uses immutable Inventory/Statistics coverage, retains prior verified data and errors on local deferral, and shares conservative stock eligibility; never infer affordability or shortage from failed/missing data. Preserve [reset-sensitive policy](freshness.md#reset-sensitive-exceptions-owner-directive-2026-12-07).

<a id="refresh-admission-follow-up-audit"></a>
[Prior follow-up audit and reproductions](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L540)

Roster neutral outcomes, superseded repair ticket baselines, speculative activity persistence, cleanup and progress retirement were corrected in source. #1398 failed compilation on a new aggregate string initializer; explicit initialization and retry-deadline assertion were required. Skin ownership/non-reset achievement deferral follow-up is in the ordinary correction. These were historical checkpoint limitations. Subsequent verified #1396 and #1566 plus scoped owner acceptance close ordinary refresh presentation; no exhaustive shared-consumer audit closure claimed.

<a id="acquisition-identity-reconciliation--currency-component-checkpoint"></a>
[Currency qualification evidence](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L552)
<a id="acquisition-identity-reconciliation--implementation-checkpoint"></a>
[Current implementation evidence](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md#L556)

Owner-approved retained #71 evidence and production #81/#474 catalogs only; preliminary replay recovered 3,120 dungeon currency components per profile, zero repeat writes; conflicting identity vetoed. Wallet aliases, structured restrictions/archive classification, canonical page corroboration and worker-side same-skin projection are implementation checkpoints. Corrected reader-contract-2 seed publication succeeded in run 47831460359, runtime identity changes precede verified #1566, and ordinary acquisition use is owner accepted. Closed by owner direction on 2026-12-10. Residual full before/after coverage/performance and matching development seed delivery evidence are not independently established and are no longer required by this assignment. No new live collection or republishing.

## Closed engineering and owner disposition

<a id="package-b1--b11--lead-accepted"></a>
<a id="package-b2--independent-lead-accepted-engineering-closed"></a>
### Acquisition and Commerce consistency — Package B closed 2026-12-08

Independent lead accepted B1, B1.1 and B2, covering all ten original findings. Final runtime `5beb6cda9b35d0eb53d1d10665caadfff98fc329`, [Windows #1478](https://github.com/abeachco-git/alter_ego/actions/runs/48159655045): 49/49 native regressions, ASan/UBSan, SQLite benchmark, Windows x64 UCRT, embedded assets/version and distribution notices passed; [ArenaNet #614](https://github.com/abeachco-git/alter_ego/actions/runs/48159655014), [Wiki #225](https://github.com/abeachco-git/alter_ego/actions/runs/48159655068) and [dependencies #1451](https://github.com/abeachco-git/alter_ego/actions/runs/48159655018) passed. Recorded verified [artifact 16217205333](https://github.com/abeachco-git/alter_ego/actions/runs/48159655045/artifacts/16217205333): ZIP SHA-256 `9b4f18874a945e667d7e617c66c88b1be879a7f11502867d4bdbbd84df5e00b4`; DLL 9,646,080 bytes, SHA-256 `3c853586be1c9ebddc62a678524b2ef91cf09d99ccda8870255fabfbb2f12749`. Supersedes #1474/#1475; no further engineering package required.

Canonical acquisition, independent artwork demand, exact vendor actions, qualified estimate fallback/classification, shared market projection and semantic resource availability are consolidated. [Full requirements reconciliation and qualification](package-b1-consolidation.md) preserves all intermediate checkpoints, coverage evidence and limitations; [pre-cleanup status](https://github.com/abeachco-git/alter_ego/blob/17c4a6b19b43b581d1681f7bdd47b7a086702c5e/docs/development-status.md) preserves the original delivery record. [Owner live acceptance](live-acceptance.md#acquisition-consistency-package-b11--b2--deferred-live-acceptance) is accepted for the selected ordinary-use scenarios on 2026-12-10. Racial vendor coverage and new product opportunities remain separate roadmap investigations, not unfinished cleanup. No new live acquisition, seed regeneration, schema change, main merge or release.

<a id="statistics-mosaic-package-cc1-offline-qualified-candidate-host-acceptance-deferred"></a>
### Statistics mosaic — engineering and ordinary host acceptance closed

Production integration and persistence corrections: [#1434](https://github.com/abeachco-git/alter_ego/actions/runs/47895506537) at `9a99578cb4b8ba406bd1179944b0e5f727f69239` passed 49/49 native and 17/17 pinned upstream checks, sanitizers, SQLite, binary and dependency/seed gates. Expanded production interaction and SQLite restart qualification, preserving concurrent startup changes, at `b2f5fe28154fd52e0d29eb8696d980a09438be65`, [Windows #1437](https://github.com/abeachco-git/alter_ego/actions/runs/47897040030), passed the same Windows/native/upstream/sanitizer/SQLite gates; [ArenaNet #556](https://github.com/abeachco-git/alter_ego/actions/runs/47897040013) and [dependency #1392](https://github.com/abeachco-git/alter_ego/actions/runs/47897040074) passed; [Wiki #166](https://github.com/abeachco-git/alter_ego/actions/runs/47897040056) passed. [Artifact 16094249973](https://github.com/abeachco-git/alter_ego/actions/runs/47897040030/artifacts/16094249973) independently retrieved: ZIP 6,279,610 bytes, SHA-256 `b211fa3c007e39371580ae6e22ff4b29a39e37b752d2b0c76cae7ba8d021c54c` matches Actions digest; DLL 9,546,240 bytes, SHA-256 `7c87924824e338e9b002411364e3eb140230521789eb565e9c82c2f4d5ba6147`. Six members passed ZIP integrity; PE32+ x64, UCRT, GetAddonDef, embedded 1.1.2.1437 and exact commit/run identity verified; LICENSE, notices and rotations match committed blobs. Accepted core/adapter blobs unchanged.

Production fixture now drives native move/resize and measured-settlement oracle, exact one-write commit, Escape and cancellation on scope/content/font/viewport/departure, disclosure, actual Collapse/Expand All, Full Width/Automatic, Hide/Show, default reset, sorting, character navigation/context callback, narrow-column preference cache, stable native IDs, large-fixture scroll access and visible overflow checks. Shared production settings decoder/writer is exercised with real SQLite close/reopen, injected save failure and retry, durable-state recovery, malformed extension preservation/reset, and frozen pre-mosaic reader compatibility. #1437 timed drag and resize at 0.409/0.431 ms mean with zero writes; two settlement frames, one save (2.856 ms peak including persistence). Idle/reflow/content preparation and comparative timing are recorded in [grid evidence](dashboard-grid.md). Prior #1433 typed storage is superseded; see rollback procedure there. All eleven cards use existing renderers and accepted adapter, no schema revision, main merge or release.

Lead accepted #1437 and owner authorized engineering closure on 2026-12-07. A/A1, B/B1 and C/C1 are closed; no further implementation package is required. The owner accepted ordinary Nexus mosaic interactions on 2026-12-10; collections are separate and unselected. Specialized offline sequences for scrolled drag/resize, both directions across measured table-scroll thresholds and all style/partial-data combinations were not separately executed; the lead accepted the residual qualification limits. These are not passed assertions or an active engineering assignment. See [owner acceptance](live-acceptance.md) and [production grid contract and evidence](dashboard-grid.md#c1-expanded-production-evidence--1437).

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


## Superseded A3/A3.1 checkpoints

Accepted A4 supersedes these earlier source and lead-pending records. <a id="consistency-program--a3-shared-status-migration-source-candidate-qualification-pending"></a> [Archived evidence](https://github.com/abeachco-git/alter_ego/blob/92f9f96ebcfe5687724382109ed3f03dd6648320/docs/development-status.md#consistency-program--a3-shared-status-migration-source-candidate-qualification-pending)

<a id="consistency-program--a31-focused-lead-corrections-qualified-lead-acceptance-pending"></a> [Archived evidence](https://github.com/abeachco-git/alter_ego/blob/92f9f96ebcfe5687724382109ed3f03dd6648320/docs/development-status.md#consistency-program--a31-focused-lead-corrections-qualified-lead-acceptance-pending)
