# D14.4 — shared configuration ownership (unqualified foundation candidate)

## Status
Audited parent: efb6a39056066df3551f0188c2f456b8a2207ef7 (#1936, owner-supplied baseline).
Host-only foundation. Do not treat this as D14.4 acceptance or a qualified runtime.
No provider, Probe, cadence, ABI, or UI layout changes.

## Implemented candidate changes
- LiveRuntime.h: RetainedEquipmentObservation::StampEligible/Eligible now use existing exact address and session admission only; an API success clock is not a Live observation. InventoryDisplayStamp selects the original admitted instance or legacy body stamp, without an API veto.
- LiveRuntime.cpp: RetainedEquipmentForDisplay reuses CharacterActivity::InactiveLiveSession and CharacterIdentity::SameAddress. Removes API freshness checks from the retained equipment selection, body and instance history. CurrentConfiguration and gameplay acquisition are unchanged.
- NativeAccounts.cpp: ReadDisplay removes its second physical API timestamp decision and consumes the retained owner's stamp. Existing ProjectEquipmentReferences and ProjectEquipmentInstanceReferences remain the inventory publication adapters; no change to physical stock reconciliation.
- GW2API.cpp: RequestCharacterActivityRefreshAddresses and RequestNativeCharacters reuse CharacterScopes::Due and OpportunisticSummary for actual due masks. Combined planning and the broker's dispatch callback require full due coverage rather than any due scope. CombinedAttempted records actual dispatch, preserving narrow repair/admission for original unsent demand. Manual summary behavior is unchanged.
- tests/native_inventory.cpp: supersedes the previously expected API timestamp retirement pursuant to the owner directive; preserves newer-session and identity negative controls and adds retained browsing projection checks.
- tests/section_refresh.cpp: adds full versus partial due-mask and unrelated crafting-only demand controls. These tests are not yet compiled or executed.

## Remaining implementation and qualification
- F1/F2: the runtime still retains a single legacy equipment body plus ABI 1.7 rows, not a shared per-template Build and Equipment history. RunConfiguration projects only active and selected inactive Build bodies even when the scoped read returned ALL. A shared browsing owner needs to consume admitted field evidence with original provenance and preserve omitted fields; current receipts must remain separate. LiveConfigurationPersistence::AdmittedBuild/AdmittedEquipment, LiveConfigurationStore::CaptureFields/Read, and existing exact-tab and dependency helpers are the starting point. Do not promote durable timestamps into current gameplay receipts. Review binding retention, sparse specialization/legend evidence and dependency retirement before constructing browsing bodies from history.
- F3: LiveApiRemainder remains without a production caller. Current qualified scope/field masks must be derived from actual admitted receipts, not positive IDs, API agreement or stale retrieved template counts. Incomplete active-only acquisition cannot assert all-template coverage. Physical ownership, API-only metadata/fields and reconciliation remain separate demand. Apply the same remaining-demand policy to initial admission (CharacterCoordination::DueCharacterAddress), opportunistic batching, worker admission, actual narrow dispatch, NativeAccounts::ScopeDue/InspectStorageScope and freshness. The combined-planning candidate is only a prerequisite.
- F4: CharacterDetailView::RenderBuildPanel and RenderCharacterPetsPanel still use CurrentConfiguration; RenderEquipmentPanel uses the equipment-only display path. CompareView::Render currently supplies empty Live evidence to inactive targets. Library capture/wardrobe and recognition paths need explicit distinction between browsing and action evidence; audit all tooltip, health and footer callers. Do not add page-local source selectors.
- F5: complete production integration fixtures for all fourteen owner scenarios, compile and execute the existing GCC/UCRT gates, qualify the exact runtime commit, retrieve and independently inspect the artifact. Existing source fixtures alone are not qualification.

The foundation is deliberately not a closure. Preserve concurrent changes and rebase/review before advancing the authorized branch.
