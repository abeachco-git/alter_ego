# Consistency Package C1 — UI presentation implementation checkpoint

Owner-approved presentation scope, 2026-12-08. This is a partial source implementation, not a verified delivery or lead acceptance. Initial base: `18cb3d526149b090eb3f974f88ba92f53b8c1e06`.

| Requirement | Source checkpoint / remaining work |
| --- | --- |
| 3.1 Filter funnel | Shared toolbar icon, count and active color implemented; native qualification and complete consumer audit pending. |
| 3.2 Embedded search clear | Shared native text input plus integrated clear target, reserved width, native query handling; native qualification and auxiliary audit pending. |
| 3.3 Tooltips | Shared semantic completion evidence and titled tooltips introduced; Clears wing, encounter, fractal and forecast surfaces migrated. Complete remaining tooltip consumer audit and visual/native checks. No Vault/Clears layout redesign. |
| 3.4 Content-sized editors | Save Fashion migrated to bounded measured initial size; remaining component types, equipment sets, import/export, pickers and auxiliary editor audit outstanding. |
| 3.5 Transparency | Same slider/reset helper in Settings and main title-bar context menu; native/persistence qualification pending. |
| 3.6 Shared presentation helpers | Extended UIControls for filter, search, transparency, measured initial editor size and footer reserve; extend rather than duplicate for remaining surfaces. |
| 4 Characters | Shared roster appearance settings/flyout, disabled expanded controls in compact mode, responsive Expected Loadout selector implemented; regression and context audit pending. |
| 5 Loadouts | Compact Edit/Share header with narrow fallback, green underline and preserved contextual actions implemented. Outstanding: shared gold/label/value summary, exact view/edit geometry and skill/infusion detail audit. |
| 6 Components | Shared search/filter applies; removed known raw rune/sigil functional totals from ordinary cards, retained unknown qualification warning. Remaining sizing, raw ID and diagnostic-access audit pending. |
| 7 Equipment Sets | Outstanding: shared component/reference presentation, view/edit geometry and editor sizing; preserve existing actions and no conditional text redesign. |
| 8 Fashion | Save Fashion measured initial size and Copy Chat Link wording implemented; native sizing/scroll/duplicate evidence and terminology audit pending. |
| 9 Compare | Compact settings, collapsed report sections, semantic counts, Required/Current columns, exact grouped stock assistance and verified complete-match guard implemented. Native and in-game context, geometry and uncertainty qualification outstanding. Comparison engine unchanged. |
| 10 Inventory | Shared selected identity/artwork/quantity, Instant Buy/Sell quote layout and icon refresh, contextual definition detail cleanup, right-aligned location quantity and shared adaptive acquisition groups implemented. Remaining: storage profession artwork/colors and adaptive storage groups; full semantic and presentation audit. |
| 11 Skins and Shopping | Qualified unlock header, removed duplicate status and ordinary ID, compact refresh icon, cached measured Shopping columns and right-aligned grouped coin quantities implemented. Remaining: hover grouping and narrow mixed-cost/summary verification, ownership evidence and context audit. |
| 12 Wizard Vault/Clears | Clears tooltip presentation migrated; layout and reset mechanics unchanged. Remaining: equivalent tooltip consumer and visual audit. |
| 13 Achievements | Reordered remaining objectives above tier and reward details, AP earned/remaining and next qualified tier presentation. Remaining: objective separator/markup audit and native/live qualification. Search ranking deferred to C2. |
| 14 Statistics | Responsive measured tables, muted labels, chart use of available width implemented; square-pitch native adapter enabled, version-1 nominal horizontal anchors and footprints expanded by three before canonical responsive reflow; vertical spans unchanged. Migration and higher-resolution regression cases added. Exact CI, actual performance and live qualification outstanding. Old viewport pixels were never saved, so migration preserves relative geometry rather than reconstructing historical pixels. |
| 15 Auxiliary surfaces | Outstanding: exhaustive equivalent search/filter/editor sizing and context audit; no font redesign. |

## Candidate source history
- `ba9d1430fc9d3868b370b75eb8221f872e5b1225`: common search, filter, transparency and Fashion terminology; native selector-context regression additions.
- `cba8bd7a6b34ae1ac89b028843df79172722da24`: roster preferences and selector width.
- `8777c4019e301a90148ca5cf6e74fef9641c062b`: measured Save Fashion, rune/sigil summary and Statistics presentation.

- `bd4fa2133966b32a25d072464459cd9d7c9f88ec`: semantic Clears tooltips and Compare report.
- `36b32d9ad6b2ebeb656f719ebd42d3130a7f2d2e`: achievement objective/AP hierarchy.
- `96ffcdea06fa96dbae305a5ff1dfe8a831b949d5`: adaptive acquisition group and required-stock evidence tests.
- `93b147d9f83a2132d8ef09de21f263c6b4256559`: Inventory identity, price, contextual details and location presentation.
- `78ef101f30127b6f8d4474e8fd1a04f2c8e33025`: Skins and Shopping presentation.
- `88993816d5782281bdc35b54619851245a33bf92`: compact Loadout header.

- `401d70e24fce4412d25f1712c15f9f8fee02597b`: Statistics square-pitch grid and compatible layout migration.

## Qualification and exclusions
Native tests added for populated search clear target, geometry across font scales and widths, filter dimensions and transparency reset. The first source checkpoint `dc25b7f14d2a936ca712fcca5972ac3fbb13af87` passed Windows DLL #1481, vendored dependency, ArenaNet and Wiki verification; the subsequent candidate changes require their own exact-commit gates. Finish narrow/wide and 22 px presentation tests; native input behavior, context actions, tooltip layout, dialog sizing, view/edit geometry, comparison uncertainty, acquisition grouping, and grid cache migration/performance. Perform required exact-commit CI and independent matching DLL/notices verification. In-game acceptance remains owner-owned.

Do not reopen font selection/rasterization or host isolation, data acquisition, storage/refresh architecture or accepted packages. C2 remains deferred: dirty/pending-safe editor switching, naming, Equipment Set used-by links, achievement result ranking before limit and other separately approved workflow improvements. C3 remains deferred. Do not publish seeds, merge main or claim completion.
