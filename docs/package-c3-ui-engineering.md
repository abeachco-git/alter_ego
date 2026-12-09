# Package C3 — UI engineering consolidation

Approved focused scope: C3-01 through C3-05. C1/C2 architecture and concurrent C2.1 changes are retained. Package C remains open for independent acceptance.

| Requirement | Source disposition |
| --- | --- |
| C3-01 | Navigation uses canonical availability with distinct history, editor/dialog and restoration reasons. Four seed actions share availability rendering while preserving enabled descriptions. Skins, Wizard's Vault and Clears have individual nonselecting account-tab tooltips. ActionFooter delegates both buttons to AvailableActionButton; pending state, widths and roles remain unchanged. Filter reset uses the same helper. |
| C3-02 | Exact-item Find in Inventory actions use one menu helper in Characters, Compare, Skins, Achievements and acquisition references. Saved Loadout list and header use one record-action menu; creation and selector-specific navigation remain separate. |
| C3-03 | Fast Load confirmation uses the common confirmation sizing helper. Preserve specialized content-sized editors, progress/results dialogs, icon-only drawing and whole-editor input locks. |
| C3-04 | Removed duplicated availability and equivalent record-menu bodies. Existing Copy Name, Copy Chat Link, Wiki search, character loading and Library record navigation already have shared domain paths; preserve context-specific share payloads, wardrobe copy feedback, equipment set/component/Fashion ownership and editor lifecycle. Initial scoped disposition superseded by owner-approved application-wide [C3.1 audit](package-c3-1-dead-code-audit.md); confirmed obsolete interfaces and state removed, ambiguous compatibility preserved. |
| C3-05 | Character and nested bag headings aggregate actual per-location RetainedWarning strings and counts, not a new freshness policy. Draw a bounded warning marker or warning-colored quantity on narrow rows. Preserve exact amounts, stack counts, context and individual warnings. |

Native regressions exercise navigation reason precedence, grouped fresh/due/unknown/mixed evidence, and disabled action/pending-footer mouse rejection. Existing selector-context coverage exercises filter footer and menu identity. Host checks remain separate; see [live acceptance](live-acceptance.md).

Initial checkpoint `7822342c0138d258767b978739554d79ac24d7e3`: all four exact-commit workflows passed, including Windows [#1491](https://github.com/abeachco-git/alter_ego/actions/runs/48298761466), native regressions, sanitizer, SQLite, embedded identity and distribution. [Archive](https://github.com/abeachco-git/alter_ego/actions/runs/48298761466/artifacts/16283065026). Subsequent source corrections require their own exact-commit qualification; do not confuse the earlier archive with the final candidate. Independent archive inspection remains owner-waived. No new seed acquisition, main integration or publication requested.

Prior ledgers: [C1](package-c1-ui-presentation.md), [C2](package-c2-ui-workflow.md). C1.2 #1487 and C2.1 #1490 passed all four workflows; C1.2 accepted, C2 general architecture accepted with focused corrections. Independent C2.1/C3 acceptance and owner host checks are not asserted here. Independent lead closes Package C; retain roadmap entry.

## C3.1 — independent lead corrections

C3 final checkpoint `609c199fd12e71278da74e290c132431877d324d`, [Windows #1492](https://github.com/abeachco-git/alter_ego/actions/runs/48299927315), all four exact-commit workflows passed. Lead substantially accepts C3 functional implementation. C3.1 migrates Achievements to the existing unavailable-tab helper and extends C3-04 to the application-wide [dead-code audit](package-c3-1-dead-code-audit.md). C3.1 exact-commit qualification and independent acceptance remain outstanding. Package C stays open.
