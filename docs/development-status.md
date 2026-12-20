# Development status

Current qualified checkpoints, not a development log. Active development is `experiment/composable-loadouts`; main is the integration and scheduled seed publication branch. A qualified runtime is not qualification of moving HEAD.

- [Roadmap](roadmap.md): outstanding work only.
- [Live acceptance](live-acceptance.md): owner gameplay checks.
- [Release checklist](release-checklist.md): independent publication gates.
- [Archived evidence through 2026-12-19](https://github.com/abeachco-git/alter_ego/blob/cbe3ca28120de299b8cd62c916acc39865fd3ae1/docs/development-status.md): complete previous ledger, exact commits, runs, artifact sizes/hashes, historical anchors and earlier evidence links. Consult only relevant checkpoints. Historical instructions are not current authority.

## Latest qualified experimental build

[Windows #1986](https://github.com/abeachco-git/alter_ego/actions/runs/50684795893), attempt 1, runtime `80ef40f630b07fdae93c4d6b6b95327a3a42c5e5`: Inventory footer/tooltip, List, Groups, physical Inventory and item detail share the selected item and wallet publication. Qualified zero and empty observations survive independently of API state; physical Inventory shows material/wallet zeros, and existing other-view filters are unchanged. Actual API contributions and empty API receipts use the same freshness resolver. Independent acquisition, propagation, precedence and manual refresh are unchanged. Focused local regressions and native test syntax, required offline tests, ASan/UBSan, SQLite benchmark, UCRT build/distribution, lifecycle #381, dependency #2091, ArenaNet #1255 and Wiki #876 passed.

[Artifact 17389218693](https://github.com/abeachco-git/alter_ego/actions/runs/50684795893/artifacts/17389218693) independently verified and privately delivered. DLL 1.1.2.1986, 11,249,664 bytes, SHA-256 `608aa58d33555ed64c4a1c5bcafa2462487d649409b98747b189fe43e577d800`; ZIP SHA-256 `ce6383db7637334ce35549da91604f98ad93cec7458f94275ebdbdef4a3c589c`. Embedded build/run/commit, PE32+ x64 UCRT, GetAddonDef export, archive integrity and notices verified. Owner gameplay checks pending; no main merge or release.

## Previous qualified experimental checkpoints

[Windows #1974](https://github.com/abeachco-git/alter_ego/actions/runs/50550637664), attempt 1, runtime `da55b1289f2d8ca5ca9d8859eae027a84367a29c`: corrected shared pending-Live deferral without invalidating qualified evidence, independently scheduled Statistics Live demand, fixed Clears shared eligibility ordering, separated selected Live storage freshness from outstanding API coverage, and reconciled obsolete equipment locations against qualified explicit empty/complete ALL evidence. Existing propagation, precedence, batching, manual and reset policy unchanged. Focused exact-header local tests, full offline tests, ASan/UBSan, SQLite benchmark, UCRT build/distribution, lifecycle #371, dependency #2078, ArenaNet #1241 and Wiki #862 passed.

[Artifact 17335043854](https://github.com/abeachco-git/alter_ego/actions/runs/50550637664/artifacts/17335043854) independently verified and privately delivered. DLL 1.1.2.1974, 11,204,608 bytes, SHA-256 `20849f2a5769b31a0466f036004705f65ac44a7bf7967fbf88f56cb51b82ed13`; ZIP SHA-256 `fd4dcad22ffc6303e7c961ea07c288582780cf172410a461551931341c2aa93a`. Embedded identity, x64 UCRT, export, 104 icon hashes, notices and rotations verified. Owner gameplay checks pending; no main merge or public release.

[Windows #1973](https://github.com/abeachco-git/alter_ego/actions/runs/50541011832), attempt 1, runtime `e7995cf34f6a9435a328e98754247c4c85095430`: Inventory batches compatible already-eligible character Bags/Equipment Items demand by account and exact manual selections, through the existing summary owner. No timer, rounding, refresh/precedence change or scope expansion. Existing narrow repair and failure cooldown retained. Focused exact-header local regression, required offline tests, ASan/UBSan, SQLite benchmark, UCRT build/distribution, lifecycle #370, dependency #2076, ArenaNet #1239 and Wiki #860 passed.

[Artifact 17330793530](https://github.com/abeachco-git/alter_ego/actions/runs/50541011832/artifacts/17330793530) independently verified and privately delivered. DLL 1.1.2.1973, 11,195,392 bytes, SHA-256 `5bf6d15d1b8acca1071d67f35cf33406852f1be8d1f47d2997eac2af4802c408`; ZIP SHA-256 `fa559d88f5f4a203bc5a1450fa691aa64a42e96d15b843eb8d919adb9b3f030f`. Embedded identity, x64 UCRT, export, 104 icon resource hashes, notices and rotations verified. Owner API Activity checks pending; no main merge or public release.

[Windows #1971](https://github.com/abeachco-git/alter_ego/actions/runs/50532430298), attempt 1, runtime `6e6c92ee9a698975be3505fd06364a8f79936996`: Inventory separates selected legendary rune/sigil/relic effects and same-ID Armory parent references from physical ownership; single-location groups and location counts corrected. Required offline tests, ASan/UBSan, SQLite benchmark, Windows build/distribution, lifecycle #368, dependency #2073, ArenaNet #1236 and Wiki #857 passed.

[Artifact 17327761733](https://github.com/abeachco-git/alter_ego/actions/runs/50532430298/artifacts/17327761733) independently verified and privately delivered. DLL 1.1.2.1971, 11,185,664 bytes, SHA-256 `29b19d3efcc5c239121a165dc5af4b77beeaf33aec71a8080975ec32374e5d5c`; ZIP SHA-256 `e597130d04c8a068bebbede49838afbb524b1b8ff1a0691eaa87d954da2cf90a`. Embedded identities, x64 UCRT, export, 104 icons, notices and rotations verified. Owner gameplay checks remain; not merged or publicly released.

Previous [#1970](https://github.com/abeachco-git/alter_ego/actions/runs/50505239804) qualified selected legendary rune/sigil effect comparison and stat-selectable weapon resolution, preserving exact identities and ownership. See Git history for its artifact and qualification evidence.


## Latest main integration and GW2 Live release

Main runtime `cf59864a949abf3a57626855b0a8cbab20cb6288`: [Windows #1969](https://github.com/abeachco-git/alter_ego/actions/runs/50498839773), [lifecycle #366](https://github.com/abeachco-git/alter_ego/actions/runs/50498839818), ArenaNet #1231, Wiki #852 and dependency #2068 passed. Both branches use pinned GCC 16.2.1 native win32/UCRT. The production fixture retained 48 handles across 32 complete cooperative unload cycles. [Verified DLL archive](https://github.com/abeachco-git/alter_ego/actions/runs/50498839773/artifacts/17314073924); DLL SHA-256 `13dd90f90fb9147001bf6e20138d50f5acb450ef0af33d83be42960816705aa1`. Delivered privately, not a public Alter Ego release.

[GW2 Live v0.1.0](https://github.com/abeachco-git/live-releases/releases/tag/v0.1.0) is published. All six downloaded assets matched [foundation #178](https://github.com/abeachco-git/live/actions/runs/50443536545), commit `66f471be960cd489d0caa78a033d6e13fc6472cd`, ABI 1.8; provider DLL SHA-256 `f32823876e54ea92713175ae8c3ad92f7d4d037541a8da2771a84b83c9bb1954`. Owner confirmed the companion working in Alter Ego. Exact session runtime and full managed lifecycle/gameplay matrix remain separate from engineering verification.

## Current Live and equipment baselines

- **Clears [#1966](https://github.com/abeachco-git/alter_ego/actions/runs/50446829089):** ABI 1.8 daily/weekly raid and fractal observations; independent membership and progress, shared D16 selection, API remainder and retained reset safeguards. All runtime gates and independent artifact verification passed. Initial gameplay and reset transitions owner-confirmed; broader general Achievements UI deferred.
- **Refresh footer [#1962](https://github.com/abeachco-git/alter_ego/actions/runs/50423700066):** shared two-second display debounce, immediate freshness changes, qualified with independent artifact verification and local ImGui render checks. In-game checks separate.
- **D16 [#1961](https://github.com/abeachco-git/alter_ego/actions/runs/50381425811):** all runtime gates passed and DLL verified. [Freshness](freshness.md) and [acquisition matrix](d16-acquisition.md) own observation eligibility, selection, API demand and manual refresh. D16 supersedes older indefinite precedence and polling interpretations; source cadence is independent of selection. Ten minutes governs suppression of overlapping automatic API demand, not an additional polling clock. For equivalent evidence, an API request must start at least twenty minutes after the original Live observation to take precedence. Manual retrieval bypasses ordinary scheduling but not selection or reset guards. See the owning policy for disablement, historical evidence and reset exceptions.
- **D15.3 [#1959](https://github.com/abeachco-git/alter_ego/actions/runs/50321441919)** and **D15.2 #1958:** retained historical browsing separate from operational eligibility; shared validity, neutral cancellation, full all-account manual API sync and genuine API remainder. Preserve original evidence, including valid empty, zero, false and explicit null. Omitted fields neither erase nor renew neighboring qualified facts. Disable Live removes its API-backed precedence while preserving Ranger pet ownership.
- **D15/D15.1 #1953/#1955:** [installed ownership](package-d15-equipment-ownership.md); shared physical stock and fixed installation deduplication across templates. Template references alone do not increase ownership; distinguish loose stock, installed physical stock and reusable Armory components. #1955 supersedes earlier ordinary-equipment assumptions. Exact builds and DLLs verified.
- **Whole Loadout update #1952:** revision-checked update, private-by-default review, compatible tab selection and stable destination identity. Engineering qualified.
- **D14.4 #1944:** [shared configuration](package-d14-4-configuration.md); independently retained fields across Characters, Compare and Inventory, recognition separate from browsing, revalidated API demand. ABI 1.7 baseline superseded by 1.8.
- **D14.1 #1924:** [Vault](package-d14-1-vault.md); independent period/membership/deadline/chest evidence, zero/false reconciliation, original reset guards and source-neutral reminders. Engineering and artifact verified. The existing 15-second cadence and pre-Live ArenaNet rollover safeguards remain in force.
- **D13:** [integration](live-companion-integration.md), [R4 acquisition](package-d13-r4-acquisition.md) and historical R1/R2 evidence preserve positional completeness, independent fields, shared scheduling and admitted observations. R1A #1914 and R2 #1919 accepted; #1920/#1922 follow-ups qualified.

## Closed programs and current boundaries

- GW2 Live Package D (D1–D15.2, R-series, ArenaNet recovery and historical lead/paired follow-ups) owner-closed 2026-12-17. Do not reopen historical assignments based on pending labels. Closure is not retroactive proof of unperformed qualification; ongoing gameplay can identify separately scoped defects. Unsupported native representations remain limitations.
- [Storage Rev 1](storage.md) eight-owner baseline, [ArenaNet public seed](public-seed.md) and [Wiki source contracts](wiki-reference-source-contracts.md) are production-qualified; both recurring seed cycles are separately authorized on main. Historical Package E integrated publication is distinct from broader Architecture E and Alter Ego DLL release.
- Architecture E [modularization](package-e-modularization.md) #1566, consistency A/C, acquisition/Commerce B, runtime performance D, startup efficiency A–C and Statistics are closed within accepted scope. Broader architecture/reliability investigation remains open.
- P0 shutdown owner-closed; later #1969 passed the actual-unmap handle fixture. The [accepted GCC reload-memory limitation](p0-shutdown-qualification.md) is separate; not a claim of unrestricted Nexus lifecycle or memory qualification.
- Library inline editing #1582 and intermediate polish #1590 delivered. Later UI follow-ups and partially delivered Fashion must be reconciled against exact scope and delivery, not assumed complete because a newer build passed. This also applies to older source-only Vault interaction/footer, Live health, receipt timing, diagnostics and equipment tooltip checkpoints. See roadmap for remaining engineering.
- December 10 owner acceptance covered 64 of 66 presented functional checks, not exhaustive edge cases or exact DLL identity. Live acceptance remains distinct from engineering closure.

Canonical policy resides in [AGENTS](../AGENTS.md) and its owning references. These checkpoints authorize no new acquisition, schema expansion, main merge or publication.

## Historical reference links

<a id="d13-r1b--storage-extent-and-vault-numeric-contract-implementation-candidate"></a>[D13-R1B storage extent and numeric qualification](https://github.com/abeachco-git/alter_ego/blob/cbe3ca28120de299b8cd62c916acc39865fd3ae1/docs/development-status.md#d13-r1b--storage-extent-and-vault-numeric-contract-implementation-candidate)

<a id="package-a--public-database-foundation"></a>[Package A public database foundation](https://github.com/abeachco-git/alter_ego/blob/cbe3ca28120de299b8cd62c916acc39865fd3ae1/docs/development-status.md#package-a--public-database-foundation)
