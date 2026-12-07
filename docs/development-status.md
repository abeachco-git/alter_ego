# Development status

Current checkpoint summary, not a development log. Read this file at assignment start; consult only task-relevant historical evidence. Replace superseded checkpoints rather than append a running narrative. Detailed reports and exact hashes are retained in [the immutable 2026-12-07 evidence ledger](https://github.com/abeachco-git/alter_ego/blob/b3cdb858d227bc9f39056bc55442652eb176235b/docs/development-status.md) and [earlier evidence](https://github.com/abeachco-git/alter_ego/blob/b29a710d41e261c2881688005fcdce04eebb90c2/docs/development-status.md). Use [roadmap](roadmap.md) for approved outstanding engineering, [live acceptance](live-acceptance.md) for host scenarios and [release checklist](release-checklist.md) for distribution gates.

## Current verified baselines

Active development is on `experiment/composable-loadouts`; main is the tested integration/seed publication branch. This is recorded delivery evidence, not a claim that the moving HEAD has passed CI.

| Baseline | Recorded verification |
| --- | --- |
| Experimental runtime | Exact qualification commit `6c8943e3cea0f5e40391e24fae7448e45521d80c`, [Windows #1429](https://github.com/abeachco-git/alter_ego/actions/runs/47877339480), 48/48 native regressions and 17/17 pinned upstream checks; ASan/UBSan, SQLite benchmark, resource/version/UCRT/notices gates passed. [ArenaNet #546](https://github.com/abeachco-git/alter_ego/actions/runs/47877339937), [Wiki #156](https://github.com/abeachco-git/alter_ego/actions/runs/47877339532) and [dependency #1382](https://github.com/abeachco-git/alter_ego/actions/runs/47877339352) passed. [Artifact 16084529903](https://github.com/abeachco-git/alter_ego/actions/runs/47877339480/artifacts/16084529903) independently retrieved: ZIP 6,216,120 bytes, SHA-256 `1577b57df4119d4615efcbef2a90bf2f9d489260efda7779279699bf8c6a72e4` matches Actions digest; DLL 9,468,416 bytes, SHA-256 `b1003045060b6e658ee739225cb52fa65bd8ea84466d440a2ef33abb4b9d0014`. All six ZIP members passed integrity testing. PE32+ x64, UCRT import, GetAddonDef export, embedded version 1.1.2.1429, exact commit and run identity verified; LICENSE and THIRD_PARTY_NOTICES.txt match committed Git blobs. Package B1 correction integration baseline, not production Statistics mosaic activation or host acceptance; concurrent later changes require separate verification. |
| Main integrated delivery | [Windows #1378](https://github.com/abeachco-git/alter_ego/actions/runs/47727452879), commit `1a1c9be90850496f5f3b977881ed7866d194345b`; all runtime gates and independent DLL verification passed. Not a public DLL release. |
| Recurring seed lifecycle | `2c6b9113627d08a8951a11a561931c6936493f8d`, [Wiki #90](https://github.com/abeachco-git/alter_ego/actions/runs/47733387184) and exact runtime/seed/dependency gates passed; synchronized `85b7bcd4532ef4c1b31ab669a624e43c48353823` passed eight main/experimental workflows. #1389 is rejected for blocking initial game startup despite CI. |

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

### Statistics mosaic Package C/C1 (offline qualified candidate; host acceptance deferred)

Production integration and persistence corrections: [#1434](https://github.com/abeachco-git/alter_ego/actions/runs/47895506537) at `9a99578cb4b8ba406bd1179944b0e5f727f69239` passed 49/49 native and 17/17 pinned upstream checks, sanitizers, SQLite, binary and dependency/seed gates. Expanded production interaction and SQLite restart qualification, preserving concurrent startup changes, at `b2f5fe28154fd52e0d29eb8696d980a09438be65`, [Windows #1437](https://github.com/abeachco-git/alter_ego/actions/runs/47897040030), passed the same Windows/native/upstream/sanitizer/SQLite gates; [ArenaNet #556](https://github.com/abeachco-git/alter_ego/actions/runs/47897040013) and [dependency #1392](https://github.com/abeachco-git/alter_ego/actions/runs/47897040074) passed; [Wiki #166](https://github.com/abeachco-git/alter_ego/actions/runs/47897040056) still running at recording. [Artifact 16094249973](https://github.com/abeachco-git/alter_ego/actions/runs/47897040030/artifacts/16094249973) independently retrieved: ZIP 6,279,610 bytes, SHA-256 `b211fa3c007e39371580ae6e22ff4b29a39e37b752d2b0c76cae7ba8d021c54c` matches Actions digest; DLL 9,546,240 bytes, SHA-256 `7c87924824e338e9b002411364e3eb140230521789eb565e9c82c2f4d5ba6147`. Six members passed ZIP integrity; PE32+ x64, UCRT, GetAddonDef, embedded 1.1.2.1437 and exact commit/run identity verified; LICENSE, notices and rotations match committed blobs. Accepted core/adapter blobs unchanged.

Production fixture now drives native move/resize and measured-settlement oracle, exact one-write commit, Escape and cancellation on scope/content/font/viewport/departure, disclosure, actual Collapse/Expand All, Full Width/Automatic, Hide/Show, default reset, sorting, character navigation/context callback, narrow-column preference cache, stable native IDs, large-fixture scroll access and visible overflow checks. Shared production settings decoder/writer is exercised with real SQLite close/reopen, injected save failure and retry, durable-state recovery, malformed extension preservation/reset, and frozen pre-mosaic reader compatibility. #1437 timed drag and resize at 0.409/0.431 ms mean with zero writes; two settlement frames, one save (2.856 ms peak including persistence). Idle/reflow/content preparation and comparative timing are recorded in [grid evidence](dashboard-grid.md). Prior #1433 typed storage is superseded; see rollback procedure there. All eleven cards use existing renderers and accepted adapter, no schema revision, main merge or release.

Owner explicitly deferred in-game testing 2026-12-07. Native fixture does not establish live Nexus visual/scrollbar behavior, real private-account refresh/retrieval, callbacks during actual host unload, or GPU/FPS. Lifecycle wiring is source-traced; actual game execution and screenshots remain deferred. Dedicated production fixture sequences for dragging/resizing while scrolled, both directions across measured table-scroll thresholds, and all style/partial-data combinations were not separately completed; retain these as additional qualification, not passed assertions. Keep C1 open for independent lead review and any remaining offline scenarios; Package D is deferred host qualification, not an automatic acceptance.

### Startup efficiency Package A

Lead accepts `4e41bc3d7d732043cbab34714aaa3fb09c5e63ee`, [Windows #1409](https://github.com/abeachco-git/alter_ego/actions/runs/47846351633), exact artifact 16072248444 (archive SHA-256 c3b202c673ce38990315bd3852d447e503536e90320b4a2f04f893f8d4849313), 46/46 native regressions, ASan/UBSan, SQLite, UCRT, resources/version/notices and independent delivery. Baseline `1ddee87b7808551eec0273caf5e724f4f9651fc1`. Standard combined projection median 507.481 -> 158.750 ms, peak 36676 -> 24132 KiB; Full 509.201 -> 159.068 ms, peak 36688 -> 24144 KiB. Five warm-cache independent native Debug processes per mode; not total startup or Windows timing. Inputs and explicitly transferred requirements retained in [startup efficiency](startup-efficiency.md). A1 engineering complete, final lead acceptance pending: `26d7690aa32f64af16c0d9d5f8a6bf7a317f3890`, [Windows #1412](https://github.com/abeachco-git/alter_ego/actions/runs/47853431092), 47/47 native tests, sanitizer, SQLite, production category benchmark, UCRT/resources/version/notices and exact seed/dependency gates passed. [Artifact 16074798358](https://github.com/abeachco-git/alter_ego/actions/runs/47853431092/artifacts/16074798358) independently retrieved and verified; DLL 9,427,968 bytes, SHA-256 `4b39834531d08d80d0ed705903afb3b5443a58050ec43425570133a6471e827b`. All eight timing boundaries, shared category publication/rebuild and malformed Commerce regression gaps corrected. Both production profiles have 50 categories/10,582 memberships; isolated allocation probe showed 473 -> 470 calls with no meaningful live rebuild regression. Complete host/installation qualification explicitly transferred in [handoff](startup-efficiency.md). No B/C architecture changes or live acceptance claimed.

### Startup efficiency Package B (open)

**B1 lead corrections:** source candidate includes independent host activation, optional-owner admission and restore-qualified preference persistence. Exact-commit CI, DLL verification and remaining owner qualification are open; see [B1 qualification](startup-efficiency.md#package-b1--lead-corrections-engineering-candidate-qualification-open).


Exact runtime commit `7dfb29b577666ec2abcca523a8bb77bfdfb17d4f`, [Windows #1416](https://github.com/abeachco-git/alter_ego/actions/runs/47864718401), 47/47 native regressions, required ASan/UBSan, SQLite benchmark, resource/version/UCRT/notices checks passed. [ArenaNet #530](https://github.com/abeachco-git/alter_ego/actions/runs/47864718423), [Wiki #140](https://github.com/abeachco-git/alter_ego/actions/runs/47864718240) and [dependency #1366](https://github.com/abeachco-git/alter_ego/actions/runs/47864718499) passed. [Artifact 16081185039](https://github.com/abeachco-git/alter_ego/actions/runs/47864718401/artifacts/16081185039) independently retrieved and verified: ZIP 6,194,659 bytes, SHA-256 `1e6f77f83921a2fd82c8250ae8fc07e1144dc90e94e976fead9b44d3c7515817`; DLL 9,436,672 bytes, SHA-256 `d05d3a6e2ac0f6d373dfe26828af30e94917187646c28a8d6f282ce8e6e7d1f5`; PE32+ x64/UCRT, GetAddonDef, version 1.1.2.1416 and exact commit/run identity verified. License and notices match Git blobs. Early qualified Quick Access, separate core admission before achievement definitions and Skinventory catalog/mapping, dependency-fenced tabs and demand, optional-failure isolation and partial-startup save/unload implemented. Subsequent engineering candidates: `40e495d69c2300811b511d81d9daaf1cbed40be2` ([Windows #1420](https://github.com/abeachco-git/alter_ego/actions/runs/47868106930)) decouples Wiki installation and consumers from core admission; `5754e77ff37a714abc05684b3c52ff5b936b17ba` ([Windows #1422](https://github.com/abeachco-git/alter_ego/actions/runs/47869264201)) adds non-preemptive visible-demand priority. Both passed exact CI. Verified development delivery #1422 (commit `5754e77ff37a714abc05684b3c52ff5b936b17ba`): 48/48 native, ASan/UBSan, SQLite, resources/version/UCRT/notices, ArenaNet #537, Wiki #147 and dependency #1373 passed. [Artifact 16081383848](https://github.com/abeachco-git/alter_ego/actions/runs/47869264201/artifacts/16081383848) independently retrieved: ZIP SHA-256 `a6e519f5c1604f92745638b8d1413ecb685f2671593cdc219c4d18394be90ec8`, DLL 9,438,720 bytes SHA-256 `61aa8812a11ff53a1476a0e2a99b1b404744a4c2694130dabaf74a323479b469`; x64/UCRT, notices and exact build identity verified. Verified #1424: `c30aebb91d855f5a228bdfc186b3a6be26516c8a`, [Windows run](https://github.com/abeachco-git/alter_ego/actions/runs/47874366283), 48/48 native and all required gates; [artifact 16084821379](https://github.com/abeachco-git/alter_ego/actions/runs/47874366283/artifacts/16084821379), ZIP SHA-256 `ae2738860d4bc001f8813535bb3cc74903b96183f90df4571b56ca2140c8db3d`, DLL 9,447,424 bytes SHA-256 `4fd9145459d13ebaed3c7384be480dbb8fd808e96e086f1a695b44b246f3d999`. Exact embedded version/run/commit, PE32+ x64/UCRT and notices verified. Early shell and compact saved-loadout admission precede ArenaNet. Next increment stages qualified private observations and identities before public seed/reference work; full enriched core still waits for its reference prerequisites. Early Options, mixed-owner and production-size whole-runtime timing/memory qualification remain outstanding. Keep Package B open. [Detailed evidence and remaining work](startup-efficiency.md#package-b--core-and-optional-catalog-readiness-increment).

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

**Statistics mosaic grid Package B/B1 — B architecture accepted; B1 verified delivery, independent lead review pending.** [Audited B baseline #1421](https://github.com/abeachco-git/alter_ego/actions/runs/47869102144). Exact qualification commit `6c8943e3cea0f5e40391e24fae7448e45521d80c`, [Windows #1429](https://github.com/abeachco-git/alter_ego/actions/runs/47877339480), 48/48 native regressions and 17/17 pinned upstream checks; ASan/UBSan, SQLite benchmark, resource/version/UCRT/notices gates passed. [ArenaNet #546](https://github.com/abeachco-git/alter_ego/actions/runs/47877339937), [Wiki #156](https://github.com/abeachco-git/alter_ego/actions/runs/47877339532) and [dependency #1382](https://github.com/abeachco-git/alter_ego/actions/runs/47877339352) passed. [Artifact 16084529903](https://github.com/abeachco-git/alter_ego/actions/runs/47877339480/artifacts/16084529903) independently retrieved: ZIP 6,216,120 bytes, SHA-256 `1577b57df4119d4615efcbef2a90bf2f9d489260efda7779279699bf8c6a72e4` matches Actions digest; DLL 9,468,416 bytes, SHA-256 `b1003045060b6e658ee739225cb52fa65bd8ea84466d440a2ef33abb4b9d0014`. All six ZIP members passed integrity testing. PE32+ x64, UCRT import, GetAddonDef export, embedded version 1.1.2.1429, exact commit and run identity verified; LICENSE and THIRD_PARTY_NOTICES.txt match committed Git blobs. Mode switching changed zero card rectangles; native header/body IDs, allocations, constrained body measurement, preferred footprints and actual host ContentSize extent (excluding the edit tail) remain invariant. The deliberately underestimated character card preview was 9 rows versus an initial 10 and measured 13; six rectangles changed in the measured arrangement, the unrelated card remained stable, settlement took two frames, no preference write occurred before measurement, and the single qualified commit persisted the accepted footprint. Widening reused the previously measured width and restored 10 rows. Complete core-oracle layout, preference equality, repeated preview, cancellation during pending viewport/revision changes, responsive round-trip and fresh reopen assertions passed. Minimal core resize-height transaction extension with unchanged collision/compaction algorithms; original 17 upstream expectations retained. Production Statistics unchanged; no new dependencies or schema changes. Separate Package C authorization and actual host acceptance required. [B1 correction contract, results, limits and handoff](dashboard-grid.md#package-b1--lead-audit-corrections-and-qualification).

**Statistics mosaic grid Package A1 — verified delivery, lead accepted.** Exact corrected runtime commit `3f79c22718f33bdfba0aebc688e6bd7113ec6ed3`, [Windows #1415](https://github.com/abeachco-git/alter_ego/actions/runs/47859868309), 47/47 native regressions, required sanitizers, SQLite benchmark, resource/version/UCRT/notices checks and 17/17 upstream checks passed. [Dependency #1364](https://github.com/abeachco-git/alter_ego/actions/runs/47859868267), [ArenaNet #528](https://github.com/abeachco-git/alter_ego/actions/runs/47859868353), [Wiki #138](https://github.com/abeachco-git/alter_ego/actions/runs/47859868351) passed. [Artifact 16078910482](https://github.com/abeachco-git/alter_ego/actions/runs/47859868309/artifacts/16078910482) independently retrieved and verified, archive SHA-256 `bd1a3891933893840eec2e07432d4ab9be955c7c88f046f75896f8d26c5dbcc4`; DLL 9,429,504 bytes, SHA-256 `dbb82ae09df46510ae2044d5a8f3722b058e909c24023ff23c69da8f66be9c11`, PE32+ x64/UCRT, GetAddonDef, linked version 1.1.2.1415 and exact commit/run identity; license and notices match committed Git blobs. All three lead findings and the additional mixed initial-placement restoration regression corrected; original 4,000 mixed and 10,000 narrow sequences plus 4,000 dynamic and 2,000 initial-policy reopen/round-trip cases pass. [Geometry contract and evidence](dashboard-grid.md). Package B separate authorization; no UI activation or host acceptance claimed.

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

