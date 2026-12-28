# GW2 Live host integration — current contracts

Read [AGENTS](../AGENTS.md) first. This reference replaces the incremental Package C/D implementation ledger. [Full historical ledger](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md) preserves exact commits, artifacts, tests, provider handoffs and unresolved findings at each checkpoint. Historical instructions are NOT current authority. In particular, old API watermark admission, catalog vetoes, signed distribution, active-only browsing and winner-only persistence rules are superseded. Consult the current owning references and actual production callers; do not restore superseded safeguards.

## Source authority and observation semantics

[AGENTS](../AGENTS.md#independent-source-authority-owner-directive-2026-12-14) owns independent source authority and valid empty/zero/false/null. [Freshness](freshness.md#d16--observation-selection-and-acquisition) owns source selection, retention, fallback and demand. Preserve original provenance and exact structural, namespace, identity and parent dependencies. Partial wire observations retain independent qualified fields; omission is not emptiness. Metadata interpretation is separate from observed identity. Current action evidence, retained browsing, positional extent and usable stock are distinct.

## Distribution, lifecycle and ABI

This section owns installation and lifecycle. See the [user installation guide](live-companion-distribution.md) for user-facing instructions. GitHub managed distribution and explicit local DLL selection are the trust boundaries. Hash and ABI checks establish integrity/compatibility, not publisher authentication. No independent signing policies, ordering floors or rollback. Preserve protected immutable paths, file/process leases, exact byte verification, restricted loading and cooperative shutdown. No forced unload.

### Manual installation contract

In Alter Ego settings, expand GW2 Live and choose Open companion folder. The sole manual inbox is `<Alter Ego storage root>/live/GW2Live.dll`. Copy the compatible Windows x64 provider to this location and choose Install local DLL. If Live is enabled, the verified DLL activates in the same game session; otherwise enable it when ready. Replace the inbox DLL and repeat the import to select a development replacement; no rebuild of the host is needed for a supported ABI. The inbox is retained and never directly mapped. No search of other folders or arbitrary URLs. Removal unloads and deselects the installed version, not the manual inbox. Managed checks never silently replace a manual selection.

### Managed discovery and approval

The ordinary versioned release contract uses the fixed public repository `abeachco-git/live-releases`. Retrieve the bounded GitHub latest-release JSON, select exactly one uploaded `GW2Live.dll` and `GW2Live.dll.sha256`, and use only constructed official tag asset URLs and controlled GitHub HTTPS asset redirects. The sidecar is exactly the GNU sha256sum line (64 lowercase hex, two spaces, filename and LF). Validate native GitHub digests when present. Capture release ID, tag, binary/sidecar asset IDs, size and checksum; explicit approval precedes DLL transfer. Recheck the offer before and after transfer and current selection under the install lock. Changed offers require new approval. The checksum establishes integrity against GitHub metadata, not independent publisher authentication. Release notices are supplied by the release contract; the host downloads only the DLL and checksum.

### Local state and activation

Both sources stage immutable verified bytes in `live/installed` using `live/install-staging`. The SQLite `live/installation.sqlite` ledger retains the selected identity, enable preference and protected process selections by PID plus creation time. The legacy previous column is cleared on preparation and selection; no rollback version is retained. The manual identity uses the file digest; GitHub identity also includes release and DLL asset IDs. No signature policies or ordering floors. A new installation begins disabled. Old private signed-test state remains untouched under its original names and is not automatically trusted or migrated; explicitly import a known DLL again. Unrelated addon data is untouched. The initialization marker prevents a missing new ledger from being silently recreated. An actual mapped version remains protected by its process pin and file lease, including across concurrent game instances. A same-process pin may retire only after verified unmapping; exited-process pins are pruned by exact PID and creation identity. Old recognized unprotected versions are cleaned; unknown or busy paths remain untouched. No rollback action.

The original protected absolute-path, no-reparse, restricted dependency and verification-to-mapping protections remain in the one loader. Preflight checks x64 PE/DLL header and section bounds. Negotiate the highest supported ABI, trying older supported minors only on explicit incompatible-ABI status; reject malformed responses, invalid capabilities/function ownership and initialization failures. Cooperative shutdown never forces unload. Missing/corrupt/incompatible binaries fail closed to API fallback; no independent publisher authentication is claimed.

Prepare local selection and activate independently of remote availability after core readiness. Enable initializes the selected binary immediately; disable closes gameplay admission, invalidates prior management revision, cooperatively drains and unloads the DLL and retains the installed bytes. Managed and manual updates verify and promote candidate bytes before stopping the old provider, commit the selection and initialize if enabled. Removal stops and unloads before clearing the selection. No forced unload: BUSY or ambiguous shutdown retains the mapping and its protection, reports failure, and leaves gameplay disabled. Automatic release discovery uses the existing approximately 20-second startup delay and retry scheduling without suspending gameplay; a toggle during discovery cancels the check and executes on the same worker. No autonomous worker or new polling. Lifecycle actions affect the current game instance; other instances retain their protected mapping. Activation failures remain separate from release discovery outcomes and are retried by explicit activation.

The standalone Build Information section in Nexus settings, directly above Maintenance & Diagnostics, displays Alter Ego build details and the running provider's negotiated product version and Git commit, plus the SHA-256 of the verified mapped binary and its source. The abbreviated commit and digest have full-value hover text. These values are copied on the existing lifecycle worker, independently of gameplay identity and update discovery; installed identities never substitute for the running DLL. An inactive retained module is labeled separately. No additional polling or DLL interface change is needed.


Negotiate highest supported ABI, downgrade only on explicit incompatibility. Current integrated provider contract is ABI 1.8; earlier supported versions retain their negotiated capability limits. Use actual mapped interface capabilities and pointer ownership, not installed file or release metadata. RuntimeHost/Manager/ModuleOwner own call admission, lease and drainage; no retained provider pointer outside lease. Common bounded staging checks request/context, envelope, capacities, row identities and malformed representations; domain owners establish semantic coverage and final publication. Partial responses retain qualified facts. Capability-local failure must not disable unrelated valid operations.

The shared gameplay sampler establishes verified address/context; identity events invalidate but do not establish it. Account GUID, character binding, credential generation, management revision and relevant context fence publication. Character screen is not gameplay admission. Invalidate the gameplay lease on the existing render owner as soon as Nexus reports non-gameplay, independently of the one-second qualifying sampler; queued or completed old-context requests cannot publish or count as failures. Keep identity and capability readiness separate; do not impose unrelated endpoint permissions. Preserve original approved sampling and context fences, not new timing rules.

Disablement, session retention and API fallback follow [freshness policy](freshness.md#d16--observation-selection-and-acquisition).

## Acquisition and scheduling

Use existing domain workers and shared FIFO capture admission; see [D13-R4](package-d13-r4-acquisition.md). RuntimeHost/Manager own provider call admission; HasCapability is evidence eligibility, CanAcquire and Claim/Available enforce pacing. All cadence, demand, retry, API remainder and receipt validity rules are owned by [freshness](freshness.md#live-acquisition-and-scheduling). Do not implement a parallel policy.

## Configuration, equipment and capture

LiveConfigurationStore::CaptureFields and LiveConfigurationPersistence::AdmittedBuild/AdmittedEquipment own typed admission. BrowsingHistory retains independently admitted fields at original stamps, by exact account/address/session/template. CurrentConfiguration and CurrentConfigurationCoverage are separate from DisplayConfiguration; ActiveRecognition excludes historical bodies. ALL reads retain every qualified returned template; active selection and inactive body are independent. An active-only read cannot erase unrelated inactive bodies. Omitted fields do not renew or clear older fields; explicit empty replaces them. API success does not retire retained bodies. No duplicate page-specific source arbitration.

Characters, Compare, Inventory and Library semantic selectors share the same admitted bodies. Live-only inactive templates remain selectable. Use DisplayConfiguration for browsing/ranking and RetainedConfigurationForDisplay for Inventory; current recognition, Fast Load and capture/action paths keep their own current or independently retrieved qualification. Historical browsing alone cannot authorize export. Scope capture to requested owning categories; unrelated missing relic/aquatic positions cannot block independent land rune capture. Full capture requires all applicable categories. Unknown required fields cannot become authored clears. Share popup owns one immutable capture; no later link substitution.

ConfigurationCoverage derives actual ALL extent, selection, complete per-template fields and independently retrieved names. Relic belongs to complete equipment template. Core/crafting, unsupported palettes, unobserved fields and character-wide tools remain independent. No API fallback merely for supplemental build-link weapon IDs. Keep exact-template fallback for genuinely unsupported/unobserved fields under the owning compatibility rules, not stale overwrite of observed facts.

- Equipment: exact template/slot/base dependencies; explicit empty base retires dependent stats, sockets, skin and binding. Complete socket collection including empty establishes its extent; partial positives do not prove removal. Preserve independent socket applicability, unreadable, unused and installed states. Optional metadata/binding/appearance/weapon skills do not independently defeat body coverage. Explicit zero selected stat is “Stats not selected”, not definition default or unknown; positive saved requirement differs. Fixed-definition stats and saved requirement formats unchanged.
- Appearance: never infer missing Live skin from default item skin. Retrieved default convention requires verified base metadata. Dyes depend on exact template/slot/base/skin/channel. Preserve qualified removers/inapplicable channels and do not revive contradicted retrieved colors. Metadata-dependent geometry/export qualification is separate from observed IDs.
- Build: exported specialization, trait and skill IDs survive missing catalog. Infer specialization from traits only with verified relationship; anonymous positive tiers retain identity without invented parent. Explicit empty tiers and utility positions are evidence. Terrestrial/aquatic skill positions independent. Ranger configured pet membership independent of permanent roster and summoned pet. Revenant configured pairs per environment, unordered identity with independent known mask; no cross-receipt merge or inferred activation/associated skills. Compatible ordered retrieved first-stance associations require matching environment/elite context. Direct skill IDs do not establish stance-palette contradiction.
- Binding: current account/character predicates, exact owner and definition policy independently optional. Explicit unbound requires both current predicates false. Unknown is not false; definition policy zero is known none, not current binding. Never infer owner from storage character. Exact physical association needs matching qualified evidence; no cross-capture instance identity.

Cache migration history remains in [storage](storage.md) and archived ledger: revision 19 storage binding, 20 equipment binding, 21 extended coordinates, 22 explicit zero stat, 23 anonymous trait evidence. Preserve prior rows, timestamps and sidecars through migrations; do not modify previously qualified schemas in place.

## Storage, physical ownership and collections

GWL_OK establishes complete independently qualified positional extent; GWL_PARTIAL establishes returned qualified coordinates only. Partial item coordinates do not require same-reply capacity. Actual incompatible geometry is structural; missing capacity prevents complete extent, not independent item admission. Unknown occupied quantity/binding/owner/metadata does not defeat positional coverage. Complete extent retires older omitted coordinates; explicit empty supersedes old occupant. Occupied position is not usable stock. Keep LiveItemAdmission::CompleteScope / LiveStockSelection::Replaces separate from LiveQuantityKnown / CompleteQuantities. Matching independent API quantity can supplement unknown Live count. Do not manufacture zero from unknown occupied quantity.

Use PublishedItemAdmission, SelectLiveStock, CurrentItemLocations, PhysicalItemQuantity and shared Inventory publication for search/group/grid/detail/physical locations. Retained bag display and scheduling use AdmitRetainedBags and the same binding-qualified publication. API can supplement missing fields without retiring the session. Capacity does not require quantity; complete empty scope requires no optional fields. Loose crafting materials/trophies/upgrade components need no selected stats, charges or installed-component retrieval; unresolved/other items retain applicable API instance fallback. Usable stock requires independently usable evidence, not merely retained browsing. Transfer/sale eligibility is separate; installed/equipped/guild/Armory stock is not loose stock.

Parent replacement/empty or complete socket removal retires attributed installed children; partial positive sockets do not establish absence. Preserve independent loose stock, other positions/characters/accounts and unrelated components. See [D15/D15.1](package-d15-equipment-ownership.md) for shared physical reconciliation: ordinary fixed installations count once across template references using same-observation parent instance group, socket family/index and exact identity. Never compare group numbers across responses. Match/absorb overlapping API pool contributions once, retain residual evidence; no template usage alone adds a physical copy. Distinct parent IDs or independently established simultaneous occurrences support a minimum, not unobserved extra copies. Reusable/legendary/unknown classification cannot gain copies by this rule; Armory unlocks remain authoritative. Keep physical tools and standalone stacks outside template coverage independent. The ABI 1.7 ALL provider emits a full template-position skeleton with GWL_PARTIAL even when positional identity/emptiness is complete. Validate contiguous template geometry and actual known coordinates independently of optional fields. A qualified ordinary equipped instance group establishes a physical display contribution without a private API row; one group contributes once, and an ungrouped ordinary occupied item establishes a minimum, not exact multiplicity. Complete applicable position coverage (including a whole broad gear category in a complete skeleton) bounds any comparable API remainder. Consume overlapping API contributions before adding Live rows; retire excess only with qualified applicable coverage. Genuinely partial geometry or instance equivalence leaves unresolved quantity explicit. Preserve newer independently preferred API observations, subsequently contradicted ALL evidence, standalone stacks, tools and Armory unlocks. Missing classification preserves the observed location without inferring ordinary ownership; a slotless matching ordinary gear row is comparable, but missing metadata alone cannot retire unclassified slotless stock. Installed contributions use the same source-watermark precedence, including empty physical API scopes, and count a known parent/socket group once even at repeated active coordinates. Search, groups, item details and the physical grid share the derived publication; operational stock and the stored API snapshot remain separate. No polling, ABI or schema change.

Material and wallet balances are semantic keys: qualified zero supersedes older positive, omission does not clear. Material balance authority independent of duplicate API display coordinates; physical mapping remains separate. Wallet retains independent API and Live values, not winner-only persistence. Partial Live never marks full API scope success. Missing public definitions do not veto IDs. Ranger roster true/false facts use current session projection, preserve positive history/manual ownership, never infer false from omitted IDs. Configured membership uses admitted position mask; pending names may display ID placeholders without inventing ownership.

## Wizard's Vault

[D14.1](package-d14-1-vault.md) owns independent period identity/deadline, membership, chest, progress and claim evidence. Do not require exact API objective membership, deadline equality or API agreement to admit qualified Live. Preserve independently observed zero/false, empty membership and independent optional metadata. Nonzero uint32 targets including UINT32_MAX are valid; signed 64-bit internal counters preserve exact values. Reject actual expired/malformed period evidence; do not add calendar-equality or exact Live matching safeguards. Original API-only reset grace (60s), request crossing reset, previous-period fingerprints, cache-busting/rollover retries and stale claimed carryover safeguards remain. No prior-period current display. Preserve 15s cadence and source-neutral reminders; see [freshness](freshness.md), [UI reference](ui-components.md). Definition availability is separate from progress/claim admission.

## Fast Load, roster and diagnostics

Companion is sole qualified Fast Load execution owner; no legacy native fallback or automatic retry. Preserve On/Confirm first/Off, exact verified target binding and existing menu. One lease spans fresh complete roster and single submission; unique selection IDs, exact names/bindings and receipt identity. Acknowledgment establishes submission only; uncertain receipt enters pending outcome. Existing one-second sampler confirms two consecutive matching observations within 60s; changed binding, missing identity or gap over two seconds breaks continuity. Preserve independent roster map location and metadata hover responsiveness; no capture gate around metadata.

Health distinguishes capability eligibility, acquisition attempt, provider OK/PARTIAL, host admission, publication, current evidence and demand. Historical acceptance is not proof of current displayed coverage. Do not create source rejection from diagnostics, ordinary busy/expiry, pending metadata or API disagreement. Report actual outstanding fields, not invented full coverage. Title-bar source label and Settings diagnostics follow [UI conventions](ui-components.md); preserve source provenance, raw exceptional status and actual mapped DLL identity. No credential/private data leakage.

## Qualification and remaining work

Current delivery and owner acceptance are tracked separately in [development status](development-status.md), [roadmap](roadmap.md) and [live acceptance](live-acceptance.md). Principal R1A #1914 and R2 #1919 accepted; R1B and dependent installed corrections, R4 #1922, D14.1 #1924, D14.4 #1944 and D15.2 #1958 have their own exact qualification records. Do not infer lead/game acceptance or D12 lifecycle qualification from later host CI. Provider/Probe research already performed is evidence; consult established capture baselines and native-field catalogue before proposing new research. No new provider/Probe changes or scans authorized by this reference.

Regression coverage must exercise independent API disagreement, later API publication, missing metadata/permissions, valid empty/zero/false/null, partial extent, parent/socket retirement, inactive session retention, manual sync, disable/re-enable, combined/narrow neutral cancellation, actual field demand and source-neutral reset/reminders. Use production helpers and equivalent consumers; exact CI and artifact verification for runtime changes. See [regression index](regression-testing.md), [repository workflow](repository-workflow.md). Owner gameplay checks and unresolved engineering remain in their owning ledgers.

## Historical section references

These links are archival evidence, not active instructions. The original full ledger is linked above.

<a id="current-source-selection-correction-2026-12-13"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#current-source-selection-correction-2026-12-13)

<a id="first-independently-testable-layer"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#first-independently-testable-layer)

<a id="dedicated-release-transport"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#dedicated-release-transport)

<a id="initial-qualification"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#initial-qualification)

<a id="durable-trust-ledger-and-process-selection"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#durable-trust-ledger-and-process-selection)

<a id="windows-immutable-filesystem-boundary"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#windows-immutable-filesystem-boundary)

<a id="filesystem-qualification-correction"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#filesystem-qualification-correction)

<a id="stale-process-record-retirement"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#stale-process-record-retirement)

<a id="public-c-abi-negotiation"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#public-c-abi-negotiation)

<a id="actual-windows-module-boundary-candidate"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#actual-windows-module-boundary-candidate)

<a id="serialized-management-operations-candidate"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#serialized-management-operations-candidate)

<a id="host-runtime-and-settings-candidate"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#host-runtime-and-settings-candidate)

<a id="private-interoperability-and-interrupted-promotion-qualification-candidate"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#private-interoperability-and-interrupted-promotion-qualification-candidate)

<a id="multi-instance-retention-and-bounded-cleanup-candidate"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#multi-instance-retention-and-bounded-cleanup-candidate)

<a id="negative-loader-and-cancellation-qualification-candidate"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#negative-loader-and-cancellation-qualification-candidate)

<a id="final-standalone-qualification-follow-up-candidate"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#final-standalone-qualification-follow-up-candidate)

<a id="package-d-residual-corrections-and-outstanding-integration"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#package-d-residual-corrections-and-outstanding-integration)

<a id="typed-interface-continuation-candidate"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#typed-interface-continuation-candidate)

<a id="package-d--live-source-decision-policy-candidate"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#package-d--live-source-decision-policy-candidate)

<a id="package-d--bounded-typed-host-reads-candidate"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#package-d--bounded-typed-host-reads-candidate)

<a id="package-d--runtime-read-access-and-fast-load-migration-candidate"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#package-d--runtime-read-access-and-fast-load-migration-candidate)

<a id="package-d--wallet-persistence-candidate"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#package-d--wallet-persistence-candidate)

<a id="package-d--host-gameplay-context-candidate"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#package-d--host-gameplay-context-candidate)

<a id="package-d--wallet-consumer-integration-candidate"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#package-d--wallet-consumer-integration-candidate)

<a id="package-d--scoped-configuration-contract-candidate"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#package-d--scoped-configuration-contract-candidate)

<a id="package-d--authenticated-scoped-runtime-candidate"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#package-d--authenticated-scoped-runtime-candidate)

<a id="manual-fast-load-host-transaction"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#manual-fast-load-host-transaction)

<a id="active-configuration-and-loadout-recognition"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#active-configuration-and-loadout-recognition)

<a id="retrieved-capture-selection-correction-candidate"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#retrieved-capture-selection-correction-candidate)

<a id="package-d--shared-build-contradiction-admission-correction-candidate"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#package-d--shared-build-contradiction-admission-correction-candidate)

<a id="manual-configuration-refresh-preflight-candidate"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#manual-configuration-refresh-preflight-candidate)

<a id="inventory-and-bank-typed-admission-foundation-candidate"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#inventory-and-bank-typed-admission-foundation-candidate)

<a id="inventory-and-bank-durable-source-evidence-candidate"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#inventory-and-bank-durable-source-evidence-candidate)

<a id="storage-source-arbitration--protective-inventory-projection-candidate"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#storage-source-arbitration--protective-inventory-projection-candidate)

<a id="demand-driven-storage-acquisition-candidate"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#demand-driven-storage-acquisition-candidate)

<a id="ranger-pet-collection-positive-evidence-candidate"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#ranger-pet-collection-positive-evidence-candidate)

<a id="shared-visible-demand-edge-correction-candidate"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#shared-visible-demand-edge-correction-candidate)

<a id="material-storage-admission-candidate"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#material-storage-admission-candidate)

<a id="wizards-vault-conservative-progress-presentation-candidate"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#wizards-vault-conservative-progress-presentation-candidate)

<a id="selected-item-live-observations-candidate"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#selected-item-live-observations-candidate)

<a id="live-storage-and-wallet-publication-identity-fence-candidate"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#live-storage-and-wallet-publication-identity-fence-candidate)

<a id="live-only-inventory-search-and-grouped-discovery-candidate"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#live-only-inventory-search-and-grouped-discovery-candidate)

<a id="physical-inventory-live-cell-presentation-candidate"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#physical-inventory-live-cell-presentation-candidate)

<a id="complete-positional-coverage-receipt-candidate"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#complete-positional-coverage-receipt-candidate)

<a id="loose-stock-source-arbitration-candidate"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#loose-stock-source-arbitration-candidate)

<a id="transfer-and-sale-qualification-candidate"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#transfer-and-sale-qualification-candidate)

<a id="durable-complete-storage-extent-protection-candidate"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#durable-complete-storage-extent-protection-candidate)

<a id="retained-quantity-presentation-follow-up-candidate"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#retained-quantity-presentation-follow-up-candidate)

<a id="capability-local-failure-isolation"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#capability-local-failure-isolation)

<a id="private-flat-storage-interface"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#private-flat-storage-interface)

<a id="established-account-versus-gameplay-readiness"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#established-account-versus-gameplay-readiness)

<a id="private-material-storage-admission"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#private-material-storage-admission)

<a id="private-ranger-pet-admission"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#private-ranger-pet-admission)

<a id="private-wallet-admission"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#private-wallet-admission)

<a id="optional-positional-quantity-correction-candidate"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#optional-positional-quantity-correction-candidate)

<a id="pre-release-vault-period-aware-status-projection"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#pre-release-vault-period-aware-status-projection)

<a id="missing-objective-definitions"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#missing-objective-definitions)

<a id="explicit-empty-equipment-receipts"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#explicit-empty-equipment-receipts)

<a id="demand-scoped-inactive-equipment"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#demand-scoped-inactive-equipment)

<a id="d2--equipment-receipt-arbitration-qualified-for-lead-audit"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#d2--equipment-receipt-arbitration-qualified-for-lead-audit)

<a id="d21--compare-visible-equipment-demand-qualified-for-lead-audit"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#d21--compare-visible-equipment-demand-qualified-for-lead-audit)

<a id="d3--inactive-build-consumption-qualified-for-lead-audit"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#d3--inactive-build-consumption-qualified-for-lead-audit)

<a id="d31--semantic-build-conflict-retention-accepted"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#d31--semantic-build-conflict-retention-accepted)

<a id="d22--semantic-equipment-conflict-ownership-qualified-for-lead-audit"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#d22--semantic-equipment-conflict-ownership-qualified-for-lead-audit)

<a id="d7-vault-host-reconciliation-checkpoint"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#d7-vault-host-reconciliation-checkpoint)

<a id="d5--typed-equipped-skin-receipt-foundation"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#d5--typed-equipped-skin-receipt-foundation)

<a id="d71--lead-corrections-response-admission"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#d71--lead-corrections-response-admission)

<a id="d51--canonical-wardrobe-export-correction"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#d51--canonical-wardrobe-export-correction)

<a id="d8--inventory-and-storage-source-checkpoint"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#d8--inventory-and-storage-source-checkpoint)

<a id="d6--build-evidence-and-retrieved-capture-integrity"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#d6--build-evidence-and-retrieved-capture-integrity)

<a id="d81--quantity-correctness-and-contradiction-retention"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#d81--quantity-correctness-and-contradiction-retention)

<a id="d61--retrieved-build-evidence-round-trip"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#d61--retrieved-build-evidence-round-trip)

<a id="package-d-acceptance-baseline-and-d9-opening-2026-12-12"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#package-d-acceptance-baseline-and-d9-opening-2026-12-12)

<a id="d9-02-integrated-appearance-candidate"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#d9-02-integrated-appearance-candidate)

<a id="d91--effective-skin-and-dye-fallback-protection"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#d91--effective-skin-and-dye-fallback-protection)

<a id="d103--exclusive-manual-loading-route-source-checkpoint"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#d103--exclusive-manual-loading-route-source-checkpoint)

<a id="d103--independent-roster-location-and-legacy-retirement-candidate"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#d103--independent-roster-location-and-legacy-retirement-candidate)

<a id="d103--engineering-delivery-and-residual-acquisition-audit"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#d103--engineering-delivery-and-residual-acquisition-audit)

<a id="d1031--roster-location-hover-responsiveness-source-checkpoint"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#d1031--roster-location-hover-responsiveness-source-checkpoint)

<a id="d1041--manifest-independent-abi-admission-checkpoint"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#d1041--manifest-independent-abi-admission-checkpoint)

<a id="staged-abi-15-extended-observations"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#staged-abi-15-extended-observations)

<a id="d133-independent-wizards-vault-abi-16-handoff"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#d133-independent-wizards-vault-abi-16-handoff)

<a id="d1341--shared-host-foundation-source-checkpoint"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#d1341--shared-host-foundation-source-checkpoint)

<a id="d1342--equipment-source-checkpoint-partial"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#d1342--equipment-source-checkpoint-partial)

<a id="d1343--storage-binding-integration"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#d1343--storage-binding-integration)

<a id="d1342--configured-build-projection-checkpoint-partial"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#d1342--configured-build-projection-checkpoint-partial)

<a id="d1344--independent-vault-consumer-source-checkpoint"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#d1344--independent-vault-consumer-source-checkpoint)

<a id="d1342--selected-build-acquisition-and-fallback-checkpoint-partial"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#d1342--selected-build-acquisition-and-fallback-checkpoint-partial)

<a id="d1343--equipment-binding-receipt-checkpoint"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#d1343--equipment-binding-receipt-checkpoint)

<a id="d1342--ranger-configured-membership-checkpoint-partial"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#d1342--ranger-configured-membership-checkpoint-partial)

<a id="d1343--active-physical-equipment-inventory-association"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#d1343--active-physical-equipment-inventory-association)

<a id="d1342--extended-receipt-admission-revision-21-candidate"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#d1342--extended-receipt-admission-revision-21-candidate)

<a id="d1343--engineering-qualification-and-lead-handoff-2026-12-14"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#d1343--engineering-qualification-and-lead-handoff-2026-12-14)

<a id="d1342--configuration-coverage-and-capture-candidate"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#d1342--configuration-coverage-and-capture-candidate)

<a id="d1342--owner-authorized-explicit-empty-stat-selection"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#d1342--owner-authorized-explicit-empty-stat-selection)

<a id="d1342--engineering-qualification-and-lead-handoff-2026-12-14"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#d1342--engineering-qualification-and-lead-handoff-2026-12-14)

<a id="d13421--configuration-evidence-terminology"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#d13421--configuration-evidence-terminology)

<a id="d13-r1-implementation-checkpoints-historical"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#d13-r1-implementation-checkpoints-historical)

<a id="d13-r1b--independent-position-and-progress-contracts"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#d13-r1b--independent-position-and-progress-contracts)

<a id="d13-r4--capture-arbitration-and-current-evidence-continuity"></a>[Evidence](https://github.com/abeachco-git/alter_ego/blob/b677c719f8ff71cd1e901a7f86b214f74e56c871/docs/live-companion-integration.md#d13-r4--capture-arbitration-and-current-evidence-continuity)


<a id="clears--abi-18-offline-qualified-host-1966-gameplay-verification-pending"></a>

## Clears — ABI 1.8 (offline-qualified host #1966; initial owner gameplay confirmation)

The host negotiates the additive achievements interface with explicit incompatibility fallback to earlier reviewed ABI revisions. Only visible Clears demand reads category 88, 475 and 477 at the existing 15-second storage/Vault cadence. Independent positional membership and fields are retained in memory within the account credential and UTC daily/weekly epoch; never persisted into the API cache. Public definitions resolve IDs and encounter labels; they do not validate native progress. Complete zero membership replaces prior membership; unknown positions or fields preserve qualified neighbors. Weekly bit projection requires the published definition extent to match the current public objective list; unsupported geometry stays unverified or uses independently reset-qualified API evidence. Initial owner confirmation and reset transitions are recorded in [live acceptance](live-acceptance.md); the remaining scenarios are not asserted passed. The general achievement browser is unchanged. See [freshness](freshness.md) for precedence, propagation eligibility, and reset contracts.

### Legendary Armory (ABI 1.9)

Account-owned unlock quantities come from the owner-confirmed Probe Armory collection rather than equipped or available instances. The host negotiates ABI 1.9 (bit 26) while preserving earlier interface prefixes. The existing account storage demand lane schedules Armory at the standard 15-second storage cadence when demanded; the existing 10-minute propagation and 20-minute source precedence rules govern API coverage and source selection. The private repository retains separate membership and per-item quantity evidence, and the common inventory publication selects ownership before equipment usage is reconciled. Inventory and Statistics consume this shared ownership source; an unknown quantity remains unknown, a qualified zero replaces an older positive, a partial list does not establish absence, and a complete identified list can retire old membership. The initial empty/unallocated native map is not yet qualified. The host and provider require paired private build acceptance.

### Error diagnostics (copy only)

Alter Ego retains bounded in-memory rings of 24 lifecycle transitions and 64 read failures/recoveries, keyed by host request and gameplay generation. The copied report includes current lease/sample age, in-flight/cooling/waiting/configuration masks and host admission, queue/read duration, and the bounded validated tail (up to 40 current-process records) of the provider's error-only `%LOCALAPPDATA%\\GW2Live\\errors.log` and previous rotation. File access and string formatting occur only for explicit Copy diagnostics. No character/account names, keys, native addresses or captured game data are added. Old ABI-compatible provider DLLs remain supported but cannot explain internal unavailable results; no new polling, provider ABI, capability, admission, or data source changes.
