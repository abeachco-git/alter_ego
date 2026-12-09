# Architecture Package E — modularization and dependency reduction

## Approved scope and baseline

Owner-authorized 2026-12-09; branch `experiment/composable-loadouts`; independently pinned starting HEAD `91c971c613e8b7601e2260820bd02178b742cad8`, tree `86fdba5b2b99eadd70f0307dfff7415c32637134`. Distinct from the completed production-seed Package E. Preserve accepted A–D, startup, storage, freshness, acquisition and presentation behavior. No schema, feature, external dependency, new network destination, live acquisition, seed publication or main integration. Meaningful responsibility boundaries, narrow interfaces, independently compiled implementation, no new global aggregation, no arbitrary file-size targets.

Source inventory: complete tree contains 76 top-level src implementation files; independent lead reported 292 headers. First-party candidates ranked below by retrieved source line count (split on newline, including final empty line); direct include counts measured on pinned source. Tree size ranking was also inspected to identify other large candidates. Full header fan-out/build measurements remain outstanding.

| Implementation | Lines | Direct includes |
|---|---:|---:|
| dllmain.cpp | 6735 | 135 |
| LibraryView.cpp | 4792 | 114 |
| ComposableView.cpp | 3899 | 113 |
| Clears.cpp | 3547 | 56 |
| LibraryEditorPresentation.cpp | 2717 | 112 |
| ComposableLoadouts.cpp | 2260 | 2 |
| NativeAccounts.cpp | 2073 | 44 |
| GW2API.cpp | 1657 | 48 |
| GW2APILibrary.cpp | 1427 | 22 |
| InventoryView.cpp | 1288 | 30 |
| AchievementRuntime.cpp | 1231 | 16 |
| AcquisitionRuntime.cpp | 1181 | 23 |

| Header | Lines | Direct includes |
|---|---:|---:|
| UIControls.h | 692 | 15 |
| DashboardGridImGui.h | 660 | 7 |
| LibraryBackup.h | 605 | 20 |
| GW2API.h | 596 | 21 |
| SkillEditCore.h | 552 | 14 |
| CharacterActivity.h | 532 | 6 |
| NativeLibraryCodec.h | 504 | 2 |
| RefreshStatusCore.h | 499 | 10 |
| ComposableLoadouts.h | 496 | 20 |
| PrivateObservations.h | 489 | 12 |
| SourceRefreshCore.h | 486 | 8 |
| NativeInventoryCore.h | 449 | 18 |
| DashboardGridCore.h | 390 | 7 |

Large files not automatic targets: GW2API transport/library/metadata, achievement runtime/view, WikiImage, CharacterDetailView, WikiReferenceStore, SkillEditCore and PublicSeedImport; retain unless a concrete local opportunity is identified.

## First implementation checkpoint (source candidate, not CI acceptance)

- E1.2: move the existing GW2 style and style stack to the compiled SharedPresentation owner; narrow AddonTheme.h declares only build and scope guard. Existing call order, exact style assignments and host restoration unchanged.
- E1.1: move character avatar rendering, portrait discovery/cache and explicit invalidation into existing CharacterDetailView; keep same texture IDs, bounded image handling, storage stem, fallback, and invalidation on selection/backup restore. No new cache or runtime state exposure.
- E2.1 (independent extraction done early): move AE2 version 2/3 conversion, profession-code mapping and metadata-dependent build-link decode verbatim except linkage into separately compiled BuildInterchange.cpp. Narrow BuildInterchange.h, retained LibraryView namespace and transitive declaration compatibility; existing metadata and ChatLink owners remain authoritative. No change to wire formats, error strings or validation order. Relay and remaining import workflow not moved yet.
- BuildInterchange.cpp added to Windows runtime SOURCES only; no seed or portable Data Core target change.

Source counts after first extraction (not performance claims):
- src/dllmain.cpp: 6735 → 6480 lines
- src/LibraryView.cpp: 4792 → 4261 lines
- src/SharedPresentation.cpp: 210 → 348 lines
- src/CharacterDetailView.cpp: 1058 → 1190 lines
- src/BuildInterchange.cpp: 0 → 543 lines

## Outstanding implementation checklist

- [ ] E1.1 roster sorting/order, drag/drop, search/filter, header metadata/actions, loadout selection, refresh actions, age/playtime, render-owned state; reuse CharacterCoordination/CharacterDetailView.
- [ ] E1.2 Statistics dashboard and layout persistence, achievements, feature-specific refresh/status, character activity/login history and context actions. Theme extraction candidate above.
- [ ] E1.3 chat/Pie incoming events, notification, explicit actions, preview, inbox; preserve synchronous callback/lifetime.
- [ ] E1.4 preference/session coordination and qualified restoration.
- [ ] E1.5 navigation: existing typed intents and dirty guards.
- [ ] E1.6 startup preparation/activation: preserve progressive readiness, worker admission/join and fallback.
- [ ] E1.7 nonvisual frame and main window: preserve all ordering and hidden-window work.
- [ ] E1.8 shortcut resources and direct includes; audit generator/verifier contracts before relocation.
- [ ] E2.1 remaining relay/import/export workflow and shared input coordination; no retired functionality.
- [ ] E2.2 external build-source generation, refresh, results and cancellation.
- [ ] E2.3 loadout gear editor; existing draft/socket helpers only.
- [ ] E2.4 composable collection, component/equipment-set editor and deferred commands; retain atomic lifecycle.
- [ ] E2.5 skill/gear/companion presentation, narrow dependency ownership.
- [ ] E3 Vault/Clears acquisition, presentation, cache, rollover and scheduling boundaries; preserve reset policy and independent demand.
- [ ] E4.1 acquisition runtime/view; immutable qualification, stock, TP tie policy, cancellation.
- [ ] E4.2 account Settings form; keep credentials/secret ownership private.
- [ ] E4.3 Inventory filter/projection/list/group/detail boundaries; retain D2 ownership and exact slots.
- [ ] E4.4 Skinventory Shopping; preserve classifications, estimates, filters and cached projections.
- [ ] E5.1 concrete header implementations; evaluate all ranked headers and relevant target/test consumers.
- [ ] E5.2 dependency exposure; direct includes, complete-type correctness, no migration for its own sake.
- [ ] E5.3 composable domain validation, skill compatibility, naming, interchange and atomic mutations.
- [ ] E5.4 other demonstrated candidates only.
- [ ] Integrated self-review: no duplicates, hidden state exposure, superseded code or changed behavior; record retained cohesive modules.
- [ ] Measure include/dependency fan-out, incremental and clean builds and binary size when practical; no unmeasured performance claims.
- [ ] Exact-commit Windows runtime/regression/sanitizer/SQLite/identity/distribution and companion seed/dependency workflows, independent DLL retrieval, checksum/identity/notices, working download link; live owner acceptance separate.
- [ ] Final docs/ownership map, status, report and independent lead audit before closure.

Source dispositions and outstanding work are reconciled below in the checkpoint 46 review. The original checkboxes remain open pending integrated qualification and independent lead acceptance; source-addressed does not imply delivery. No publication or main changes.

## Second source checkpoint — Statistics and character activity ownership

- CharacterActivityRuntime.cpp owns the existing persistence validity/status, serialized save/retry, legacy and portable login migration, and read-only login projection. Tracker and durable/private owners remain unchanged. No new worker; original 30-second throttle, mutex scope, snapshot/commit/dirty-revision behavior and startup/unload calls retained. The existing roster owner marks its sort dirty only when SyncLoginHistory reports a changed revision.
- CharacterCoordination now owns stateless character footer inspection and due-address qualification shared by Characters, Compare, Statistics and active-shortcut demand. The existing specialization refresh preference is passed explicitly. No new refresh policies or request ownership.
- StatisticsPageRuntime.cpp owns the full Statistics visit state, preparation, live footer sampling, exact receipt handling and mosaic preference persistence. It borrows the existing roster notice only for the synchronous render call and the existing roster context action remains a function pointer; no state is duplicated. Shutdown/leave/reset and settings save/load ordering are preserved. dllmain retains navigation visits and unrelated completion/Inventory reset calls.
- Windows runtime SOURCES includes the two new compiled modules. Removed direct StatisticsView, StatisticsMosaicSettings and CharacterActivityStore includes from dllmain; explicit CharacterCalendar and CharacterActivity dependencies retained.

- src/dllmain.cpp: 6480 → 5917 lines
- src/CharacterCoordination.cpp: 122 → 195 lines
- src/CharacterActivityRuntime.cpp: 0 → 142 lines
- src/StatisticsPageRuntime.cpp: 0 → 408 lines
 
Qualification: source candidate only; exact-commit CI and binary inspection pending. First checkpoint Windows #1499 and companion workflows admitted. Remaining checklist still open: E1.2 activity persistence, Statistics runtime and shared character freshness portions addressed at source level, but remaining E1 feature and runtime boundaries still require implementation.

## Third source checkpoint — weapon skill reference presentation

- WeaponSkillView.cpp owns the complete existing weapon-reference rendering section, including attunement and hammer choices, reference evidence, candidate inspection, preview cycles and supplementary references. Existing public definition demand and immutable reference resolution are unchanged. No new state owner; the same ImGui IDs and storage are retained. Shared skill-icon drawing remains in its existing owner through the narrow internal LibrarySkillIcon.h declaration; no duplicated icon logic.
- Removed the weapon reference runtime/presentation includes from LibraryEditorPresentation.cpp. Both compiled sources are in the existing Windows runtime target.
- LibraryEditorPresentation.cpp: 2717 → 2415 lines; WeaponSkillView.cpp: 318 lines.
- First checkpoint: all four exact-commit workflows successful (Windows #1499, run 48380359081). Second checkpoint: Windows #1500, run 48381388736, and three companion workflows admitted. Third checkpoint source candidate pending qualification. Remaining E1–E5 ledger stays open.

## Fourth source checkpoint — acquisition presentation

- AcquisitionView.cpp owns recursive graph rendering, source grouping/disclosures, exact vendor/location actions, shared resource cost/availability rows and Shopping purchase tooltip rendering. No new account/store/request authority. The recursive renderer borrows only the existing expansion, qualified readiness and synchronous stock/achievement inspectors; it cannot mutate the worker or snapshot state. The same expansion and qualification calls are retained. AcquisitionRuntime retains snapshot, request admission, worker, policy, stock and achievement evidence ownership; its Panel entry remains the orchestration boundary. Remaining panel body presentation and Shopping view are separately reviewable follow-up work.
- AcquisitionRuntime.cpp: 1181 → 926; AcquisitionView.cpp: 287 lines. Windows runtime target includes both. Exact-commit compilation pending.

## Fifth source checkpoint — Vault presentation and shared completion geometry

- VaultView.cpp owns complete per-period objective presentation and assistance. Existing preference values and layout are borrowed synchronously; the existing section heading action remains responsible for preference mutation/persistence. All objective IDs, row geometry, progress/claim logic and assistance actions preserved.
- CompletionPresentation.cpp owns the existing single shared bounded text cache, UTC day header and anchored results child. The same reset entry point and call sites remain, no duplicate cache. Clears.cpp retains account, reset, refresh, persistence and scheduling authority, including the shared completion lock. No runtime policy changes.
- Clears.cpp: 3547 → 3270 lines; VaultView.cpp 263, CompletionPresentation.cpp 41. Both are compiled runtime sources. Remaining independent Vault/Clears runtime decomposition and Clears visual sections remain open.

## Sixth source checkpoint — backup implementation boundary

- Move all 22 existing non-template backup implementation bodies to LibraryBackup.cpp in the canonical runtime-only Data Core. The backup interface retains the same value types, function signatures and group masks; ZIP parsing, platform paths, migration, preference and store dependencies are private to its implementation. Native regression consumers include the actual dependencies they use. No algorithm, validation, rollback or durable ownership change; no seed target changes.
- LibraryBackup.h: 605 → 59 lines, LibraryBackup.cpp: 586 lines. Both native regression and Windows runtime use the existing runtime Data Core target. Qualification pending.
- Exact-commit workflows for #1499, #1500 and #1501 all passed. #1502 and #1503 Windows builds in progress with companion seed/dependency verification successful. All remaining E1–E5 checklist items stay open until explicitly resolved and qualified.

## Sixth checkpoint qualification correction

Windows #1503 and all companion workflows passed. #1504 failed native regression compilation because the backup regression used CharacterPreferenceStore and NativeLibraryEditing declarations through the former implementation header. Add direct includes to the regression consumer; do not restore transitive implementation dependencies. No production behavior change. Requalification required.

## Seventh checkpoint — character order and sort preference ownership

- CharacterRosterOrder.cpp owns the original immutable roster index projection, shared bounded order memo, sort preference qualification and custom rank persistence. The application owns selected character identity, drag geometry and navigation; its roster consumer reads the const display order and delegates custom reorder. Existing CharacterCoordination identity qualification and account order remain authoritative; SaveConfig uses the existing preference writer. No new cache, ordering policy, or disk format.
- dllmain.cpp: 5917 → 5765 lines. The shared ordering functions retain their existing signatures. Candidate pending native and Windows qualification.

## Eighth checkpoint — chat / Pie bridge ownership (E1.3)

- Move the existing Events: Chat payload types, bounded callback-copy inbox, Pie handshake/import/preview actions, render-owned notification and position state, and explicit import toast into ChatBridge.cpp. Existing external event names, payload bounds, callback gate leases, startup admission, subscription/announcement/unsubscription order, palette demand, UI IDs and import behavior retained. The application retains the detection preference and unrelated keybind toggles; the bridge publishes atomic callback admission and consumes the supplied render preference and current character. Explicit Pie import remains user-confirmed and takes precedence over automatic notification. Inbox discard remains after gate drain. No new event or callback ownership policy.
- dllmain.cpp: 5765 → 5183 lines. Candidate pending qualification.

## Ninth checkpoint — component naming domain (E5.3)

- Component name origin serialization, deterministic content-derived names, collision detection, automatic name generation, pending metadata repairs, and edited automatic name refresh now have their own compiled implementation in ComposableNames.cpp, within the existing runtime-only Data Core target. Existing declarations, lookup contracts, component identity, validation and transaction call sites are unchanged. No duplicated naming logic or new mutable state.
- ComposableLoadouts.cpp: 2260 → 1945 lines. Qualification pending.

## Tenth checkpoint — external build source worker ownership (E2.2)

- BuildSourceRuntime.cpp owns provider URL normalization, worker launch, provider parse, interruption publication, mutex-protected result handoff and main-thread request/retired-import busy state. The existing background worker group remains authoritative; the Library editor retains exact generation/payload submission, modal fence, original revision checks, source projection, metadata demand and commit/staged-edit behavior. The same request headers, supported URLs, parser selection, error messages and worker cancellation callback remain. No new requests, parser, or destination.
- LibraryView.cpp: 4261 → 4212 lines. Candidate pending qualification; source projection and narrow portable provider payload dependencies remain reviewable separately.

## Seventh checkpoint qualification correction

#1505 passed all four exact-commit workflows, qualifying the backup dependency correction. #1506 failed Windows DLL compilation because DecodeRanks is declared in CharacterOrderStore.h, not CharacterOrderCore.h. Add the direct declaration dependency in CharacterRosterOrder.cpp. No runtime change; later checkpoints inherit this correction and require integrated requalification.

## Eleventh checkpoint — composable interchange (E5.3)

- #1510 passed all four exact-commit workflows, including the preceding roster include correction and external source worker extraction.
- ComposableInterchange.cpp owns the existing legacy flatten/reconstruct paths, graph JSON encoding and decoding, portable payload qualification and component/Loadout import/export. Existing graph validation, ownership and Transaction entry points remain authoritative. Functions and defaults are unchanged; no file format, schema or validation behavior change.
- ComposableLoadouts.cpp: 1945 → 1429 lines. Interchange is part of the same runtime-only Data Core. Exact-commit qualification pending.

## Twelfth checkpoint — composable skill and capture compatibility (E5.3)

- Move skill profession and specialization evidence/repair, ordinary and Revenant compatibility, staged reference qualification, companion capture merge, and capture-context qualification/preservation into ComposableSkillCompatibility.cpp. Existing public contract and transaction callers retain the same order and exact logic; the canonical graph validation, graph mutation and split/reuse mechanisms remain in ComposableLoadouts.cpp. No new ownership evidence, acceptance rules or state.
- ComposableLoadouts.cpp: 1429 → 684 lines. Exact-commit qualification pending.

## Thirteenth checkpoint — selected Inventory locations (E4.3)

- InventoryLocations.cpp owns the entire selected-item location tree, shared item context actions, per-character/bag/slot geometry, common binding and per-row retained warnings, sockets/stat metadata demand and guild stock presentation. It borrows the existing read model and selected-item projection synchronously; no additional cache, row scan for grouping, storage access or freshness state. InventoryView retains selection, list/physical/group projections, market and acquisition panels. Exact locations, D2 grouping, IDs, warnings, account qualification and action logic remain unchanged.
- InventoryView.cpp: 1288 → 1040 lines. Exact-commit qualification pending.

Source self-review: remove a repeated default argument from the new ItemMenu definition; defaults belong in its declaration only. No behavior change.

## Fourteenth checkpoint — account settings form (E4.2)

- AccountSettings.cpp owns the existing password-entry form, edit/discard guards, permission descriptions, unlink confirmation and status presentation. NativeAccounts retains secret construction and wiping at submission, credential validation, durable transaction and compensation, worker admission, busy state and synchronized status. A private synchronous link callback consumes the current typed buffer; no stored credential getter or mutable account state is introduced. Existing form IDs, password flag, buffer sizes, input erasure, permission list, confirmation and status order unchanged. Remove the shell-only dependency from the account owner.
- NativeAccounts.cpp: 2073 → 2023 lines. Exact-commit qualification pending.

## Fifteenth checkpoint — Skinventory Shopping and common Browser presentation (E4.4)

- SkinShoppingView.cpp owns the existing full Shopping filter/representative projection, resource coverage, price demand, sort state, bounded alternative presentation and aggregate totals. SkinBrowserPresentation.cpp owns the existing single shared skin catalogue/ownership/facet snapshot, filter controls and exact skin context actions. No duplicate caches, additional request or changed ranking/classification. Existing view state and navigation callbacks are borrowed synchronously; the owner of cross-thread dirty publication remains unchanged.
- SkinventoryView.cpp: 1085 → 524 lines. Shopping and Browser retain identical visit/refresh order, filters, quote/stock qualification, TP tie policy and estimate handling. Exact-commit qualification pending.

## Sixteenth checkpoint — shortcut host ownership and artwork (E1.8)

- ShortcutHost.cpp owns the existing embedded normal/hover/alert/Inventory textures and Quick Access transition state. All six texture loads, IDs, exact PNG arrays, visibility transitions and shutdown removal order preserved. Original normal/hover byte literals copied exactly, not regenerated; existing alert and Inventory artwork headers retained. gen_ae_icon.py emits arrays to stdout rather than targeting dllmain; the separate fixed icon generator/verifier operates on named PE resources and is unaffected. No acquisition or asset publication.
- dllmain.cpp: 5183 → 4837 lines. The coordinator continues to own preference, activation, host callback and drain ordering. Exact-commit qualification and linked-artwork byte verification pending.

## Seventeenth checkpoint — Loadout gear editor (E2.3)

- LoadoutGearEditor.cpp owns slot opening, nested equipment draft interaction, clipboard and bulk operations, exact equipment and socket controls, Loadout gear panel and the shared slot/card rendering used by components. The same LibraryRuntime draft and shared GearEdit/LibraryEditorPresentation helpers remain authoritative. Parent revision and dirty guards, apply/discard, selected slots, ImGui IDs, context actions and fallback presentation retained. No new draft, clipboard or persistence state.
- LibraryView.cpp: 4212 → 3346 lines. Exact-commit qualification pending.

## Qualification reconciliation through #1515

- #1510 verified independently: archive artifact 16326991875, SHA-256 `67f161c901a31ba643908a019ad7f6c79de3e730fb9e01297f832151caa62c6c`, 6,502,683 bytes; DLL `fc18c93d29aa8534b3c715772b468251a16e2fa90c0d017ad6f5d4ae83e5af4a`, 9,849,856 bytes, x64 UCRT, GetAddonDef, embedded exact run/commit/version and notices verified.
- #1511/#1512/#1514/#1515 all four workflows passed. #1513 duplicate default argument was corrected by #1514. #1516 failed Windows compilation because the extracted shared skin context menu uses declarations in ItemPresentation.h; add the direct include, not a broad header bundle. Integrated requalification pending.

### Checkpoint 18 — character roster presentation

- `CharacterRosterView.cpp/.h`: roster search projection, account headers, row rendering, drag gesture, row context actions, and header metadata. Selection/reset/navigation and live recognition evidence are supplied by narrow synchronous callbacks. Search buffer remains session-owned; ordering remains with CharacterRosterOrder. Existing active-build resolution distinctions, row/popup IDs and context action order are preserved.
- `dllmain.cpp`: 4836 → 4197 lines; new roster view 687 lines. Exact-commit qualification pending.

#1520 companion workflows passed; Windows compilation rejected a redundant namespace close in the roster extraction. Remove that brace, retaining all rendering logic. Requalification pending.

## Checkpoint 19 — editor navigation admission and deferred intent ownership (E1.5)

- EditorNavigationRuntime owns pending typed navigation and pending editor switch, admission, popup/text-input blocking, revalidation and child-only/parent discard confirmation. The application retains exact per-page intent availability/application, history capture/restore and early-domain replay. Existing no-op guard precedes admission; callback order, deferred target identity, reentrant switch behavior and popup IDs remain unchanged. No new mutable global exposure. Qualification pending.

## Checkpoint 20 — Clears public acquisition authority (E3)

- ClearsPublicRuntime owns the existing public epoch cache, exact category route verification, shared ID claims, definition acquisition and raid rotation anchor. Private account progress, retry and rollover state remain under the existing Clears owner lock; previous-day qualified public fingerprints enter through one narrow operation. Existing acquisition order, timestamps, route URLs, cancellation checkpoints, grace and proof checks unchanged; no new public cache, lock order or network permission. Clears.cpp 3270 → 3129 lines. Exact-commit qualification pending.

## Checkpoint 21 — startup public preparation and optional domain scheduling (E1.6)

- StartupPreparation owns public ArenaNet preparation, optional-domain work and priority selection, Wiki fallback publication, artwork isolation, and shared repository/startup timing emission. The same joined worker calls it at the original points with the existing coordinator, immutable preference values and synchronous achievement restoration callback. Private reservation/restoration, shell/core publication, host activation, settings qualification and cancellation order remain with the application. No new worker, publication fence, request or readiness state. dllmain.cpp 4168 → 4058 lines. Exact-commit qualification pending.

## Checkpoint 22 — composable deferred command transaction dispatch (E2.4)

- ComposableCommands owns the existing typed command payload and synchronous dispatch to the authoritative GW2API transaction operations. ComposableView retains the sole pending command, generation/revision fence, originating draft flags, save result handling and post-commit navigation. Existing set selection out parameter and component-ID result retained. No new queue, worker, state exposure or bypass of atomic domain validation. Qualification pending.

## Checkpoint 23 — composable revision-scoped read projection (E2.4)

- ComposableReadProjection owns the existing cached JSON, parsed native graph, usage/effective Loadout indexes, skill owner evidence and revision counter, with read-only qualified accessors. The editor session no longer owns any of these fields. Exact snapshot refresh triggers, parsing, invalidation, index construction, and all consumer checks retained. No second graph or revision, no writable accessor. Qualification pending.
- #1521/#1522 passed all four exact-commit workflows. #1522 independent archive verification: artifact 16329159251, archive 6,543,892 bytes SHA-256 24f282fc4e500a13e6becff4236877f2599f158d7b522818f85a6193619e33ae; DLL 9,911,808 bytes SHA-256 05fd2aaf732686700df6977b64c041333747e2243540cf8ef0e0a8c6bf181741, PE32+ x64, UCRT, GetAddonDef, exact version/run/commit and notices.

## Checkpoint 24 — per-feature session codecs (E1.4)

- SessionPreferences owns Library browse, Compare and Skinventory session encoding and qualified decoding, including old preference migrations, bounded expansion keys and selection evidence. Existing owner references passed explicitly; the main application retains durable SaveRestored/RestoreDocument gates, account/character/page routing and early Library session restoration. No additional preferences or format changes; existing field ordering and default/error behavior retained. #1523 and #1525 Windows and all companion workflows passed; #1524 shadowed optional-stage helper corrected in #1525. New checkpoint qualification pending.

## Checkpoint 25 — achievement tracker preferences (E1.2/E1.4)

- AchievementTrackerPreferences owns pin and popout preference serialization/restoration, borrowing the existing achievement coordinator and view synchronously. The same progress mutex, durable group, qualified-save gate, legacy show-remaining fallback, detail filter validation and scroll restoration remain. No additional preference cache, new worker or lock exposure to other consumers. Main retains startup and restore-state ownership. Qualification pending.

## Checkpoint 26 — nonvisual frame maintenance and demand retirement (E1.7)

- RuntimeFrame owns the existing paced public batch, icon maintenance, account normalization, active-character and chat callback sequence, achievement persistence, completion account sync, ownership selection and timeout observation. Existing application observation and persistence callbacks are synchronous; current-character reference remains live across observation. Per-frame RAII scopes retire page, Acquisition, Achievement and Vault demand on every early return in the original reverse order. Host callback lease, startup admission, UI toggle processing, visual/theme scopes, dialogs and window remain in the application. No scheduling or cadence change. Qualification pending.

- Component gear projection and read-only/editable cards now share `ComponentGearPresentation`; item/stat demand, exact entity actions, infusion projection, and gear identity card IDs retain existing behavior. No editor draft or selection state is owned by this module.

- Windows #1530/#1531 identified a remaining Settings callback to the relocated public catalog tick; Settings now calls the same RuntimeFrame paced admission owner with the existing startup coordinator. Offline tests passed 50/50 on both failed compile checkpoints. Requalification required.

## Checkpoint 27 — component gear child editor and infusion mode ownership (E2.3/E2.4)

- ComponentGearEditor owns existing child slot draft, field/catalog selection, exact candidate inputs and unsaved infusion mode alternatives. The parent supplies only its current JSON and synchronous edit identity; it retains dirty/close/save admission and transaction ownership. Existing slot apply/discard behavior, resets (including intentionally retained picker inputs), popup IDs and clipboard compatibility retained. Generic advanced fields shared through ComponentGearPresentation; no duplicate draft, request or persistence path. ComposableView.cpp 3562 → 2732 lines; ComponentGearEditor.cpp 848. Qualification pending.

## Checkpoint 28 — completion rendering and qualified view preferences (E3)

- CompletionViews owns all Clears section/forecast/chip rendering, the Vault period composition, shared layout/collapse controls and existing restore-qualified UI preferences. Clears retains private account/cache synchronization, worker admission, rollover, exact snapshots and scroll-child admission; view functions borrow immutable copies only. Existing public layout/toggle API linkage, scroll IDs and verification epochs preserved. Shared fractal display-name projection moved to existing ClearsPublicRuntime so cache fingerprint preparation and views still use identical canonical Wiki rotation scope. Clears.cpp 3129 → 1709 lines. Qualification pending.

## Checkpoint 29 — relational Library codec implementation (E5.1)

- NativeLibraryCodec.cpp owns concrete SQL field tables, binding, payload, Loadout and Fashion encoding/decoding in the existing runtime Data Core. NativeLibraryCodec.h exposes only repository-required operations, forward-declared domain/database types and the small key/value interface. The shared metadata select expression is supplied by the same field table, not a duplicated SQL column list. Exact SQL, exception behavior, transactions and serialization retained. Header 504 → 31 lines. Qualification pending.

- #1533 passed all four exact-commit workflows and independent archive verification: artifact 16332950736, archive 6,609,453 bytes SHA-256 426abc1c52e5c8b02fc81f3bff1a8c728fad0ccc166f84dd1f306a62e3855650; DLL 10,018,304 bytes SHA-256 2efd5927e9db461b1af5f58d7eb3e1c8302190cfa11042fd05e3591e9a2d0061; PE32+ x64, UCRT, GetAddonDef, exact embedded run/commit/version and notices verified.

## Checkpoint 30 — compiled private observation adapter (E5.1)

- PrivateObservations.cpp owns concrete account/character/guild JSON projection, evidence validation, snapshot read/write and structured observation transactions. Header retains value types, collection policy constants, existing public functions and generic optional SQL binding used by NativeInventoryStore. Local projection/capture templates move with implementation. NativeInventoryStore directly declares its account cache/identity dependencies; storage, identity admission, monotonic observation fences and all SQL unchanged. Header 489 → 113 lines. Qualification pending.

## Checkpoint 31 — compiled character activity tracker (E5.1)

- CharacterActivity.cpp owns existing nontrivial tracker transitions, binding fencing, freshness and ticket decisions, portable login codecs, synchronized wrapper operations and singleton state/mutex accessors. Small value operations and simple accessors remain inline. BackgroundWorkers dependency is implementation-only; cancellation destructor and existing singleton identity preserved. No activity, refresh, schema or timing changes. Header 532 → 158 lines. Runtime Data Core only. Qualification pending.

- #1534, #1535 and #1536 passed all four exact-commit workflows. #1537 exposed PrivateAccountAcquisition's indirect ClearsReset dependency during native compilation; corrected with its owning header, not by broadening PrivateObservations.h. #1538 and the correction require qualification.

## Checkpoint 32 — stale direct include removal (E5.2)

- Remove old broad editor/presentation/retrieval includes after extraction; retain owning interfaces and add explicit WikiRotationCore dependency in Clears. Direct counts (not transitive closure): src/ComposableView.cpp: 117 → 73; src/LibraryEditorPresentation.cpp: 111 → 67; src/LibraryView.cpp: 115 → 80; src/Clears.cpp: 57 → 44. Qualification pending.
- #1536 independently verified artifact 16331651996: ZIP SHA-256 fe5b4473528902d3116b0a9242765ca91877433703160eee482e2cfbfbdb9996, DLL SHA-256 a13d0f73ce8bbee4cb5c53ec7c605b5b3360ec78822494f41122047fd215c186 (10,080,256 bytes); exact commit, run, version, x64 PE, UCRT, GetAddonDef, notices and archive integrity confirmed.

## Checkpoint 33 — compiled dashboard ImGui editor (E5.1)

- Move 22 concrete Editor operations (grid construction, measurement sampling, policy reconciliation, handle/preview rendering, drag settlement, commit/cancel and lifecycle) into DashboardGridImGui.cpp. Preserve templated Frame and small inline geometry helpers to avoid callback allocation/type erasure and maintain exactly one body submission. No layout authority or state change. Runtime and presentation test targets compile the same implementation; header 660 → 331 lines. Qualification pending.

## Checkpoint 34 — concrete shared UI controls (E5.1/E5.2)

- Move concrete row badge geometry, child setup, alignment, preview/menu/navigation helpers and tab group layout lifecycle into existing UIControls.cpp. Generic search and entity context helpers delegate their native internal operations to compiled helpers, retaining caller-owned callbacks and scope. Internal include retained for this checkpoint until its actual consumers are audited. Header 692 → 627 lines. Qualification pending.

## Checkpoint 35 — shared build import interpretation and commit (E2.1)

- Resume from checkpoint 34 (`728ea2da564116d80c9c33d86791bb056940be61`); preserve concurrent Statistics level column commit `fc2c130351d1def1b4b9f2d8069645b64d075fb7` (Windows #1543 and all three companion workflows passed).
- `BuildInterchange.cpp` owns the original shared-input dispatch (AE2, legacy relay and GW2 build links), palette qualification, relay import response cache and explicit external import commit. Move bodies unchanged except the shared dispatch linkage; retain `BuildRelay::Enabled == false`, all format/error handling, and the same GW2API transaction owner. Relay share presentation and disabled sending workflow remain with the Library; no additional live destination or network call. `LibraryView` retains form state, retries, editor admission and UI presentation. Existing `LibraryView.h` includes the narrow interchange interface; no duplicate declarations. Qualification pending.

## Checkpoint 36 — shared equipment and infusion presentation (E2.5)

- `LibraryGearPresentation.cpp` owns shared gear catalogs and exact-item/stat/weapon field presentation, offline bootstrap identities, slot and representative artwork choices, infusion selectors/menus, the existing typed clipboard singleton and gear picker layout. Both Library and Component editors continue using the same declarations and implementation; no duplicate clipboard, cache, gear draft or persistence. Move both existing regions without body changes; retain the current public interface and Windows-only target. `LibraryEditorPresentation.cpp` retains skills, specialization, companion and profession presentation. Qualification pending.

## Checkpoint 37 — shared companion and stance presentation (E2.5)

- `LibraryCompanionPresentation.cpp` owns pet and legend metadata projection, catalog selection, companion tooltip/actions, shared pair editor, existing Revenant context projection and explicit utility-order actions. The existing single search state moves with its picker. Skill-strip rendering (including saved/inactive stance evidence with three- and five-slot strips) stays with the canonical skill owner; companion presentation calls the existing compiled five-slot strip and internal icon interfaces. All moved bodies retained unchanged; no additional catalog, cache, draft, input policy or persistence. Runtime target compiles the separate module. Qualification pending.

## Checkpoint 38 — compiled portable dashboard layout engine (E5.1)

- Move the existing concrete layout collision, placement, cache projection and transaction operations into `DashboardGridCore.cpp`. Small geometry predicates, normalization and read-only accessors remain inline; no representation, algorithm, layout, transaction, preference or public interface change. Runtime and native presentation regression targets compile the same implementation. GridStack attribution retained in the interface. Qualification pending.

### Checkpoint 38 provenance correction

- Dependency inventory #1527 rejected the changed pinned GridStack adaptation header as designed. Reconstructed the original header from the relocated function bodies and declarations byte-for-byte before advancing checkpoint 38; this is a reviewed local relocation, not an upstream upgrade or algorithm change. Record both exact new Git blobs in `dependencies.json`, retain the pinned upstream version, reference fixtures and MIT notices, and update the permanent ownership reference. No verification rule is modified. Requalification pending.

## Checkpoint 39 — feature-owned refresh status presentation (E1.2)

- Move Skinventory and Achievement status rows into their existing compiled presentation owners, borrowing the same render-owned state, achievement coordinator and account provider. The Skinventory receipt, success time and account fence remain the same single function-local statics. Existing qualification, visible auto demand, manual refresh order, lazy activity/freshness detail providers and row IDs preserved. No new request owner, status policy or cache. `dllmain.cpp` delegates at the original call sites. Qualification pending.

### Checkpoint 38 link correction

- Windows #1547 native regression link failed because the persistence suite also invokes the dashboard engine through Statistics layout preference restoration. Put the portable compiled geometry implementation in the existing `ae_runtime_data_core` target, already linked by all native runtime regression suites and the Windows DLL. Remove the two direct source entries to avoid duplicate compilation. No seed-only target or test assertion changes. Vendored dependency #1528 passed with the reviewed adaptation blobs. Integrated requalification pending.

## Checkpoint 40 — compiled refresh diagnostic projection (E5.1)

- `RefreshStatusCore.cpp` owns the 21 existing concrete duration/age/label and diagnostic row construction operations. The widely included header retains the status value types, receipt and aggregation operations, admission projection, small accessors and genuine templates; no refresh policy, clock, priority, outcome, error or display wording changes. Runtime Data Core provides the same compiled implementation to the DLL and native suites. Public seed-only sources remain unmodified. Source qualification pending.
- Integrated checkpoint #1549 and all three companion workflows passed. Five concurrent commits through `0395123009d31ea56a13719a8efc264488df002b` are preserved, including dashboard and Statistics changes.

## Checkpoint 41 — shared external source metadata qualification (E2.2)

- `BuildSourceProjection.cpp` owns the existing provider-neutral patch projection, trait-tier and exact-item stat-family compatibility, and initial imported-build construction. Keep provider parsing/worker result ownership in BuildSourceRuntime, generic patch semantics in SourceRefreshCore and the exact editor/import generation, revision checks, enrichment, transaction and presentation in LibraryView. The narrow projection interface forward-declares value types and adds no new mutable state or request. All original bodies retained, with only shared linkage and default placement changed. Qualification pending.

## Checkpoint 42 — provider payload and parser dependency boundary (E5.2)

- `BuildSourcePage.h` contains the exact original Gear, Spec, InfusionTotal and Page value declarations under their unchanged namespace. LibraryDraft, BuildSourceRuntime and SourceRefreshCore consume the payload rather than including HTML regex parsing. Provider worker and actual parser consumers retain the parsing interfaces; LibraryView explicitly includes its named-stat helper, and dllmain no longer directly includes either provider parser or source patch logic. No parser, completeness policy, result, field, format or lifetime change. Exact-commit qualification pending.

## Checkpoint 43 — compiled Inventory source interpretation (E5.1)

- Move 13 existing concrete private-inventory parsing and socket-observation functions into `NativeInventoryCore.cpp` in runtime Data Core. Exact positional null handling, physical counts, legendary socket evidence, source detail capture, currency/guild validation, exceptions and defaults are unchanged. Keep slot and projection types, accessibility, freshness, search and lightweight location helpers in the header; no storage or admission ownership change. Native runtime suites and Windows DLL use one implementation. Standalone sanitizer currently does not invoke these APIs, and seed targets remain independent. Qualification pending.

## Checkpoint 44 — shared character Loadout recognition (E1.1/E1.2)

- Move active-tab selection, metadata-dependent comparison adaptation, compatible and expected Loadout lookup, candidate ranking and the single 500ms revision/assignment-scoped logged-in recognition memo into `CharacterLoadoutRuntime.cpp`. The same public cache, identity qualification, evidence ranking, comparison and memo invalidation remain. The rank result stays internal; Compare uses a narrow candidate-ID operation. Preference mutation, alerts, navigation, live specialization warning, and frame/shortcut demand remain in dllmain at their existing call sites. No new memo, policy, storage, acquisition or navigation state. Exact-commit qualification pending; opt-in existing build profile measures dependency closure and compilation without changing verification gates.

## Checkpoint 45 — character refresh selection workflow (E1.1)

- `CharacterRefreshPicker.cpp` owns the same render-thread popup request, anchor, verified-address snapshot and selection buffers. Move admission snapshot construction and popup presentation/dispatch together, retaining original popup scope/ID, exact address revalidation, selected-character priority, roster busy checks, request owner and detail invalidation. Borrow the current account filter, selected-index callback, current selection and existing detail flag synchronously; no new retrieval or scheduling state. Footer remains in its coordinator with the existing activity/coverage policy. Qualification pending.

## Checkpoint 46 — character/build value interface and direct dependency cleanup (E5.2)

- Extract the unchanged character/account/equipment/build value declarations to `CharacterBuildTypes.h`. The API facade still includes the same types and existing compatibility dependencies; new value consumers need not include the facade or Nexus integration. Migrate the type-only LibraryDraft, CharacterDetailView and ComparisonRuntime interfaces, with explicit API service includes in their implementations. No type layout, defaults, names, signatures, metadata or persistence changes.
- Audit actual dllmain declarations/usages after the preceding recognition, roster, comparison and editor extractions. Remove thirteen obsolete direct implementation headers and replace the indirect NativeLibraryEditing dependency with the actual NativeLibraryStore owner. `dllmain.cpp` direct includes 142 → 129; no body changes. Full dependency profile pending. Exact-commit qualification required.

## Checkpoint 46 source reconciliation (2026-12-09)

Pinned review source: `94bf3dd1c0bd72ef73cb1affd951982ae29dfefa`. All line counts include the final newline-split entry, consistent with the starting inventory; direct includes count explicit preprocessor include lines, not transitive dependencies. Concurrent Statistics, roster and skill-presentation changes are included in this branch measurement and are not attributed to E. The owner explicitly approved prioritizing demonstrable architectural benefit over arbitrary splitting.

### Original scope dispositions

"Addressed" means a source responsibility boundary has been implemented, with final integrated verification still required. "Review" means a specific outstanding source question remains. Preserve the original checklist until the delivery and independent lead gates are satisfied.

| Original scope | Source disposition and evidence |
| --- | --- |
| E1.1 Characters roster | Addressed sorting/order, drag/search, metadata, recognition/Compare lookup and revision memo, explicit refresh picker in checkpoints 2, 7, 18, 44–45. Review remaining character header geometry and pending-list composition in the application; selection, typed intents, preference mutation and page routing deliberately remain coordinated there. |
| E1.2 Feature runtime | Addressed Statistics runtime, activity persistence, tracker preferences and feature status rows (2, 25, 39, 44); retain shared roster notice and active shortcut/application demand sequencing. |
| E1.3 Chat/Pie | Addressed in 8; preserve callback gate and drain/activation order. |
| E1.4 Preferences/session | Addressed per-feature codecs and tracker/order/activity persistence (7, 24, 25); review remaining settings codec versus application-owned qualification and restoration; no new global aggregate. |
| E1.5 Navigation | Addressed typed deferred intent/admission and dirty confirmation (19); application owns exact destination routing and history. |
| E1.6 Startup | Addressed public/optional preparation (21) and shortcut owner (16); retain joined lifecycle, private restore and shell publication sequencing with entry point. |
| E1.7 Frame/main window | Addressed nonvisual maintenance and demand retirement (26); review character detail/empty roster composition and any additional naturally independent main-window code. Do not move the whole render body into a different file or pass a broad mutable app-state bundle. |
| E1.8 Shortcut/includes | Addressed shortcut textures/state and generator contract (16), direct dependency cleanup (32, 42, 46); independent linked artwork confirmation and remaining transitive include audit pending. |
| E2.1 Interchange | Addressed shared AE2/native link/import interpretation and commit (1, 35); retain form/draft state and existing disabled relay share UI, not a new or re-enabled path. |
| E2.2 Source worker | Addressed provider download, generation-qualified handoff, projection and payload/parser separation (10, 41–42). |
| E2.3 Loadout gear | Addressed child gear, infusion alternatives, exact fields and shared presentation (17, 27, 36). |
| E2.4 Composable editor | Addressed read projection, command dispatch, component gear/infusion child editor (22–23, 27); review whether remaining component/collection rendering can be split without broad shared editor state or duplicated atomic lifecycle. |
| E2.5 Shared editor presentation | Addressed weapon, gear and companion modules (3, 36–37); retain specialization and shared skill strip owner. |
| E3 Completion | Addressed public epoch/acquisition, Vault and Clears rendering, qualified layout preferences and shared geometry (5, 20, 28); deliberately retain private account ownership, existing lock and rollover/scheduling coordination together rather than splitting synchronized state. |
| E4.1 Acquisition | Addressed graph/purchase rendering (4); runtime retains target qualification, stock/snapshot ownership, admission, cancellation and publication. |
| E4.2 Accounts | Addressed account Settings form (14); credential/worker/private observation ownership remains in NativeAccounts. |
| E4.3 Inventory | Addressed selected physical locations (13) and private source interpretation (43); retain existing shared list/projection/facet state until an independent boundary is demonstrated. |
| E4.4 Shopping | Addressed Shopping and common Browser projection/presentation (15). |
| E5.1 Compiled headers | Addressed backup, relational codec, private observations, activity, dashboard, refresh diagnostics, Inventory parsing and concrete UI helpers (6, 29–31, 33–34, 38, 40, 43). Remaining SkillEditCore has 26 generic template declarations and existing compiled JSON operations; SourceRefreshCore has eight template declarations including callback-qualified FromPage/Apply; retain these rather than introduce type erasure or change dispatch. Evaluate remaining concrete ComposableLoadouts helpers by actual fan-out. |
| E5.2 Dependency exposure | Addressed explicit provider payload and character/build value interfaces and direct includes (32, 34, 42, 46). Remaining UIControls internal ImGui transitive users and GW2API Nexus transitive users require measured consumer review before removing compatibility includes. |
| E5.3 Composable domain | Addressed naming, interchange and skill compatibility (9, 11–12). Canonical graph mutation/validation/transactions stay together. |
| E5.4 Other candidates | Reviewed GW2API transport/library, AchievementRuntime, NativeAccounts and AcquisitionRuntime against their remaining ownership roles. Keep cohesive runtime acquisition, credentials, cache and transaction modules unless specific independent responsibilities justify further separation. |

### Updated primary source inventory

| Implementation | Baseline lines | Review lines | Baseline direct includes | Review direct includes |
| --- | ---: | ---: | ---: | ---: |
| dllmain.cpp | 6735 | 3413 | 135 | 129 |
| LibraryView.cpp | 4792 | 3032 | 114 | 81 |
| ComposableView.cpp | 3899 | 2688 | 113 | 73 |
| Clears.cpp | 3547 | 1696 | 56 | 44 |
| LibraryEditorPresentation.cpp | 2717 | 1037 | 112 | 67 |
| ComposableLoadouts.cpp | 2260 | 684 | 2 | 2 |
| NativeAccounts.cpp | 2073 | 2023 | 44 | 44 |
| GW2API.cpp | 1657 | 1657 | 48 | 48 |
| GW2APILibrary.cpp | 1427 | 1427 | 22 | 22 |
| InventoryView.cpp | 1288 | 1040 | 30 | 31 |
| AchievementRuntime.cpp | 1231 | 1231 | 16 | 16 |
| AcquisitionRuntime.cpp | 1181 | 926 | 23 | 24 |

| Header | Baseline lines | Review lines |
| --- | ---: | ---: |
| UIControls.h | 692 | 627 |
| DashboardGridImGui.h | 660 | 335 |
| LibraryBackup.h | 605 | 59 |
| GW2API.h | 596 | 379 |
| SkillEditCore.h | 552 | 552 |
| CharacterActivity.h | 532 | 158 |
| NativeLibraryCodec.h | 504 | 31 |
| RefreshStatusCore.h | 499 | 327 |
| ComposableLoadouts.h | 496 | 496 |
| PrivateObservations.h | 489 | 113 |
| SourceRefreshCore.h | 486 | 494 |
| NativeInventoryCore.h | 449 | 257 |
| DashboardGridCore.h | 390 | 134 |

SourceRefreshCore deliberately gained explicit includes while dropping HTML regex parsing. Line counts are source navigation/organization evidence only, not application runtime, clean-build or incremental performance evidence. Existing build profiler enabled at #1559; full graph/timing and binary measurements require successful applicable CI and independently retrieved artifacts. Initial baseline commit did not have a Windows push run; use qualified comparable build evidence and label any differing workload/cache conditions rather than claiming a controlled speedup.

### Exact qualification and blocking dependency

- #1554, #1555, #1556, #1557: all four exact-commit workflows passed; #1557 (`b770b90be947a46536eb6cab220234eec537df15`, run 48413190839) qualifies checkpoint 43.
- Concurrent Statistics commit `7aa2186abe4333977c99b4a959d6d5b564d226b2` (#1558, run 48413397249) fails `presentation.statistics_mosaic_imgui` at tests/statistics_mosaic_imgui.cpp:426: `assert(result.validPreview&&page.editor.Geometry().PreviewLayout())`. 49/50 native tests pass. This exact failure also occurs in #1560 (run 48414053575), which follows checkpoint 45. It predates E44–46. No assertion weakening, Statistics rollback, unrelated behavior change or gate waiver is authorized. Preserve concurrent work and coordinate correction with its owner. Determine whether changed initial layout invalidated the synthetic drag target or a real drag regression exists; do not presume which.
- #1559 is profiled; #1561 companion workflows passed, Windows pending at this review. Integrated runtime qualification, actual exact-commit DLL retrieval/identity/notices and independent lead audit remain outstanding. A passing prior checkpoint cannot qualify a later commit.
- Next: reconcile Statistics regression resolution and profile; review the outstanding E1/E2 and E5.2 questions above against actual source and dependency evidence; qualify any further meaningful source changes through exact-commit CI. Keep Package E on roadmap. No live acceptance, release, seed publication, or main integration performed.

## Checkpoint 47 — character header and pending roster composition (E1.1/E1.7)

- Existing CharacterDetailView owns the complete avatar/name/metadata/header-action geometry, using its existing state and Library action. Existing CharacterRosterView owns the pending-name/empty roster and placeholder composition. Borrow width, search, account filter and synchronous settings/context callbacks; selection, navigation, activation, page admission, tab sequencing and refresh stay with the application. Existing IDs, clipping, account order, filtering and layout thresholds retained; remove one unused local color from relocated header. No new UI state, acquisition or behavior. Source verification pending exact-commit CI.
- #1562 (`0f93ba07445004d43fae49db00dadacb056ab3fe`, run 48416199671) passed all four workflows after the concurrent Statistics agent corrected the test viewport: scroll the actual narrow grip and target into the visible viewport, assert visibility and active drag, then retain original preview/persistence assertions. Only the Statistics test changed; no production rollback or assertion relaxation. This qualifies checkpoints 44–46 together. Independently retrieved archive 16340347769, 6,679,140 bytes, SHA-256 88986090079e6a2cf71719a784827283b0e6babaef835a485fe3e39c118461f3; DLL 10,151,424 bytes, SHA-256 2c76cfe9421c0e99f78e062d87c4101146c72dd50d7b0629a79da1db1cef784d; PE32+ x64, ucrtbase.dll, GetAddonDef, 1.1.2.1562, exact embedded commit/run and bundled license/notices verified.
- #1559 retained actual native profile despite its later Statistics test failure (artifact 16340036382, digest verified). 114 translation units; transitive native consumers: ComposableLoadouts.h 20, RefreshStatusCore.h 11, SkillEditCore.h 11, DashboardGridCore.h 8, UIControls.h 7, CharacterActivity.h 7, NativeInventoryCore.h 6, PrivateObservations.h 6, DashboardGridImGui.h 5, LibraryBackup.h 3, NativeLibraryCodec.h 2, SnowCrowsImport.h and SourceRefreshCore.h 1 each. Profile summed compiler invocations 698.1 seconds, not wall-clock. Isolated cache probe 0.597 s cold, 0.054 s profiled warm, 0.010 s direct warm (single fixture, not app speedup). #1562 native cache 108 hits/6 misses; UCRT 69 hits/59 misses. No controlled pre-E build timing or complete Windows dependency comparison yet; enable existing profiling on this checkpoint.

## Checkpoint 48 — measured comparison dependency removal (E5.2)

- Native compiler profile #1559 shows all 20 ComposableLoadouts.h translation units inherited BuildCompareCore.h through the graph interface; two unrelated comparison test translation units had independent direct includes. The graph declarations use only the ChatLink palette evidence types and SkillEditTypes, not BuildComparison or comparison algorithms. Replace the comparison include with direct ChatLink and optional dependencies; the actual utility normalization implementation and the comparison-group regression explicitly include BuildCompareCore. Review all 20 native consumers and likely runtime library/editor consumers; retain compatibility headers with actual direct usage. No code body, graph policy, format or tests changed. Exact compiler qualification and post-change dependency graph required; do not claim measured savings before qualification.

## Checkpoint 49 — read-only component preview and owner lookup (E2.4/E2.5)

- ComponentPreview owns the unchanged short-description and read-only component inventory/skills/stances/gear presentation; it consumes existing gear/skill helpers and the same qualified metadata-demand calls. ComposableReadProjection owns the original JSON lookup and stance owner spec lookup. The editor retains its mode/private-owner admission and passes an optional exact owner filter; an explicitly empty private owner still filters exactly as before. Read-only preview passes no filter, preserving all owner evidence. No duplicate graph, cache, draft or new retrieval; component/editor commands, atomic transaction fences and selection stay in ComposableView. Original presentation bodies retained except linkage and qualified read adapter calls. Exact-commit qualification pending.
