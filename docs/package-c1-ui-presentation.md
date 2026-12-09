# Consistency Package C1 — UI presentation implementation checkpoint

Owner-approved presentation scope, 2026-12-08. This is a partial source implementation, not a verified delivery or lead acceptance. Initial base: `18cb3d526149b090eb3f974f88ba92f53b8c1e06`.

| Requirement | Source checkpoint / remaining work |
| --- | --- |
| 3.1 Filter funnel | Shared toolbar icon, count and active color implemented; #1481–1483 CI passed. Remaining equivalent-consumer audit. |
| 3.2 Embedded search clear | Shared native text input plus integrated clear target, reserved width, native query handling; #1481–1483 CI passed. Remaining equivalent auxiliary consumer audit. |
| 3.3 Tooltips | Shared semantic completion evidence and titled tooltips introduced; Clears wing, encounter, fractal and forecast surfaces migrated. Complete remaining tooltip consumer audit and visual/native checks. No Vault/Clears layout redesign. |
| 3.4 Content-sized editors | Measured Save Fashion, all Component kinds, standalone and Loadout gear editors, equipment-set/reference editor, import/export and component field pickers. Whole-component content scrolls above anchored footer. New native measurement tests; final qualification and remaining auxiliary-picker audit pending. |
| 3.5 Transparency | Same slider/reset helper in Settings and main title-bar context menu; native/persistence qualification pending. |
| 3.6 Shared presentation helpers | Extended UIControls for filter, search, transparency, measured initial editor size and footer reserve; extend rather than duplicate for remaining surfaces. |
| 4 Characters | Shared roster appearance settings/flyout, disabled expanded controls in compact mode, responsive Expected Loadout selector implemented; regression and context audit pending. |
| 5 Loadouts | Compact Edit/Share and Save/Cancel common header allocation, gold/muted compact reference tables, shared row geometry and source/mode allocation, same visible terrestrial/aquatic skill and equipment regions, saved infusion disclosure. Native reference geometry tests cover 13/22/32 px and narrow/wide. Whole-page geometry (especially expanded infusion/stance and unusual imported content) still needs targeted qualification; live acceptance deferred. |
| 6 Components | Shared search/filter, measured category-dependent sizing, anchored footer, removed known raw rune/sigil functional totals and redundant named infusion IDs. Exact-ID recovery/context evidence retained. Remaining diagnostic-access and equivalent consumer audit. |
| 7 Equipment Sets | Shared gold/compact reference presentation, measured columns, equivalent view/edit row height and font-relative reference editor width. Native qualification and owner review outstanding. Existing actions and explanatory text retained. |
| 8 Fashion | Save Fashion measured initial size and Copy Chat Link wording implemented; native sizing/scroll/duplicate evidence and terminology audit pending. |
| 9 Compare | Compact settings, collapsed report sections, semantic counts, Required/Current columns, exact grouped stock assistance and verified complete-match guard implemented. Native and in-game context, geometry and uncertainty qualification outstanding. Comparison engine unchanged. |
| 10 Inventory | Shared selected identity/artwork/quantity, Instant Buy/Sell quote layout and icon refresh, contextual definition detail cleanup, right-aligned location quantity and shared adaptive acquisition groups implemented. Storage uses shared profession identity artwork, canonical storage glyphs, aligned quantities, qualified character groups for repeated locations, and exact row context actions. Empty item information headings suppressed via shared definition projection. Remaining semantic/presentation audit. |
| 11 Skins and Shopping | Qualified unlock header, removed duplicate status and ordinary ID, compact refresh icon, cached measured Shopping columns and right-aligned grouped coin quantities implemented. Shopping hover groups reuse the adaptive source projection, totals wrap; remaining narrow mixed-cost/summary verification, ownership evidence and context audit. |
| 12 Wizard Vault/Clears | Clears tooltip presentation migrated; layout and reset mechanics unchanged. Remaining: equivalent tooltip consumer and visual audit. |
| 13 Achievements | Reordered remaining objectives above tier and reward details, AP earned/remaining and next qualified tier presentation. Remaining: objective separator/markup audit and native/live qualification. Search ranking deferred to C2. |
| 14 Statistics | Responsive measured tables, muted labels, chart use of available width implemented; square-pitch native adapter enabled, version-1 nominal horizontal anchors and footprints expanded by three before canonical responsive reflow; vertical spans unchanged. Migration and higher-resolution regression cases added. #1483 exact CI passed; final performance evidence review and live qualification outstanding. Old viewport pixels were never saved, so migration preserves relative geometry rather than reconstructing historical pixels. |
| 15 Auxiliary surfaces | Import/export and component popup sizing improved. Remaining equivalent selector/tooltip audit and native qualification; no font redesign. |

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

- `27f9a1cfcb9605f78ff124684bebd32dda3b5706`: shared compact Library reference rows.
- `97db769dcfbdb40e3d71fb16b4acb6d624e7eb0e`: stable Loadout header and source-row allocation.
- `2195ad01a53da8ff32363f7a9297023b795f2641`: header status and wrapping correction.
- `7c4fbbfa790b4d9eb48b62f53d79f0a5c2be1bce`: content-measured component, equipment and import editors.
- `dc3997fe5de6dadab12d9c5629517c83e535b834`: storage locations, contextual information and backup sizing.
- `d70ed5055415cbb71603a5f7a0d6de77329a0b7b`: storage identity, saved specialization/skill geometry and native measurement tests.

## Qualification and exclusions
Native tests added for populated search clear target, geometry across font scales and widths, filter dimensions and transparency reset. The first source checkpoint `dc25b7f14d2a936ca712fcca5972ac3fbb13af87` passed Windows DLL #1481, vendored dependency, ArenaNet and Wiki verification; `ab14b0bc8885b716d0b5e35dff182554a0a82873` #1482 and `46582ea85e66232a2b10af1a9e54bdd3afb8c4e1` #1483 passed all four exact-commit workflows. The subsequent candidate changes require their own exact-commit gates. Finish narrow/wide and 22 px presentation tests; native input behavior, context actions, tooltip layout, dialog sizing, view/edit geometry, comparison uncertainty, acquisition grouping, and grid cache migration/performance. Perform required exact-commit CI and independent matching DLL/notices verification. In-game acceptance remains owner-owned.

Do not reopen font selection/rasterization or host isolation, data acquisition, storage/refresh architecture or accepted packages. C2 remains deferred: dirty/pending-safe editor switching, naming, Equipment Set used-by links, achievement result ranking before limit and other separately approved workflow improvements. C3 remains deferred. Do not publish seeds, merge main or claim completion.
