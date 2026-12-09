# Architecture Package E — modularization subtask accepted and closed (2026-12-09)

Distinct from production-seed Package E. Original owner-approved baseline `91c971c613e8b7601e2260820bd02178b742cad8`; implementation handoff `5e537288d2495923bc09264d1f11e0544df7d122`; independent lead correction and final runtime `7d46952cc2d84b40eff1257a9a2214fd5c0da1d4`. The [immutable 49-checkpoint implementation ledger](https://github.com/abeachco-git/alter_ego/blob/7d46952cc2d84b40eff1257a9a2214fd5c0da1d4/docs/package-e-modularization.md) retains the original scope, detailed candidate history, measured source inventory, source-equivalence checks and intermediate qualification evidence. This consolidated closure replaces the temporary modularization implementation plan. Its E1–E5 labels refer only to that assignment, not the broader architecture, technical debt and reliability program, whose other investigations remain on the roadmap.

## Scope reconciliation

| Requirement | Accepted disposition |
| --- | --- |
| E1.1 Characters roster | CharacterRosterOrder, CharacterRosterView (including pending list), CharacterDetailView (including header/actions), CharacterLoadoutRuntime and CharacterRefreshPicker; application retains navigation/selection and refresh owner. |
| E1.2 Feature runtime | StatisticsPageRuntime, CharacterActivityRuntime, tracker preferences, feature-owned status rows and shared theme; application retains cross-page coordination. |
| E1.3 Chat/Pie | ChatBridge owns copied inboxes and subscriptions; gate drain and host lifetime remain ordered. |
| E1.4 Preferences/session | Per-feature SessionPreferences and tracker/order/activity codecs; qualified private restore and application settings coordination remain together. |
| E1.5 Navigation | EditorNavigationRuntime owns typed admission, pending intents and dirty guards; application routes destinations. |
| E1.6 Startup | StartupPreparation joined preparation/optional stages; keep host activation, reservation, restoration and joined lifecycle coordinated. |
| E1.7 Frame/main window | RuntimeFrame nonvisual maintenance and reverse-order scoped demand retirement; visual Character header/pending list moved to existing owners. Retain host render sequencing. |
| E1.8 Shortcut/includes | ShortcutHost texture/transition ownership, audited generator contract, direct includes and linked artwork verified. |
| E2.1 Interchange | BuildInterchange native/AE2/shared input interpretation and import commit; retired relay sending not re-enabled. |
| E2.2 Source worker | BuildSourceRuntime and BuildSourceProjection, provider payload/parser boundary, original generation and cancellation. |
| E2.3 Gear draft | LoadoutGearEditor and existing canonical draft/socket helpers. |
| E2.4 Composable editor | ComposableCommands, ComposableReadProjection, ComponentGearEditor and ComponentPreview; retain nested/reference editor and transaction fences in ComposableView. |
| E2.5 Presentation | Gear, weapon reference, companion/stance and skill presentation in natural owners; no duplicate draft. |
| E3 Completion | ClearsPublicRuntime, VaultView, CompletionViews, CompletionPresentation; retain private synchronized account/reset/rollover/scheduling owner. |
| E4.1 Acquisition | AcquisitionView separated from qualified snapshot, admission and cancellation owner. |
| E4.2 Accounts | AccountSettings form separated; credentials, identity and worker ownership retained. |
| E4.3 Inventory | InventoryLocations and compiled NativeInventoryCore parsing; retain shared list/filter/projection owner and exact physical slots. |
| E4.4 Shopping | SkinShoppingView and shared SkinBrowserPresentation; preserve TP tie and source/stock/estimate qualification. |
| E5.1 Compiled headers | Backup, codec, private observation, character activity, dashboard, refresh diagnostics, Inventory parsing and UI concrete helpers in existing targets. Genuine templates retained. |
| E5.2 Dependency boundaries | Direct includes, CharacterBuildTypes, BuildSourcePage and comparison dependency correction; retain compatible facade/UI/shared editor includes where further migration has marginal benefit relative to scope. |
| E5.3 Composable domain | Naming, interchange, compatibility compiled independently; canonical graph/atomic validation/transactions retained. |
| E5.4 Other candidates | Reviewed API, account, achievement, acquisition and view owners; retain cohesive boundaries. |

Independent lead accepted the implementation direction. Targeted final review checked the existing borrowed projection and draft revision interfaces, copied callback inbox and gate/drain ordering, joined startup and hidden-frame maintenance, runtime vs portable target registration and shortcut artwork. No material additional deficiency identified; no further decomposition authorized or undertaken during closure. Source equivalence checks in the historical ledger and exact-commit regressions do not substitute for exhaustive live functional verification.

## Corrections and retained boundaries

- E-AUD-01: #1565 failed native compilation because `ComposableSemantics.h` used comparison functions through the formerly broad graph header. Lead commit `7d46952cc2d84b40eff1257a9a2214fd5c0da1d4` adds the direct `BuildCompareCore.h` include. #1566 passes; general `ComposableLoadouts.h` does not restore that dependency.
- Concurrent Statistics viewport-test issue #1558–1561 was resolved in #1562: real scroll positions the drag in the visible viewport; original preview and persistence assertions retained. Not a Package E runtime rollback.
- Deliberately retain cohesive application lifecycle, private credentials/identity, completion rollover, achievement retrieval, Inventory filter/projection, acquisition publication and composable reference/transaction workflows. No arbitrary size limit. Library capture/sharing remains cohesive with the current editor workflow.
- The remaining facade, UI internals and shared editor dependency paths are acknowledged, not open engineering tasks. Actual Windows consumers justify avoiding another broad include migration. Reconsider only on concrete evidence and separate approval.

## Measured results

| Implementation | Baseline lines | Final lines |
| --- | ---: | ---: |
| dllmain.cpp | 6735 | 3283 |
| LibraryView.cpp | 4792 | 3032 |
| ComposableView.cpp | 3899 | 2554 |
| Clears.cpp | 3547 | 1696 |
| LibraryEditorPresentation.cpp | 2717 | 1037 |
| ComposableLoadouts.cpp | 2260 | 685 |
| Total | 23950 | 12287 |

Line counts use the historical newline-split convention; branch-wide concurrent changes are included. Independent lead inventory: 76 → 121 top-level C++ implementation files, 292 → 326 headers. This is organization evidence, not total code or runtime reduction.

Compiler evidence was retrieved and ZIP digests checked:

- [#1559 profile](https://github.com/abeachco-git/alter_ego/actions/runs/48413679910/artifacts/16340036382): 114 native translation units, summed compiler invocation time 698.121 s; complete native dependency graph, subsequent Statistics test failed.
- [#1563 profile](https://github.com/abeachco-git/alter_ego/actions/runs/48418758491/artifacts/16342361598): SHA-256 `d6c2f1a7ad6fc23a7bf441c08bf377fd5f555d7510ebee46780d1dceb4a49040`, complete 114 native and 128 UCRT translation units, summed invocation time 582.734 and 1197.670 s respectively, all recorded compiler invocations succeeded. Before checkpoint 48, measured BuildCompareCore.h fan-out was 22 native/31 UCRT, ComposableLoadouts.h 20/29, UIControls.h 7/41, imgui_internal.h 11/45, GW2API.h 0/56, Nexus.h 0/63, LibraryEditorPresentation.h 0/9 and LibraryView.h 0/19. Observed include-tree edges included ComposableLoadouts → BuildCompareCore in 20 native/23 UCRT units, GW2API → Nexus in 32 UCRT units, UIControls → imgui_internal in 33 UCRT units, LibraryEditorPresentation → LibraryView in six UCRT units. These counts are observed paths, not predictions of exclusive invalidation or saved compiler time.
- [#1564 partial profile](https://github.com/abeachco-git/alter_ego/actions/runs/48419159438/artifacts/16342400654): SHA-256 `125fd7e643b08c477e6102fd581948b8b4c384aeff2b3f4face9b542afe5f586`; 112 native records, 111 successful, one failed (tests/native_editing.cpp), no complete dependency graph or UCRT profile. Final source removes the graph's unnecessary direct comparison edge and qualifies actual consumers including ComposableSemantics. A final numerical fan-out reduction cannot be asserted from the partial profile; no extra build solely for measurements was necessary for closure.
- [#1566 metrics](https://github.com/abeachco-git/alter_ego/actions/runs/48420276842/artifacts/16341403241): SHA-256 `34abb434517892cd44d5a9fd15a2e73e8c207aaff9cb76411f85511fab99f7e8`; cache counters native 94 hits/20 misses, UCRT 91 hits/38 misses, sanitizer 3 hits/0 misses. These are observed cache conditions, not controlled pre/post clean or incremental timings. No comparable pre-E exact baseline exists; no claimed runtime speedup.
- DLL #1562 10,151,424 bytes; #1566 10,160,128 bytes (+8,704). Concurrent changes and compiler settings prevent attributing size changes solely to E. No pre-E binary comparison claimed.

## Integrated qualification and delivery

Final runtime `7d46952cc2d84b40eff1257a9a2214fd5c0da1d4`:

| Gate | Workflow |
| --- | --- |
| Windows DLL #1566, including required native tests, ASan/UBSan, SQLite, UCRT compilation, embedded artwork, version and distribution verification | [48420276842](https://github.com/abeachco-git/alter_ego/actions/runs/48420276842) — passed |
| Vendored dependency inventory #1550 | [48420276889](https://github.com/abeachco-git/alter_ego/actions/runs/48420276889) — passed |
| Wiki Reference seed verification #325 | [48420277041](https://github.com/abeachco-git/alter_ego/actions/runs/48420277041) — passed |
| Public seed verification #713 | [48420276982](https://github.com/abeachco-git/alter_ego/actions/runs/48420276982) — passed |

Independently retrieved [artifact 16342476471](https://github.com/abeachco-git/alter_ego/actions/runs/48420276842/artifacts/16342476471). ZIP integrity/CRCs and published SHA-256 matched; 6,684,803 bytes, `bbc89c04c89ffe6b3bbb267a685d28775ea6261b7b9fdd190e401af17694ae75`. Extracted DLL 10,160,128 bytes, SHA-256 `64f20756277ad6f82b57977176b0cdcf72212e66d811288895f251ceca5dc8b9`, PE32+ x64, ucrtbase.dll, GetAddonDef, embedded version 1.1.2.1566 and exact commit/run verified; LICENSE and THIRD_PARTY_NOTICES.txt present. Actual linked normal/hover PNG payloads match the original/source lengths and CRC32 (2225/a05d6a41; 2375/88c070fc), with valid PNG chunk CRCs. CI fixed artwork verification passed.

Modularization engineering closed; the broader Package E remains open. [architecture](architecture.md), [development status](development-status.md), [live acceptance](live-acceptance.md) updated. No in-game acceptance asserted. No schema, feature, new network destination, acquisition, seed publication, release or main merge. 
