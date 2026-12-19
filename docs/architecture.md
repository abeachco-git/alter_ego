# Alter Ego architecture

Locate the owning module and current contract before changing code. Read only relevant domain references. Source and tests establish actual behavior; investigate disagreements rather than silently changing accepted contracts. Follow [AGENTS.md](../AGENTS.md). [Previous detailed architecture and qualification evidence](https://github.com/abeachco-git/alter_ego/blob/be7a422c1cc007f72c018905179e8b033ecd667d/docs/architecture.md).

## Independent source authority

InGame and ArenaNetApi qualify independently. The [shared engine](freshness.md) selects equivalent evidence using original timestamps and evaluates polling separately. See the [production acquisition map](d16-acquisition.md). API retains independent retrieval, fallback and supplementation history. Reconcile matching identities without retiring qualified facts. Separate receipt age, durable evidence and derived metadata. Empty, zero, false and explicit null are valid observations; omitted fields are not observations. Reject only evidence-backed structural/identity/lifecycle failures. See [freshness](freshness.md) and the owner directive in AGENTS.md.

## Find the owner

| Task | Reference | Start in source |
| --- | --- | --- |
| Shared controls, menus, layout | [UI helper index](ui-components.md) | UIControls, AddonShared, SharedPresentation |
| Persistence, migration, backup | [Storage](storage.md) | StoragePaths, Database, owning schema/store |
| Public seed, geography | [Public seed](public-seed.md) | PublicSeedImport, PublicSeedValidation, WikiSeed, WikiSeedStartup, PublicSeedRuntime, PublicDatabaseIdentity, tools/anet_seed_refresh.cpp |
| Library, gear, skills, sharing | [Library](library.md) | NativeLibraryStore, NativeLibraryEditing, LibraryDraft, LibraryEditorPresentation |
| Refresh, ArenaNet, Wiki | [Freshness](freshness.md) | RefreshEngine, RefreshPolicy, NativeAccounts, PublicCatalog |
| Collections and completion | [Statistics collections](statistics-collections.md) | PrivateAccountAcquisition, NativeInventoryStore, StatisticsPageRuntime |
| Threads, shutdown, startup | [Runtime lifecycle](runtime-lifecycle.md), [Startup](startup-efficiency.md) | BackgroundWorkers, StartupCoordinator, StartupPreparation, RuntimeFrame, dllmain |
| Roster, identity, Compare, Fast Load | [Character integration](character-integration.md), [Live integration](live-companion-integration.md) | CharacterCoordination, LiveRuntime, LiveLocationDemand, ComparisonRuntime |
| Inventory, skins, Shopping | [Inventory UI](ui-inventory-skins.md) | InventorySource, InventoryView, SkinventoryView, AcquisitionRuntime |
| Tests and delivery | [Regression index](regression-testing.md) | tests/, cmake/RuntimeTests.cmake |

Source names refer to files under src/ unless prefixed. Locate actual callers; reuse canonical helpers.

## Native component boundaries

Windows x64 UCRT AlterEgo DLL uses Nexus ImGui 1.80 context and allocator; preserve ABI. Optional GW2 Live companion requires user approval. Eight database owners, including independent ArenaNet and Wiki Rev 1 layouts.

- `ae_data_core`: portable public schema, SQLite operations, acquisition/projection, chat-link codec, standalone validation. `ae_wiki_data_core`: Wiki schema/layout, parsing, typed merge/query and event DDL. `ae_runtime_data_core`: remaining six schemas, settings/identity, Library, private progress/ownership, Vault season, market, runtime Wiki connection and artwork index.
- Runtime links all three archives; Wiki tooling can omit runtime; ArenaNet seed-only omits Wiki and runtime archives. `ae_sqlite` is transitive static dependency. Host seed orchestration/diagnostics remain host-only, shared by CLI and regression driver. One canonical implementation and connection owner per domain; no runtime UI/Nexus dependency in seed targets.
- dllmain owns Nexus lifecycle, activation, application dispatch/navigation, preference/session coordination, roster integration and native Fast Load. StartupPreparation owns joined preparation; RuntimeFrame paced nonvisual maintenance; ChatBridge callback-copy inboxes and subscriptions; ShortcutHost textures/Quick Access. Close and drain callback gate before destroying state.
- GW2API owns character retrieval, projection and persistence; GW2APIMetadata public definitions/coalesced demand/cache; GW2APILibrary saved projection/transactions. NativeAccounts owns credentials, identity, scope fencing and private retrieval; NativeAccountCredentials is transport adapter only. ArenaNetTransport/HttpClient serve authenticated/public requests. MumbleLink provides identity/specialization, not equipment.

### Header and implementation boundaries

Keep stable value types, declarations and genuine templates in headers; compile concrete implementations in owning targets. ItemDefinitionTypes, SkillFlagEvidence, SkillEditTypes, UIControlTypes, AccountCharacterTypes, InventoryNavigationTypes, CharacterBuildTypes and BuildSourcePage expose narrow contracts. Direct tooltip consumers include TooltipCore.h; TooltipCore.cpp and UIControls.cpp compile for runtime/native presentation tests, not seeds. ItemDefinitionCore owns public formatting. ReferenceObservation/PublicSeedValidation compile in public core; SkillEditCore, ComposableLoadouts, NativeLibraryEditing and NativeInventoryStore in runtime core. Include BuildCompareCore explicitly where required. Preserve genuine JSON/model dependencies and actual compiler/configure classification; do not change representation merely to remove includes.

### Application responsibility boundaries (Architecture Package E)

| Owner | Responsibility |
| --- | --- |
| AchievementRuntime / AchievementView | Catalog, progress, demand and fenced publication / immutable browser and tracker |
| InventorySource / InventoryView / InventoryLocations | Existing NativeAccounts immutable projection / view state / physical locations |
| SkinventoryView / SkinShoppingView / SkinBrowserPresentation | Browser, detail, shopping and cached projections |
| ComparisonRuntime / CompareView | Metadata-dependent comparison / grouped selection and rendering |
| CharacterRosterOrder, CharacterRosterView, CharacterDetailView, CharacterRefreshPicker, CharacterLoadoutRuntime | Ordering, presentation, manual selection and read-only recognition; authoritative retrieval remains with account/runtime |
| LibraryView / LibraryDraft / ComposableView | Loadout browsing and editing / transient parent-child drafts / Component and Equipment Set sessions |
| ComposableCommands / ComposableReadProjection / ComponentPreview | Canonical transactions / revision-qualified graph / synchronous evidence consumers |
| LibraryEditorPresentation, LoadoutGearEditor, LibraryGearPresentation, LibraryCompanionPresentation, ComponentGearEditor, WeaponSkillView | Shared editor controls; preserve separate draft owners |
| FashionUI / FashionLibrary | Appearance editor and canonical persistence |
| LibraryBackupUI / NavigationUI / EditorNavigationRuntime | Backup preview and restore ordering / history and scroll / deferred intent guards |
| Clears / ClearsPublicRuntime / VaultView / CompletionViews / CompletionPresentation | Private rollover/scheduling / public epoch evidence / rendering |
| AcquisitionRuntime / AcquisitionView | Admission, cancellation and snapshot publication / methods and stock |
| SettingsView / AccountSettings / SessionPreferences / AchievementTrackerPreferences | Presentation and existing qualified preference adapters; credentials remain NativeAccounts |
| SharedPresentation / ItemPresentation / InfusionTotalsView | Shared controls, entity actions, coin and infusion rendering |

Borrowed graph references expire on revision change. LibraryHost exposes typed integration, not mutable globals. BuildInterchange and BuildSourceRuntime/BuildSourceProjection own portable interpretation and generation-qualified external results. ComposableNames, ComposableInterchange and ComposableSkillCompatibility remain with graph validation. Keep cohesive transaction, credential, rollover and lifecycle owners; no mechanical decomposition. [Package E evidence](package-e-modularization.md).

## Runtime and integration

ItemStartupProjection and ReferenceStartupProjection use typed immutable records from canonical ItemMetadataCache, ReferenceMetadataCache and SkinDataCache readers. Preserve ordered children, presence, timestamps and qualification; stage owned results outside publication locks, discard failed/cancelled staging, retain existing aliases and unrelated entries. Professions, Skinventory catalog and PublicCatalog remain distinct consumers. See [startup contracts](startup-efficiency.md).

## Development safety and ownership

Preserve original Pie or Cake v2, GW2 links, Snow Crows/MetaBattle imports, portable round-trips, exact component identity and independent Compare semantics. Obsolete experimental formats unsupported. [AE2 interchange](shared-build-spec.md) is separate from native model; reference implementation lib/alter-ego-build/.

Nexus Events_Raise and font registration may synchronously re-enter; release mutexes before calls and accept rebuilt atlas pointers. No cross-owner synchronous waits inside repository transactions, HTTP/host callbacks under storage locks, or ordinary render SQL/filesystem I/O. Fence asynchronous publication by account/character/generation; unsubscribe, stop and join before unloading. Reuse refresh owners, deduplication and snapshots; drawing/filtering must not initiate requests, while approved explicit/scheduled/lazy demand remains. Preserve qualified partial facts and prior valid evidence; stable IDs, not labels. Diagnostics must not expose credentials/private data.

## Presentation and resources

Shared weapon eligibility requires owned verified two-handed evidence; linked/non-owned weapon fields cannot block independent Sigils/Infusions. Exact/flexible infusion capture/paste/fill preserves positions; automatic fill requires verified capacity, rejects excess rather than normalizing. Derived weapon skills are read-only references, not active-bar observations or Skills ownership. Profession-neutral components do not infer profession.

ThemeGuard restores Nexus style; window transparency is local Settings preference, not global alpha. Use UI::BeginWindow/BeginChild; preserve opaque editors, popups, modals and tooltips. Windows standalone TTF/OTF registration only, validated OS paths/scope; face 3 Windows, retired faces 1/2 default. No bundled/downloaded fonts or old custom directory. Cancel never persists edits.

Fixed icons embedded offline with provenance/hash checks. Dynamic artwork identity is logical ID plus exact validated URL SHA-256, including disk/texture/work/retry keys. Separate skin namespace; no ambiguous legacy skin adoption. Local qualification isolated from paced network worker; bounded host-ready queues, no callbacks/SQL under render lock. Known URLs never use other/unqualified bytes; offline no-URL uses last successful pointer or permitted legacy, unique qualified recovery only. Fixed resources win; old failures/downloads cannot suppress or replace newer versions. ArtworkIndex/cache independent of public reference; no eager sweep or removed banner restoration. Achievement definitions directly from ArenaNet; legacy waypoint dataset retired.

## Release precautions

Explicit authorization for main merge/release. Validate migration, restart, component editing, Compare, imports, Fashion, ZIP restore and in-game behavior; CI is not owner acceptance.

### Selected-skin acquisition discovery (Package A)

AcquisitionQuery reads selected exact identities, default skins, deterministic unlocks via CommerceMapping::VisitUnlockSkins, recipes and typed rewards. No name joins, objective-as-reward, listing inference or missing-data-as-no-route. Full recipe coverage differs from Standard. ReadCached only explicit/background owner demand.

### Selected acquisition and progress assistance (Package D)

AcquisitionGraph uses OR alternatives/AND requirements, typed numeric/Wiki identities, stable paths, per-path cycles, bounded lookups/nodes and four-relationship default; explicit expansion capped. AcquisitionSources projects canonical Wiki relationships. Resolve uncertain container components only with independent matching canonical rows. Collection membership/direct skin association informational; missing quantities, historical/conditional/choice evidence not guarantees. No new transport/store/planner.

### Shopping purchase projection

ShoppingAcquisitionCore, QualifiedVendorOffers, ReadAssociatedSkins and AssociatedSkins reuse canonical relationship and exact item/skin mapping; background batched projection, no per-skin graph or steady-render full iteration. PurchaseEvaluation uses one authenticated InventorySource snapshot and shared resource progress. Verified stock first; comparable current usable gold-only whole cost wins, TP wins ties. Mixed/stale/historical/restriction-unknown offers visible without invented price. Unmapped costs cannot prove stock or complete cost. Strictly local Wiki on every Shopping action including manual refresh; account/TP refresh independent.

[Dashboard grid geometry](dashboard-grid.md). See domain references for detailed current contracts.

### Build and seed compiler boundaries

The Windows root `CMakeLists.txt` enters `cmake/RuntimeTargets.cmake`; register new DLL translation units there. Native `tests/CMakeLists.txt` dispatches to `cmake/SeedTargets.cmake` and/or `cmake/RuntimeTests.cmake`. Only `DataCore.cmake` and `SQLite.cmake` are common; private owners remain in `RuntimeDataCore.cmake`. CI qualifies only these explicitly isolated opposite-consumer build definitions via CMake's actual file-API configure inputs and compiler closures in both revisions. Unknown/common build inputs remain conservative. No change to schema, ownership, runtime behavior or seed publication.

Portable public acquisition uses `RefreshPrimitives.h`, `PublicItemFields.h` and `ItemDefinitionCore.h` for shared timing, source IDs/flags and definition-only formatting. Runtime `RefreshPolicy.h`, `RefreshEngine.h`, `NativeInventoryCore.h`, `PrivateObservationCore.h`, `TooltipCore.h`, `SkinSearchCore.h`, `ApiActivity.h` and `BackgroundWorkers.h` must remain outside the actual offline and HTTP-enabled seed compiler closures; equipped upgrade compaction/grouping and private account demand must not trigger seed compilation. Canonical shared behavior remains in the narrow primitives; no duplicated policy or schema.
