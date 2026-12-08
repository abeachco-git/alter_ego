# Package B1 consolidation and B1.1 correction

B1 architecture accepted by independent lead at `0ed2861bbf7737083959b42ade6ab203780de1d7`: [Windows DLL #1474](https://github.com/abeachco-git/alter_ego/actions/runs/48144774375) passed required CI, and the lead independently verified archive and binary identity. B1.1 corrects representative Shopping estimate classification and has passed exact-commit qualification and independent DLL/distribution verification. Lead acceptance and in-game acceptance remain deferred.

| Finding | Candidate disposition | Qualification |
| --- | --- | --- |
| B-01 / related B-03 | One canonical panel; retired legacy cost/icon/vendor renderer. Description, collection and set retained as non-offer references. | Source review; in-game deferred |
| B-06 | Artwork admission decoupled. Fuzzy metadata search, set vendor parser and automatic legacy currency icon work removed. Selected description gap only, exact skin ID and existing scope claim. Shared currency artwork and compatibility rows retained. | Portable description fixture; B1 CI passed |
| B-07 | Tier/slot generation retained for measured gaps; shared unverified estimate suppressed by qualified fresh canonical coin vendor evidence. Estimates excluded from current comparisons/totals. | Read-only comparison and portable ranking fixture; B1 CI passed |
| B-09 | Exact relationship vendor/location actions; three narrowly qualified eponymous legacy location waypoint fallbacks. No unrelated skin-level waypoint. | Existing public seed evidence and portable ambiguity / association fixture; B1 CI passed |
| B2 | Implementation candidate; see final Package B reconciliation below. | Exact-commit qualification pending |

## Existing seed coverage, read-only

Wiki v2 public-download artifact 16065782533 (run 47831460359; SHA-256 cb3a03753478cc55183aa337b5d283c6a5e1ff4e753c5f2332588f659c96f417), ArenaNet Standard/Full public-download artifact 16021735226 (run 47728864593; SHA-256 1f5b67cde8a314ecd803a06d030bb44e06c38e192bdb62d2b6962ba4ebe2a468). Artifact checksums matched GitHub; SQLite integrity passed.

| Profile | Legacy skin prices | Associated default-skin item identities | Direct numeric vendor matches | Equivalent qualified structured current coin offers | Estimate gaps retained |
| --- | ---: | ---: | ---: | ---: | ---: |
| Standard | 279 | 323 | 0 | 0 | 279 |
| Full | 279 | 323 | 0 | 0 | 279 |

Read-only SQL/Python reproduction of deterministic links, exact-name catalogue groups and retained Wiki page corroboration (not compiled native reader execution). 41 preliminary skin name matches (130 vendor rows); 314 candidate exact-name groups from legacy-priced skins pass catalogue-side deterministic-link filter, 3 pass retained page corroboration, none yields a visible page-only vendor offer. Wiki seed contains no legacy skin metadata rows. Existing local legacy rows remain compatible.

Hardcoded derivation and stored mappings remain for uncovered identities and seed compatibility. Estimates lack verified availability and eligibility; current qualified coin vendor evidence supersedes them. Stock precedence, ranking, TP tie policy, bundle arithmetic and local-only Shopping unchanged. No new acquisition or publication.

## Deferred acceptance

- Independent lead acceptance of B1.1 and owner live UI acceptance.
- Live-test exact vendor/location menus, including the independently qualified location waypoint fallback. Other legacy nearest-waypoint guesses stay suppressed.
- Confirm descriptions, selected gap admission, restart, artwork/manual preview, list/hover/Shopping isolation, cancellation and unload.

### Equivalent-consumer review (source-level)

Selected Inventory item and Wallet currency details already use `Acquisition::Panel`; the vendor/location action is shared with their exact forward/reverse relationships. `CompareView.cpp`, `ItemPresentation.cpp` and `TooltipCore.cpp` have no calls to legacy Wiki acquisition, cultural pricing or the selected acquisition runtime. The two cultural runtime reads are the selected detail and Shopping estimate; `CommerceMappingCore`, `CommerceCache`, and `Commerce` retain the seed-compatible stored mapping. Legacy preview links, artwork workers and shared currency paths remain independent. The source location printkey is `Has vendor.Located in`; it proves relationship location pages, not teleportable destinations. No published location page contains `Waypoint`; two exact geography waypoint-name overlaps (Alliance Staging Ground and Thaumanova Reactor) are also location names and do not prove that the vendor source identifies the waypoint. Copy location name / Wiki reference actions are available on the actual offer. No new endpoint or source work was introduced for locations.

Supplemental metadata only admits after the canonical Wiki projection finishes, not during the early local-only snapshot; all live work still obeys public policy and cancellation.

### Narrow retained location waypoint fallback

Both published ArenaNet profiles independently corroborate the exact typed eponymous waypoint names, map IDs and chat links: Trade Commons / Trade Commons Waypoint (map 326, POI 902), Ligacus Aquilo / Ligacus Aquilo Waypoint (map 218, POI 937), Fort Marriner / Fort Marriner Waypoint (map 50, POI 1072). These are the only exact-location curated legacy mappings retained. Runtime reuses `Geography::ResolveLocation` against local public evidence, rejects ambiguity, wrong type/name/map and unknown observations, and attaches a labeled location fallback only to the exact matching location of the visible relationship. No substring, distance, nearest-POI or arbitrary first-vendor matching. Other legacy waypoints are unqualified and remain suppressed. Shopping remains local-only. The selected worker reads the three local candidates once per projection snapshot; Shopping reuses its existing public owner read.

## B1.1 — Shopping estimate classification

The existing cultural estimate remains an unverified fallback, shown under All (including existing resource and price filters) but not under the Vendor-only, TP-only or Stock-only source filters. It does not qualify personal stock for the Vendor-only filter. A shared portable representative classification drives source labels, source ordering, summary counters, comparable price ordering and TP/vendor totals. Estimates are counted separately, retain the displayed estimate, sort after comparable prices in both directions and never enter purchase totals. Existing canonical vendor alternatives, strict coin-only comparison, TP ties and stock precedence are unchanged. Regression coverage exercises the actual shared projection, summary, ordering and filter helpers. The separately tracked racial vendor investigation remains deferred; no acquisition or seed regeneration.

## Exact-commit qualification and delivery

B1.1 exact runtime `6771e931115e90b1ad1b4826242a02568e5b8f59`: [Windows #1475](https://github.com/abeachco-git/alter_ego/actions/runs/48155590390) passed 49/49 native regressions (including `persistence.wiki_reference`), ASan/UBSan, SQLite benchmark, Windows x64 UCRT, assets, linked version and distribution notices. [ArenaNet #610](https://github.com/abeachco-git/alter_ego/actions/runs/48155590323) passed dependency admission (seed compilation and publication skipped), [Wiki #221](https://github.com/abeachco-git/alter_ego/actions/runs/48155590130) passed offline qualification/replay (live/scheduled jobs skipped), and [dependencies #1447](https://github.com/abeachco-git/alter_ego/actions/runs/48155590175) passed. The independent focused local C++ harness exercised the exact changed helper block and new assertion block with controlled offer inputs, -Werror and UBSan; it is supplemental to the full CI run. Independently retrieved [artifact 16214090393](https://github.com/abeachco-git/alter_ego/actions/runs/48155590390/artifacts/16214090393): ZIP 6,360,275 bytes, SHA-256 `864afec1dde7e75653baaaa64d92ff2c6325d3de0e17fc2f02c017e6a98e1511`; DLL 9,642,496 bytes, SHA-256 `a251150a103acfd43c2b81c975b8a6cb109b8b90ec29b976e4f7335d942a35f8`. Archive CRC/digest, PE32+ x64, UCRT/no MSVCRT, GetAddonDef, linked file version 1.1.2.1475 / attempt 1 / exact run and commit, and both distribution notice Git blobs independently verified. B1.1 implementation and delivery qualified; independent lead acceptance and owner in-game testing deferred. No new live acquisition, production seed regeneration/publication, release or B2 work.

## Package B2 — Commerce and resource presentation consolidation

| Finding | Implementation / existing helper reuse | Evidence and remaining limitation |
| --- | --- | --- |
| B-01 | B1 canonical Acquisition::Panel and non-offer supplemental references. | #1474/B1.1 qualified; live selected/expanded details deferred. |
| B-02 | Skinventory uses RenderItemMarketQuote with exact mapped item name and shared listing/age interpretation. Inventory and item/equipment tooltips use the same projected quote; aggregate Inventory estimates keep SellableQuantity and EstimateInstantSale. Vendor sell value remains separate. | skin_search positive/empty sides, exact mapping, stale/invalid observations and fees; live wrapping deferred. |
| B-03 | ResourceProgress, InventorySource::LooseCount, CompareStock and PurchaseEvaluation remain the only qualification paths. DrawResourceCost/DrawResourceBalance use portable ClassifyResourceAvailability, shared by selected/reverse Wallet and Shopping hover. | wiki_reference semantic/quantity assertions; native_inventory storage qualification coverage; live colors deferred. |
| B-04 | Remove redundant generic unlock/stock/eligibility messages; retain source-specific restrictions, incomplete quantities, stale markers, actual unmet requirements and cultural estimates. Stock remains a loose acquisition item, not an unlock claim. | Source review; live contextual presentation deferred. |
| B-05 | B1.1 ranking/classification unchanged: stock first, TP tie, strictly cheaper qualified coin-only vendor; retained estimates separate; no recursive evaluation. | Existing ShoppingOfferFixtures plus shared market projection cases. |
| B-06 | B1 artwork/selected description independence unchanged. | Existing artwork_pipeline and wiki_reference. |
| B-07 | B1/B1.1 retained unverified estimates only where qualified coin coverage absent, outside Vendor filter and purchase totals/order. | Prior read-only comparison and B1.1 regression; missing racial vendor discovery separately tracked. |
| B-08 | Unknown holdings hide only the suffix; complete zero and positive partial counts stay distinct; unknown required quantities remain visible. | Actual ResourceBalanceText/ClassifyResourceAvailability fixtures. |
| B-09 | B1 exact vendor/location actions and qualified local waypoint fallback unchanged. | Existing exact relationship and geography fixtures; live menu actions deferred. |
| B-10 | ProjectMarketListing and ProjectMarketPurchase replace independent selected-item and Shopping method construction; validate exact identity, positive listing, observation time and availability. Past stale quotes retained but not ranked; future-clock quotes remain stale informational quotes, not qualified acquisition evidence. | Actual portable projection and purchase fixtures. No new requests; mapped quote age is oldest candidate coverage, not a claim about the winning row alone. The derived newest stamp fences mixed future-clock coverage without changing stored timestamps or request admission; mismatched candidate IDs fail closed. |

Resource text policy: normal required line; sufficient (including sufficient partial) green; confirmed shortage red with explicit amount short; partial unknown sufficiency amber with Have at least; complete balance with unknown required quantity normal; no suffix for wholly unknown holdings. Required coin numerals use normal text; holdings numerals and suffix use semantic text color while native denomination icons remain colored; wrapping uses existing measured cost-row helpers and font metrics. No storage, credentials, freshness/admission, seed schema or mapping change. UI::SuccessText reuses the existing refresh green, with WarningText and DestructiveText. 

Equivalent consumers: Inventory and reverse Wallet share Acquisition::Panel; selected Skinventory and Shopping share market projection and resource helpers; ItemPresentation cached item/equipment tooltips share the market quote renderer without demand. Compare and TooltipCore have no independent market/acquisition or resource-balance presentation to replace; no new functionality added. Inventory location and aggregate valuation semantics remain distinct from acquisition affordability. 

Live acceptance scenarios: narrow/wide selected panels and Shopping tooltips at 100/150% font scaling; coin denomination icons, wrapping and independent green/red/amber suffix, zero and hidden unknown; unknown required amount and partial already sufficient; actual mapped TP item name/age, unavailable listing sides, stale quote and sale estimates; stock and vendor restrictions, estimate fallback, exact vendor/location actions, artwork and description independence. No live testing in this package. 

Exact-commit CI and DLL delivery pending; independent combined lead acceptance remains open.
