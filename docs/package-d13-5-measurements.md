# D13.5 — numeric measurement and progress consistency

## Source checkpoint 1: achievement repeat cycles

- Correct the presentation merge to select repeat count, current progress and completion from the applicable cycle, including rollover zero. Older-cycle bits are not merged into newer local cycles.
- Use the existing request-start observation clock to fence local optimistic progress against later full authoritative observations. Preserve bounded retention for earlier responses; restore a strictly newer verified snapshot instead of an older projection.
- Native achievement presentation regression includes rollover in both directions, same-cycle advance and request/event precedence. No schema revision, Live acquisition or inventory changes in this checkpoint.
- Outstanding: complete reset-period and equal-timestamp restart reconciliation, persistence/requirement consumer regressions, Vault and account progression, exact-commit CI and independently verified DLL. Source checkpoint only; not lead acceptance or delivery.

## Source checkpoint 2: character measurements
- Character age/deaths use the existing nonnegative domain and absent sentinel, with checked integer decoding for live API and cache restoration. Level remains 1–80. Unobserved values are omitted on cache serialization. Explicit zero playtime is rendered.
- Shared crafting decoder preserves zero ratings and false active flags, handles complete empty lists, rejects incomplete fresh observations, and retains missing legacy ratings as unknown without manufacturing zero. Cache restoration uses the same decoder; incomplete legacy coverage is not promoted. Malformed rows lacking identity/active evidence cannot become known rows. Private observations share checked measurement bounds. Previously persisted fabricated zero values cannot be distinguished retrospectively without independent evidence.
- Portable character request and actual private database round-trip regressions added. No schema or Live provider change. Qualification pending.

## Source checkpoint 3: Vault and statistics
- Shared Vault summary uses 64-bit reward arithmetic and retains known zero and unknown rewards separately. Qualified empty special responses remain distinguishable from missing data; daily/weekly nonempty qualification is unchanged.
- Statistics retains measured zero distributions; zero-denominator shares are undefined (N/A), not zero percent. Exact integer capacity display and checked capacity aggregation avoid floating-point narrowing. Character level remains positive-only.
- Production-helper regressions added; CI and DLL qualification pending. Remaining F1 reset/restart and requirement-consumer audit is not closed.

## Source checkpoint 4: reset-boundary and restart evidence
- Private cache revision 18 adds the verified request-start baseline and explicit field-presence mask to achievement projections, retaining existing records without manufacturing evidence. Same-second newer verified data supersedes earlier projections; matching baselines preserve saved local rollover zero. Legacy equal-second projections without proof defer to verified data.
- Daily/weekly local notifications cannot increment a previous-period baseline; weekly boundary reuses the existing Clears reset calculation. Monthly optimistic notifications are withheld rather than assuming a period. Local increments require known counts, and repeat rollover requires a known cycle. Sparse absence in a verified full snapshot supplies explicit zero evidence.
- Database and production-helper regression coverage added; CI pending. Existing verified source, acquisition and account progression consumers still require final review.

## Source checkpoint 5: shared requirement evidence and account projection audit
- Browser and selected acquisition now consume the same verified achievement facts, including complete sparse zero, explicit false, missing row fields and no observation. Direct achievement targets are included. Acquisition does not infer repeat eligibility or reward claim from historical completion. Shopping's existing requirement-unknown policy remains: vendor availability is not individual eligibility.
- Reviewed account progression projection: mastery zero-based level 0 is one completed tier; a missing level leaves the total unknown; checked sums already reject overflow. Qualified empty progression collections produce zero aggregate counts; absent individual progression IDs do not. Added regression assertions at the real private read-model projection, including false finishers, zero decoration counts, empty totals, unknown levels, account separation and exact INT64_MAX luck. No changes to qualified API endpoint codecs.
- Corrected the account owner test's positional SQL insert for revision 18. Current source qualification remains pending; no owner acceptance claimed.
