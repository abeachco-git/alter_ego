# Independent ArenaNet contract recovery — open

Owner-directed audit, 2026-12-13. Preserve concurrent D10.5.5/D10.5.6 and application-wide semantic work. No main changes or publication.

| Dataset / path | Previously qualified behavior | Introducing change | Disposition / correction | Qualification |
|---|---|---|---|---|
| Materials parsing, persistence, cache projection, stock | At 8929938334d5be690edde9bd076e4cab3302bc88, parser retains repeated material records by source ordinal, including zero; writer stores separate positions and projection retains positive rows. Owner confirms legitimate repeated IDs. | d271371dbf54db8fcd5660801fdeace9de9dae64 (D10.1 F4) | Remove uniqueness rejection and cache suppression; preserve categories, raw rows, existing stock aggregation, scope security, freshness and numeric checks. Recover prior successful cache readiness only for superseded validation errors, retaining its actual clock. | Source candidate; exact native, Windows, lifecycle, paired and artifact verification pending. |
| Materials null rows | Pre-D10 parser skips null in nonpositional arrays. | 05f72bd14d4e7e7c35bfb64008b36b7ab851afc3 (F12) | Restore skipping; no fabricated material ID or quantity. | Same candidate, parser fixture with retained ordinals and zero. |
| Material Live reconciliation | Pre-D10 Live comparison only compares unique explicit API entries; current overlay can replace rows by item. | Earlier D integration; exact introduction and provider evidence pending. | Do not infer new provider aggregation from repeated API IDs. Audit current replacement, per-item conflict and fallback against qualified category/quantity evidence; no blanket source invalidation. | Open. |
| D10 F1/F2/F3/F5–F11/F13 | Recover independently qualified socket, equipment, permission, wallet, vault, rune, builds and completeness behavior | D10.1 and follow-ups | Reassess actual changes; retain legitimate integrity corrections. | Open, not presumed defective. |
| Public and authenticated datasets, shared validators, seed parity | Recover pre-Live source contract and identify actual affected paths | C through D10.5 | History and production-call-site audit outstanding; do not reopen unchanged dataset qualification. | Open. |

Regression candidate exercises production parser, durable SQLite save/reopen, category, zero, repeated IDs, canonical stock and prior failed validation recovery. Exact CI and separate independent acceptance not yet established. No destructive reset, migration, provider or public seed changes.
