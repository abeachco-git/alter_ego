# Package C3 — UI engineering consolidation checkpoint

Approved focused scope: C3-01 through C3-05. C1/C2 architecture and concurrent C2.1 changes are retained. Package C remains open for independent acceptance.

- C3-01: navigation uses canonical availability with history, editor/dialog and restoration distinctions. Four seed actions share availability rendering and retain enabled descriptions; startup installation and active operation reasons are distinct. Skins, Wizard's Vault and Clears each use the same nonselecting account-tab presentation and immediate tooltip. ActionFooter delegates both buttons to AvailableActionButton; widths, roles, pending reasons and status remain unchanged.
- C3-02: exact-item Find in Inventory menu entries in Characters, Compare, Skins and acquisition references use a shared helper, preserving existing IDs and caller navigation adapters. Compare's separate compact button remains a distinct presentation. Broader action-family reconciliation remains outstanding.
- C3-03/C3-04: removed duplicate footer button renderer and account-tab presentation blocks; no speculative deletion. Broader equivalent-consumer and legacy-path evidence review remains outstanding.
- C3-05: character and nested bag headings summarize actual per-location RetainedWarning strings and counts, not a new qualification policy. The warning marker is drawn within existing item bounds and falls back to warning-colored quantity when narrow. Per-row warnings, context target, exact quantity and stack counts remain unchanged. No performance caching or retrieval change. Final requirements reconciliation remains outstanding.
- Regression additions: navigation reason precedence, grouped fresh/due/unknown/mixed evidence, and shared availability/pending-footer mouse rejection. Exact-commit CI and host checks remain pending. No seed rebuild or main integration requested.

## Remaining
Complete broader action/helper/obsolete-path review, reconcile C1/C2/C3 ledgers and host acceptance requirements, inspect exact-commit CI and deliver matching DLL. Independent lead closes Package C; do not remove it from the roadmap.
