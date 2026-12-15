# D14.4 — shared configuration ownership (qualification candidate)

Audited parent: efb6a39056066df3551f0188c2f456b8a2207ef7 (#1936, owner baseline). Host only. No provider, Probe, cadence, ABI, or UI layout changes.

## Implemented
- LiveConfigurationStore::CaptureFields and LiveConfigurationPersistence::AdmittedBuild/AdmittedEquipment remain the typed admission and projection owners. BrowsingHistory merges only admitted independent fields at their original observation stamps; the existing address/session-qualified retained owner holds per-template bodies plus ABI 1.7 instance evidence. ALL reads preserve every qualified returned template without adding acquisition.
- CurrentConfiguration and CurrentConfigurationCoverage remain distinct from DisplayConfiguration. ActiveRecognition excludes historical bodies. Explicit empty fields replace older positives; omitted fields and busy observations do not renew browsing evidence. API success does not retire retained bodies.
- CharacterScopes::LiveCoverage::Remainder calls RefreshEngine::LiveApiRemainder. Due/Fresh use the remaining scope mask. Runtime coverage is derived from the actual admitted fields and ALL extent, independent metadata and existing current context/age, not API agreement. Initial character admission, opportunistic candidate selection, worker admission, combined broker callback and narrow dispatch revalidate coverage. Character footer projects Live coverage without writing API timestamps.
- Full automatic summaries require actual full due demand; unrelated outstanding scope cannot authorize full configuration retrieval. Manual summary behavior unchanged. Physical ownership remains independent.
- Characters Build/Equipment/Pets and Compare use DisplayConfiguration and the same selected-template accessors. Inventory active/inactive browsing uses RetainedConfigurationForDisplay and retains accepted ABI 1.7 location/instance projection. Current capture/action paths still use current evidence.
- Regression sources extend build_compare_core (per-template history, explicit empties, omissions, receipt coverage and recognition separation), section_refresh (actual Due/Fresh, physical remainder, coverage change, reconciliation, full versus narrow summary) and native_inventory (API refresh must not erase admitted equipment references).

## Qualification correction
- #1937 failed at native regression compilation: missing aggregate default initializers for retained history and bodies. The correction retains warning-as-error and the existing fixture.
- The follow-up candidate also drives public metadata for every independently acquired ALL-template row and limits opportunistic summary candidates to an original seed with full remaining demand.
- Inventory browsing projects the shared retained typed fields for every qualified tab. Raw instance rows supplement unobserved coordinates and supply only observation-local equivalence counts; projection identity is separate from original field ages. Added native inventory regression for omitted inactive weapon/socket observations, explicit empty replacement, and no synthetic group/physical counts.

- Inventory scope scheduling, opportunistic account storage planning, and dispatch now use the shared LiveApiRemainder with separate extent, quantities, binding and API-only instance attributes. Complete empty storage needs no optional fields; occupied ordinary items still require API-only instance details. Physical equipment remains independent. Manual pulls are unchanged. Added storage remainder and complete-empty socket replacement regressions.

- Characters and Compare now expose independently observed Live-only inactive build tabs through one semantic selector. The Library header uses that selector to choose the exact tab but resolves capture using current/retrieved evidence only, never the historical browsing lease. Selector regression covers independently observed inactive tabs and subsequent retrieved-row arrival.

- #1938 passed native compilation, required offline regression tests and UCRT DLL build at 07c03e9df33d358834a2bf36f64d9610a26dc0f7. #1939 failed native regression compilation because an Inventory projection helper omitted its item-ID argument. The next candidate corrects the actual call.
- Library Save/Share selectors and snapshots use the same semantic browsing selection while actual capture requires current or independently retrieved evidence. Character equipment weapon skill context and Ranger membership use the shared observed build bodies. Browsing comparison and ranking use DisplayConfiguration; logged-in recognition remains on CurrentConfiguration.ActiveRecognition.

- Roster actions now select the same semantic active configuration as Characters and Compare; the established Library capture checks remain responsible for export readiness. Older raw instance-group and socket assertions no longer contribute contradictory counts after newer typed parent/socket evidence. Inactive raw explicit empty positions are projected independently.

- #1940 passed all 52 offline regressions but failed UCRT compilation because the new storage coverage helper preceded the LiveHost namespace alias. Moved the existing alias before its first use.

- Pet-to-build navigation now resolves semantic Live-only templates under the existing identity reference. The active-loadout shortcut uses current scope remainder and exact active evidence, not stale API freshness/selection gates; historical browsing still cannot drive the shortcut. Equipment context menus accept admitted Live-only tabs but do not bypass capture qualification.

- Inventory footer now receives the same frame-admitted storage remainder as the visible immutable row publication, rather than resampling a newer Snapshot. Retained complete bag quantities remain independently presented, without disguising outstanding API instance attributes as completed retrieval.
- Independent artifact verification of the earlier #1938 baseline: ZIP SHA-256 1118a48bd11a8f889ae354f7ebfc9494cfe7ff4585b3dca05915c6f0fdfb2a10 matched GitHub; DLL SHA-256 ccaaa9715fe223e1dd6497f55563574683932a13e079cab7ab2552c96ffdbccb; embedded commit 07c03e9df33d358834a2bf36f64d9610a26dc0f7, PE32+ x64, GetAddonDef export and UCRT imports verified. This is not final delivery.

## Remaining qualification and audit
- Exact GCC/UCRT CI and artifact verification required. No claim that the new tests have passed until CI completes.
- Roster actions, Library selectors, snapshots, browsing comparison and character weapon/pet context are migrated. Active gameplay recognition remains separate. Navigation and source presentation are integrated; exact-commit qualification remains required. Inventory API remainder is integrated for Bags, Bank and Shared inventory; populated ordinary items retain API-only instance detail demand. Physical ownership remains separate. Unsupported Revenant skill ordering and unobserved fields/metadata can legitimately retain API demand.
- All fourteen owner scenarios must be exercised through production integration, including actual dispatch changes and account/session transitions. No isolated helper result establishes runtime acceptance.
