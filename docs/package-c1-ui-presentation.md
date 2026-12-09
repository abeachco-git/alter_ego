# Consistency Package C1 — UI presentation (lead accepted)

**Final disposition:** C1/C1.1/C1.2 accepted in the integrated Package C delivery, [Windows #1493](https://github.com/abeachco-git/alter_ego/actions/runs/48309284068) at `d0eea382ab43976a70fe6c3d64f4ae37bc7f3549`. Historical implementation notes below describe earlier checkpoints and are superseded where they describe pending engineering or deferred C2/C3. Owner host verification remains separate; see [live acceptance](live-acceptance.md#ui-consistency-package-c--outstanding-host-qualification).

Owner-approved presentation scope, 2026-12-08. This ledger records the implementation candidate and its actual qualification; lead and host acceptance are distinct. Initial base: `18cb3d526149b090eb3f974f88ba92f53b8c1e06`.

| Requirement | Source checkpoint / remaining work |
| --- | --- |
| 3.1 Filter funnel | Shared toolbar icon, count and active color implemented; #1481–1483 CI passed. Equivalent search/filter consumers inspected (main collection and startup browsers, Character and achievement searches, Library and native picker routes). Final exact-commit qualification pending. |
| 3.2 Embedded search clear | Shared native text input plus integrated clear target, reserved width, native query handling; #1481–1483 CI passed. Same consumer audit as 3.1; gear and companion selectors share SearchField. Final exact-commit qualification pending. |
| 3.3 Tooltips | Shared semantic completion evidence and titled tooltips introduced; Clears wing, encounter, fractal and forecast surfaces migrated. Migrated the common GW2 UTC-day explanation and equivalent auxiliary action hints; retain specialized skill/item/trait and refresh-evidence tooltips. Visual host checks pending. No Vault/Clears layout redesign. |
| 3.4 Content-sized editors | Measured Save Fashion, all Component kinds, standalone and Loadout gear editors, equipment-set/reference editor, import/export and component field pickers. Whole-component content scrolls above anchored footer. Skill and companion popup widths and result heights now bounded by available display and effective font/artwork geometry. Native measurement tests passed #1484; final candidate qualification pending. |
| 3.5 Transparency | Same slider/reset helper in Settings and main title-bar context menu; native/persistence qualification pending. |
| 3.6 Shared presentation helpers | Extended UIControls for filter, search, transparency, measured initial editor size and footer reserve; extend rather than duplicate for remaining surfaces. |
| 4 Characters | Shared roster appearance settings/flyout, disabled expanded controls in compact mode, responsive Expected Loadout selector implemented; regression and context audit pending. |
| 5 Loadouts | Compact Edit/Share and Save/Cancel common header allocation, gold/muted compact reference tables, shared row geometry and source/mode allocation, same visible terrestrial/aquatic skill and equipment regions, saved infusion disclosure. Native reference geometry tests cover 13/22/32 px and narrow/wide. Expanded stance actions share availability/layout in View and Edit, complete aggregate infusion targets share row geometry, and notes use the same native region. Native reference geometry passed #1484; whole-page host visual acceptance remains outstanding, particularly long/unusual imported content. |
| 6 Components | Shared search/filter, measured category-dependent sizing, anchored footer, removed known raw rune/sigil functional totals and redundant named infusion IDs. Exact-ID recovery/context evidence retained. Named infusion details retain exact identity in the underlying record; advanced/context actions remain. Shared selector and editor consumers inspected; host confirmation pending. |
| 7 Equipment Sets | Shared gold/compact reference presentation, measured columns, equivalent view/edit row height and font-relative reference editor width. Native qualification and owner review outstanding. Existing actions and explanatory text retained. |
| 8 Fashion | Save Fashion measured initial size and Copy Chat Link wording implemented; native sizing/scroll/duplicate evidence and terminology audit pending. |
| 9 Compare | Compact settings, collapsed report sections, semantic counts, Required/Current columns, exact grouped stock assistance and verified complete-match guard implemented. Native and in-game context, geometry and uncertainty qualification outstanding. Comparison engine unchanged. |
| 10 Inventory | Shared selected identity/artwork/quantity, Instant Buy/Sell quote layout and icon refresh, contextual definition detail cleanup, right-aligned location quantity and shared adaptive acquisition groups implemented. Storage uses shared profession identity artwork, canonical storage glyphs, aligned quantities, qualified character groups for repeated locations, and exact row context actions. Empty item information headings suppressed via shared definition projection. Remaining semantic/presentation audit. |
| 11 Skins and Shopping | Qualified unlock header, removed duplicate status and ordinary ID, compact refresh icon, cached measured Shopping columns and right-aligned grouped coin quantities implemented. Shopping hover groups reuse the adaptive source projection, totals wrap; remaining narrow mixed-cost/summary verification, ownership evidence and context audit. |
| 12 Wizard Vault/Clears | Clears tooltip presentation migrated; layout and reset mechanics unchanged. Common UTC-day explanatory tooltip migrated; specialized completion and event details retained. Host visual audit pending. |
| 13 Achievements | Reordered remaining objectives above tier and reward details, AP earned/remaining and next qualified tier presentation. Objective labels already strip GW2 markup through the canonical helper; navigation/copy/search use original entity evidence. No specific malformed separator sample was established in this source review, so do not speculate or rewrite names. Host review pending. Search ranking deferred to C2. |
| 14 Statistics | Responsive measured tables, muted labels, chart use of available width implemented; square-pitch native adapter enabled, version-1 nominal horizontal anchors and footprints expanded by three before canonical responsive reflow; vertical spans unchanged. Migration and higher-resolution regression cases added. #1483 exact CI passed, including production native performance and geometry tests (see below); host visual acceptance pending. Old viewport pixels were never saved, so migration preserves relative geometry rather than reconstructing historical pixels. |
| 15 Auxiliary surfaces | Import/export and component popup sizing improved. Reviewed Character, Library, component, Fashion, Compare, Inventory, Skins, Shopping, achievement, completion, settings and auxiliary selector routes. Responsive skill/companion pickers and equivalent explanatory tooltips migrated; host visual review pending. No font redesign or reminder/notification workflow changes. |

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

- `5402811ca96e51a3465983144e9c4222a4197b82`: compact saved infusion disclosure; build #1484 passed native regression, sanitizer, SQLite and seed/dependency gates but Windows compilation failed on the missing TooltipCore include in InventoryView.cpp.
- `a80546a6f5111af353ffb01f9b169978f4ec7422`: expanded stance and complete saved infusion geometry.
- `1c0cc0e9359e7f2e66b1e801f505ce19d7134084`: Inventory compile correction, picker sizing, shared Notes geometry and auxiliary tooltip migration.

## C1.1 — focused independent lead corrections
Audited base `969501b78074e7a21ebe9181487490c29211660f`: [Windows #1485](https://github.com/abeachco-git/alter_ego/actions/runs/48232475106) and the three independent seed/dependency workflows all completed successfully. The Windows workflow's native, sanitizer, SQLite, compilation, embedded asset/version, UCRT binary and distribution checks passed. Independent archive verification remains expressly waived. The lead accepts the general C1 presentation architecture, shared helpers, transparency, adaptive grouping and square-grid migration; no reopening.

| Lead finding | Correction and focused regression |
| --- | --- |
| 1. Loadout header | Upper-right vertical Edit/Share stack; same measured width, height and positioning for Save/Cancel, with the same narrow-pane fallback. Existing draft validation and context actions retained. Native selector fixture compares actual stack rectangles at three widths/font scales. |
| 2. Compare fields | Canonical slot naming and shared armor/trinket display order extracted to EquipmentChoice; only local presentation pointers sorted; recognized slot suffixes and aquatic aliases formatted without changing field keys or verdicts. build_compare_core tests natural armor order and label/alias identity. |
| 3. Compare headings | Same native disclosure ID and last-item context target; separate bounded, right-aligned difference and uncertainty labels with independent semantic colors; narrow pane can reserve second line. Native selector fixture checks header ID/expansion. |
| 4. Inventory classification | CatalogEquipment display labels for known raw type enums, reused for Inventory identity, category filter options and active chips, and Skins identity subtype. Raw keys remain unchanged; skin_search tests aliases, unknowns and exact filter keys. |
| 5. Shopping prices | Reserve full ordinary coin width; bounded single-line preview for oversize mixed costs; full visible price-cell hover target, exact representative full cost first and capped alternative details after it. Preserve all existing ranking and totals. Native selector fixture checks row geometry, clipping branch and hover with a spanning selectable. |

Additional owner-approved C1-F6: extend selected-item character location disclosures with actual physical bag-stack counts and reported quantity, adaptive nested bag groups, exact slot labels/context actions, and uniform binding evidence at the highest qualified expanded group. Keep per-row warnings and binding exceptions/unknowns. Small groups default open (up to three rows); larger character and bag groups default collapsed, per selected item. Nonphysical observations remain separate and do not count as stacks. Native Inventory regression covers 13 physical stacks (3,250), partial stacks, binding differences, and nonphysical observations. Exact-commit CI pending.

The combined C1.1/C1.2 candidate #1487 and final integrated #1493 passed their exact-commit gates. No in-game acceptance asserted.

## Statistics performance evidence
Build [#1483](https://github.com/abeachco-git/alter_ego/actions/runs/48228903160) passed 49/49 native suites, including production Statistics mosaic migration and geometry. Its native production active-drag test (60 frames) measured mean 447.83 us/frame, peak 514.178 us; active resize (60 frames) mean 368.489 us, peak 503.257 us. Both recorded zero settings writes during active movement. Two-frame resize settlement averaged 1601.97 us, with a single write. This is synthetic native CI evidence, not an in-game FPS measurement.

## Qualification and exclusions
Native tests added for populated search clear target, geometry across font scales and widths, filter dimensions and transparency reset. The first source checkpoint `dc25b7f14d2a936ca712fcca5972ac3fbb13af87` passed Windows DLL #1481, vendored dependency, ArenaNet and Wiki verification; `ab14b0bc8885b716d0b5e35dff182554a0a82873` #1482 and `46582ea85e66232a2b10af1a9e54bdd3afb8c4e1` #1483 passed all four exact-commit workflows. The subsequent candidate changes require their own exact-commit gates. Finish narrow/wide and 22 px presentation tests; native input behavior, context actions, tooltip layout, dialog sizing, view/edit geometry, comparison uncertainty, acquisition grouping, and grid cache migration/performance. Perform required exact-commit CI, including Windows compilation and the workflow's embedded identity, distribution and regression gates. Owner explicitly waived independent DLL verification on continuation (do not independently download/inspect the archive or claim independent binary verification for the final candidate). In-game acceptance remains owner-owned. Do not close C1 or record a successful final delivery while required CI is pending.

Preserve font selection/rasterization, host isolation, data acquisition, storage/refresh architecture and accepted packages. C2/C3 were separately approved and are now lead accepted; see [C2](package-c2-ui-workflow.md) and [C3](package-c3-ui-engineering.md). No main merge or seed publication authorized.

## Subsequent qualification reconciliation

C1.2 at `4efb3c864aba4da0aaf965b03c4791de4823d429` (Windows #1487) passed all four exact-commit workflows and was accepted by the lead, including C1-F6. Historical pending notes above describe earlier checkpoints, not the later disposition. Owner host verification is separate. C2 and C3 subsequently received separate approval; see their ledgers. C3 adds retained-evidence warnings to collapsed Inventory group headings without changing C1-F6 grouping.
