# D13.5 — numeric measurement and progress consistency

## Source checkpoint 1: achievement repeat cycles

- Correct the presentation merge to select repeat count, current progress and completion from the applicable cycle, including rollover zero. Older-cycle bits are not merged into newer local cycles.
- Use the existing request-start observation clock to fence local optimistic progress against later full authoritative observations. Preserve bounded retention for earlier responses; restore a strictly newer verified snapshot instead of an older projection.
- Native achievement presentation regression includes rollover in both directions, same-cycle advance and request/event precedence. No schema revision, Live acquisition or inventory changes in this checkpoint.
- Outstanding: complete reset-period and equal-timestamp restart reconciliation, persistence/requirement consumer regressions, crafting and character measurements, Vault and account progression, exact-commit CI and independently verified DLL. Source checkpoint only; not lead acceptance or delivery.
