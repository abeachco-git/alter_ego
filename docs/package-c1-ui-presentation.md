# Consistency Package C1 — UI presentation implementation checkpoint

Owner-approved presentation scope, 2026-12-08. This is a partial source implementation, not a verified delivery or lead acceptance. Initial base: `18cb3d526149b090eb3f974f88ba92f53b8c1e06`.

| Requirement | Source checkpoint / remaining work |
| --- | --- |
| 3.1 Filter funnel | Shared toolbar icon, count and active color implemented; native qualification and complete consumer audit pending. |
| 3.2 Embedded search clear | Shared native text input plus integrated clear target, reserved width, native query handling; native qualification and auxiliary audit pending. |
| 3.3 Tooltips | Outstanding: shared conventions and Clears specifically; no Wizard Vault/Clears layout redesign. |
| 3.4 Content-sized editors | Save Fashion migrated to bounded measured initial size; remaining component types, equipment sets, import/export, pickers and auxiliary editor audit outstanding. |
| 3.5 Transparency | Same slider/reset helper in Settings and main title-bar context menu; native/persistence qualification pending. |
| 3.6 Shared presentation helpers | Extended UIControls for filter, search, transparency, measured initial editor size and footer reserve; extend rather than duplicate for remaining surfaces. |
| 4 Characters | Shared roster appearance settings/flyout, disabled expanded controls in compact mode, responsive Expected Loadout selector implemented; regression and context audit pending. |
| 5 Loadouts | Outstanding: compact Edit/Share header, context actions, gold/label/value summary, exact view/edit geometry and all skill/infusion details. |
| 6 Components | Shared search/filter applies; removed known raw rune/sigil functional totals from ordinary cards, retained unknown qualification warning. Remaining sizing, raw ID and diagnostic-access audit pending. |
| 7 Equipment Sets | Outstanding: shared component/reference presentation, view/edit geometry and editor sizing; preserve existing actions and no conditional text redesign. |
| 8 Fashion | Save Fashion measured initial size and Copy Chat Link wording implemented; native sizing/scroll/duplicate evidence and terminology audit pending. |
| 9 Compare | Outstanding: compact settings, collapsed component sections, right-click expand/collapse, readable differences, qualified grouped equipment availability and verified complete-match state. Preserve engine. |
| 10 Inventory | Outstanding: selected identity, correct TP presentation/refresh, contextual details, adaptive acquisition grouping (1–3 direct; four or more grouped by method where helpful), storage presentation. Preserve semantics. |
| 11 Skins and Shopping | Outstanding: evidence-qualified unlock header, Shopping presentation. |
| 12 Wizard Vault/Clears | Preserve layouts; shared tooltip work only, pending. |
| 13 Achievements | Outstanding: prioritize remaining objectives, AP tiers and detail presentation; search ranking deferred to C2. |
| 14 Statistics | Responsive measured tables, muted labels, chart use of available width implemented; approximately square grid resolution, compatible saved anchors/footprints, migrations and high-resolution performance qualification outstanding. |
| 15 Auxiliary surfaces | Outstanding: exhaustive equivalent search/filter/editor sizing and context audit; no font redesign. |

## Candidate source history
- `ba9d1430fc9d3868b370b75eb8221f872e5b1225`: common search, filter, transparency and Fashion terminology; native selector-context regression additions.
- `cba8bd7a6b34ae1ac89b028843df79172722da24`: roster preferences and selector width.
- `8777c4019e301a90148ca5cf6e74fef9641c062b`: measured Save Fashion, rune/sigil summary and Statistics presentation.

## Qualification and exclusions
Native tests added for populated search clear target, geometry across font scales and widths, filter dimensions and transparency reset. They have not yet passed an observed CI run. Finish narrow/wide and 22 px presentation tests; native input behavior, context actions, tooltip layout, dialog sizing, view/edit geometry, comparison uncertainty, acquisition grouping, and grid cache migration/performance. Perform required exact-commit CI and independent matching DLL/notices verification. In-game acceptance remains owner-owned.

Do not reopen font selection/rasterization or host isolation, data acquisition, storage/refresh architecture or accepted packages. C2 remains deferred: dirty/pending-safe editor switching, naming, Equipment Set used-by links, achievement result ranking before limit and other separately approved workflow improvements. C3 remains deferred. Do not publish seeds, merge main or claim completion.
