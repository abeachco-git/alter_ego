# Development status

Current qualified checkpoints, not a development log. Active development is `experiment/composable-loadouts`; main is the integration and scheduled seed publication branch. A qualified runtime is not qualification of moving HEAD.

- [Roadmap](roadmap.md): outstanding work only.
- [Live acceptance](live-acceptance.md): owner gameplay checks.
- [Release checklist](release-checklist.md): independent publication gates.
- [Archived evidence through 2026-12-19](https://github.com/abeachco-git/alter_ego/blob/cbe3ca28120de299b8cd62c916acc39865fd3ae1/docs/development-status.md): complete previous ledger, exact commits, runs, artifact sizes/hashes, historical anchors and earlier evidence links. Consult only relevant checkpoints. Historical instructions are not current authority.

## Latest qualified experimental build

[Windows #1970](https://github.com/abeachco-git/alter_ego/actions/runs/50505239804), attempt 2, runtime `49908d153138f0f6928702ce34e9ab270e0c60b2`: selected legendary rune/sigil effects compare against ordinary equivalents, and stat-selectable weapon types resolve correctly. Physical identities, exact-item matching and ownership remain independent. The initial classifier timeout did not recur on retry; 52 offline tests, ASan/UBSan, SQLite benchmark, Windows build/distribution, lifecycle #367, dependency #2070, ArenaNet #1233 and Wiki #854 passed.

[Artifact 17317168242](https://github.com/abeachco-git/alter_ego/actions/runs/50505239804/artifacts/17317168242) independently verified and privately delivered. DLL 1.1.2.1970, 11,182,592 bytes, SHA-256 `7d2c82262673e2ba183c40013271c1e07babbff4beee9947109c953ba4ceff4d`; ZIP SHA-256 `aab60b20e2adad3e5ed3b49ff0e74e24edc9067cc5de1e6fb43949cbd871b6d2`. Embedded identities, x64 UCRT, export, 104 icons, notices and rotations verified. Owner gameplay checks remain; not merged or publicly released.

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
