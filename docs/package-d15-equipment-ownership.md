# D15 equipment ownership audit

The owner confirmed nine installed red infusions and seventeen template uses. These are separate measurements. A usage can identify an exact socket without identifying a transferable copy. The sigil report alone cannot establish the provenance of any particular row or the exact contents of the account.

## Evidence and limits

Reviewed GW2 Live 49ac2642 (ABI 1.7) and Configuration Probe 746a2fe7 including the capture baselines, field catalogue, extended observations and storage research. The provider can publish active and inactive equipment, explicit empty selections, applicability, binding and scoped equipment instance groups. Those groups relate parents within one observation. They do not identify physical installed components across templates, accounts or captures. Binding identifies a restriction. It supplies no multiplicity. The existing contract supports this host change. A Live-only exact count when no physical source exists would require independent evidence of component identity or a physical count. Counting socket references, distinct parent groups or the largest template cannot establish that count.

## Reproduction and correction

Against host bd9d61f9, the production parser and browsing projection gave the test character one generic installed contribution and one usage reference for the same matching sigil. Search correctly counted five including one loose. After a complete replacement or explicit clear it still counted five. The generic installed contribution survived without a matching usage. No original account capture was reconstructed. The regression uses representative item IDs and real production helpers.

D13-R2 localized installed dependency checks for positional stock. Equipment used an aggregate per character and item, without a corresponding position for an installed child. D14.4 preserved admitted template fields across API refresh. Its inventory fixture supplied a generic installed row without the corresponding parent socket list. Neither checking that usage adds zero nor checking retained tab contents exercises removal from a physical pool. No later selection stage repaired it.

1. ParseEquipment preserves ordinary parent socket lists and the existing active, standalone and inactive legendary pool overlap calculation. Newly retrieved active legendary socket contributions with a slot retain their parent coordinate in the installed namespace. This creates no physical legendary parent. EnrichProjection continues to exclude reusable unlocks from installed stock.
2. The ABI validator and ProjectExtendedEquipmentTab qualify fields. BrowsingHistory and the session-qualified configuration owner retain independent fields at their own timestamps. ProjectBrowsingEquipmentReferences carries upgrade and infusion completeness separately. Raw references preserve socket coordinates. An omitted list cannot clear an older list. A failed identity affects that address.
3. InventorySource::ReadDisplay finalizes the derived copy after all template projection paths. ReconcileInstalledPools uses LiveStockSelection::From and selected active parent evidence. Match by owner, character, unique slot, parent ID, collection and component occurrence. API lists can be compact, so consume equal IDs one for one without assuming their ordinal is a Live socket number. Pair the physical quantity with its Live location through Position and InventoryDisplaySelection. A changed or empty parent displaces its attributed children. A complete collection displaces absent occurrences independently of the other collection. Partial observations can establish positive uses.
4. Preserve independently supported reuse in the existing pool up to simultaneous template demand, capped by previously evidenced stock. No usage adds a physical copy. Ambiguous parents, unlocated contributions, pre-change unlocated legendary cache rows and unmatched inactive pools cannot be assigned to a specific socket. They remain aggregate evidence. A later normal physical retrieval can supply the new attribution. No forced refresh or new deadline.
5. Reindex the browsing copy after splits and removals. API rows and retained fields persist independently. Each publication derives the result anew. A database read alone never qualifies a historical receipt as current. The normal session and address rules still apply. Cross-machine arbitration is unchanged.

## Consumers and coverage

| Domain | Evidence owner and production path | Fallback and consequence | Regression |
|---|---|---|---|
| Installed upgrades, infusions and enrichments | ReadDisplay, ReconcileInstalledPools, InventoryDisplaySelection, InventoryGroupCounts, PrepareSelectedItem, PhysicalSections and InventoryLocations | API supplies physical counts. Live determines known usage. A paired location reports Live location and API quantity. Usage alone adds no stock. | EquipmentOwnershipRegression inside native_inventory |
| Equipment and build tabs including stats, skills and empty selections | LiveConfiguration, BrowsingHistory and DisplayConfiguration for Characters and browsing. CurrentConfiguration for current recognition. | API supplies unobserved fields. A physical quantity cannot veto a qualified socket. Active recognition stays current-only. | build_compare_core and native_inventory |
| Automatic retrieval | CharacterScopes::LiveCoverage::Remainder and RefreshEngine::LiveApiRemainder | API may still be needed for physical ownership even with full tab coverage. No new demand or cadence. | section_refresh and auto_refresh_policy |
| Bags, bank and shared inventory | LiveStorage::QualifyReply, PublishedItemAdmission and LiveStockSelection | Qualified coordinates replace contradictory occupants and dependent children. Unknown stack quantity supplies no number. Independent positions survive. | native_inventory |
| Acquisition, Compare and shopping | AcquisitionRuntime uses Read and CurrentLiveStockSelection for usable loose stock | Installed observations and retained template uses cannot be spent. No browsing quantity is promoted into availability. | native_inventory and build_compare_core |
| Wallet and materials | NativeAccounts uses LiveWallet::Qualified and LiveMaterials::Qualified. DisplayRow and SelectBalance distinguish display and usable wallet evidence. | Known zero is a measurement. Partial omissions give no new balance. API fills outstanding evidence. | native_inventory and section_refresh |
| Pets | NativeAccounts uses QualifiedRoster and PositiveOwnership | A known predicate and a positive ownership set have different meanings. Empty partial results establish no roster-wide absence. | existing pet policy and configuration fixtures |
| Vault | Clears uses QualifiedIndependent and period reconciliation | Qualified complete empty membership, zero progress and false claim replace older facts. API-only fields and original reset protections remain separate. | section_refresh |

The confirmed correction is confined to equipment and its installed contributions. Adjacent domains were reviewed for the same pattern, with existing regressions retained. This review does not establish native coverage for unobserved fields.

## Acceptance cases

The fixture goes through API parsing, ABI row validation, typed configuration projection, retained publication, admission, stock selection, search, grouping, physical sections and selected location objects. It also writes and reopens the private SQLite cache, reads retained fields, checks inactive session eligibility and rejects a replacement binding. It exercises the helpers used by the renderer and does not drive an actual game or network session.

| Case | Expected selected evidence |
|---|---|
| Same sigil on one character, three installed elsewhere and one loose | Five owned, four installed, one matching template location on the first character |
| Different sigil or explicit clear | Four old copies supported, three installed. New usage alone has unknown physical quantity. Independent infusion unchanged. |
| Empty or different parent | Attributed old upgrades and infusions leave installed stock |
| Missing socket evidence | Preserve independent API contributions |
| Two armor items sharing a rune ID, one repeated in another tab | Two owned across three uses. Clearing one without a group leaves one. |
| Amulet enrichment | Match once and remove on explicit clear |
| Repeated infusions including a legendary parent | Nine installed, zero loose, seventeen template locations. Same result after API replacement and cache reread. |
| Reusable Armory component | Use the unlock count once. Retain usages and exclude duplicate installed stock. |

In-game check when convenient — expand the two known items, compare quantity and usage locations across tabs, refresh and switch characters. This is a UI check. No additional Configuration Probe capture is needed for this host correction.
