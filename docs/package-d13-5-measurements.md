# D13.5 — numeric measurement and progress consistency

**Historical engineering checkpoint — Package D owner-closed 2026-12-17.** Original qualification and pending-status statements record the checkpoint only; they do not reopen assignments or override current contracts. See [development status](development-status.md), [AGENTS](../AGENTS.md), [freshness](freshness.md) and [storage](storage.md). Preserve subsequent corrections, independent Live authority and valid empty/zero/false/null observations. Use current regression requirements for new defects.

**Closed — independent lead accepted, 2026-12-14.** Engineering qualification and delivery are complete. Owner in-game verification remains separate; see [live acceptance](live-acceptance.md#package-d--owner-closed-regression-scenarios).

## Accepted runtime baseline

- Exact runtime [`25b5d831e3b2e85fc93c3d2fc59d262f3ceddf31`](https://github.com/abeachco-git/alter_ego/commit/25b5d831e3b2e85fc93c3d2fc59d262f3ceddf31), [Linux GCC/UCRT DLL #1856, attempt 1](https://github.com/abeachco-git/alter_ego/actions/runs/49326498561), file version `1.1.2.1856`. All 52 native regression cases, ASan/UBSan, reproducible SQLite benchmark, UCRT cross-build, embedded assets/version, x64 binary and distribution notice checks passed. Dependency #1887, public seed verification #1051 and Wiki verification #667 also succeeded.
- Delivered [artifact 16775587251](https://github.com/abeachco-git/alter_ego/actions/runs/49326498561/artifacts/16775587251), ZIP 6,987,351 bytes, GitHub SHA-256 `853bf3ad0a78056ee04881a11063f751e899c8534f2671ca3cd40a11d641b47b`. The independent lead verified the delivered artifact's integrity and embedded commit identity and accepted D13.5. These are lead-verified delivery results, not a second artifact inspection during documentation closure.
- [Lifecycle #262](https://github.com/abeachco-git/alter_ego/actions/runs/49325135153) passed on predecessor `39727c2017aa353a3d2da6368859ca18ef29ca4f`; #1856 differs from that predecessor only in the SQLite benchmark. No new native Windows, MSVC or VM qualification is required or performed for closure. No publication, main merge or seed acquisition is authorized by acceptance.

## Source checkpoint 1: achievement repeat cycles

- Correct the presentation merge to select repeat count, current progress and completion from the applicable cycle, including rollover zero. Older-cycle bits are not merged into newer local cycles.
- Use the existing request-start observation clock to fence local optimistic progress against later full authoritative observations. Preserve bounded retention for earlier responses; restore a strictly newer verified snapshot instead of an older projection.
- Native achievement presentation regression includes rollover in both directions, same-cycle advance and request/event precedence. No schema revision, Live acquisition or inventory changes in this checkpoint.
- Reset-period and restart reconciliation, persistence and requirement consumers, Vault and account progression were completed in the subsequent checkpoints below.

## Source checkpoint 2: character measurements
- Character age/deaths use the existing nonnegative domain and absent sentinel, with checked integer decoding for live API and cache restoration. Level remains 1–80. Unobserved values are omitted on cache serialization. Explicit zero playtime is rendered.
- Shared crafting decoder preserves zero ratings and false active flags, handles complete empty lists, rejects incomplete fresh observations, and retains missing legacy ratings as unknown without manufacturing zero. Cache restoration uses the same decoder; incomplete legacy coverage is not promoted. Malformed rows lacking identity/active evidence cannot become known rows. Private observations share checked measurement bounds. Previously persisted fabricated zero values cannot be distinguished retrospectively without independent evidence.
- Portable character request and actual private database round-trip regressions added. No schema or Live provider change in this checkpoint.

## Source checkpoint 3: Vault and statistics
- Shared Vault summary uses 64-bit reward arithmetic and retains known zero and unknown rewards separately. Qualified empty special responses remain distinguishable from missing data; daily/weekly nonempty qualification is unchanged.
- Statistics retains measured zero distributions; zero-denominator shares are undefined (N/A), not zero percent. Exact integer capacity display and checked capacity aggregation avoid floating-point narrowing. Character level remains positive-only.
- Production-helper regressions added; the reset/restart and requirement-consumer work was completed in checkpoints 4–5.

## Source checkpoint 4: reset-boundary and restart evidence
- Private cache revision 18 adds the verified request-start baseline and explicit field-presence mask to achievement projections, retaining existing records without manufacturing evidence. Same-second newer verified data supersedes earlier projections; matching baselines preserve saved local rollover zero. Legacy equal-second projections without proof defer to verified data.
- Daily/weekly local notifications cannot increment a previous-period baseline; weekly boundary reuses the existing Clears reset calculation. Monthly optimistic notifications are withheld rather than assuming a period. Local increments require known counts, and repeat rollover requires a known cycle. Sparse absence in a verified full snapshot supplies explicit zero evidence.
- Database and production-helper regression coverage added; verified source, acquisition and account progression consumers reconciled in checkpoint 5.

## Source checkpoint 5: shared requirement evidence and account projection audit
- Browser and selected acquisition now consume the same verified achievement facts, including complete sparse zero, explicit false, missing row fields and no observation. Direct achievement targets are included. Acquisition does not infer repeat eligibility or reward claim from historical completion. Shopping's existing requirement-unknown policy remains: vendor availability is not individual eligibility.
- Reviewed account progression projection: mastery zero-based level 0 is one completed tier; a missing level leaves the total unknown; checked sums already reject overflow. Qualified empty progression collections produce zero aggregate counts; absent individual progression IDs do not. Added regression assertions at the real private read-model projection, including false finishers, zero decoration counts, empty totals, unknown levels, account separation and exact INT64_MAX luck. No changes to qualified API endpoint codecs.
- Corrected the account owner test's positional SQL insert for revision 18, then strengthened the native inventory fixture to verify projection evidence round-trip and authenticated-source separation. Updated the SQLite benchmark to apply revisions in migration order, retaining legacy achievement values and bits and verifying new metadata remains null until observed. All final qualification gates passed at #1856.

## Owner live acceptance

The accepted engineering baseline establishes portable source, persistence and presentation behavior, not an observed game/Nexus session. Outstanding owner checks are targeted confirmation of repeatable achievement rollover, daily/weekly reset and restart reconciliation, known zero versus unavailable crafting/playtime/count presentation and Vault/statistics behavior under actual account observations. These are recorded in [live acceptance](live-acceptance.md#outstanding-owner-checks); no additional implementation work is outstanding in D13.5. Existing source contracts remain intact, including daily/weekly Vault nonempty qualification, conservative monthly optimistic notification handling and the inability to reconstruct previously fabricated legacy zeros without independent evidence.
