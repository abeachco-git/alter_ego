# C3.1 — Application-wide obsolete-code audit

## Disposition and baseline

Owner-approved application-wide extension of C3-04; the previously accepted C3 functional implementation is not reopened. Source baseline: [`609c199fd12e71278da74e290c132431877d324d`](https://github.com/abeachco-git/alter_ego/commit/609c199fd12e71278da74e290c132431877d324d), Windows [#1492](https://github.com/abeachco-git/alter_ego/actions/runs/48299927315), all four exact-commit workflows passed. Independent lead accepts this cleanup at the final qualified C3.1 runtime checkpoint. No main merge, public acquisition, seed rebuild request, or publication.

## Method and coverage

Authenticated connector, immutable Git tree `93976b5aacdc57b4851e9c141e623d5d291f79dc`; every indexed file fetched at its pinned blob and the identity checked. No local checkout or Windows toolchain was available. The complete first-party corpus was screened, not just the changed C3 files.

| Scope | Files | Baseline bytes | Physical lines |
| --- | ---: | ---: | ---: |
| src C++ implementations | 76 | 3,397,598 | 58,588 |
| src headers | 290 | 1,978,428 | 36,962 |
| src other build/include templates | 3 | 3,041 | 67 |
| include | 3 | 63,573 | 1,318 |
| tests code | 56 | 1,674,962 | 25,166 |
| tools code | 65 | 721,294 | 13,641 |
| .github YAML | 12 | 155,106 | 2,693 |
| cmake | 10 | 21,351 | 424 |
| root CMakeLists.txt and AlterEgo.def | 2 | 629 | 17 |
| Total | 517 | 8,015,982 | 138,876 |

The first pass screened all 76 implementation files for static function definitions with only one identifier occurrence after masking comments and strings. The second indexed raw identifiers over the 517 files, retaining comments, strings, test and conditional references conservatively. ASCII identifier counts capped at three distinguish one/two from three-or-more references. Declaration-like function, variable and type patterns yielded 899 candidate records across 850 spellings, including false positives (local declarations, RAII, overloads, enumerator tags). The index contains 27,044 distinct spellings. Selected one-use definitions and two-use declaration/definition pairs were examined in their actual owning source; three-or-more references were not treated as proof of live or dead status. The special export wrapper's extra occurrence was a stale comment; the two retired item-location types and write-only state were verified by reading all their occurrences. Each deletion used pinned line anchors, balanced function boundaries and exact single-match replacements. No test removed merely to satisfy a zero-reference threshold.

Reproduce the lexical inventory in a checkout of the baseline (Python standard library; no permanent dependency):

```python
import collections, pathlib, re, subprocess
root = pathlib.Path(".")
paths = subprocess.check_output(["git", "ls-tree", "-r", "--name-only",
    "609c199fd12e71278da74e290c132431877d324d"], text=True).splitlines()
exts = {".cpp",".cc",".c",".h",".hpp",".inc",".in",".cmake",".txt",
        ".py",".yml",".yaml",".sh",".ps1",".def"}
paths = [p for p in paths if (p in {"CMakeLists.txt","AlterEgo.def"} or
    p.split("/")[0] in {"src","include","tests","tools","cmake",".github"})
    and pathlib.Path(p).suffix in exts and "/fixtures/" not in p
    and not p.endswith("/sqlite3.c")]
counts = collections.Counter()
for p in paths:
    s = subprocess.check_output(["git","show","609c199fd12e71278da74e290c132431877d324d:"+p]).decode("utf-8")
    counts.update(re.findall(r"\b[A-Za-z_]\w*\b", s, re.ASCII))
# Inspect definitions/declarations and their complete occurrences, not merely counts.
# e.g. git grep -n -w RequestCharacterRefreshSelected 609c199fd12e71278da74e290c132431877d324d
```

Build membership: all 76 implementation files named in first-party CMake inputs; all 290 headers have at least one literal include basename reference somewhere in the indexed corpus. Neither fact proves runtime reachability. Reviewed explicit runtime, portable test, seed-only/HTTP, optional TSan targets, generated BuildInfo and resource inputs, export definition (GetAddonDef) and implicit DllMain entry. Resource inventory: 106 icon assets, three quick-access assets, two reference assets; runtime glob and manual tooling have consumers, so no resource deletion based on name alone. Vendor library code, non-code fixtures, binary assets and documentation are outside the identifier-count corpus. Build inputs and asset membership were inspected separately.

Baseline CI logs examined for warnings; native flags include Wall/Wextra/Werror/pedantic, Windows release uses function/data sections and linker gc-sections. No independent AST, new compiler warning pass, link-map, preprocessing per configuration, or formal unreachable-code proof was available. Optional configurations were examined in source, not independently rebuilt. Lexical matches are not call-graph evidence; callback addresses, exported entries, registration, templates, RAII, indirect and compatibility references are protected. This is a broad lexical audit with targeted semantic confirmation, not an exhaustive semantic proof of absence of dead code.

## Confirmed removals

DC-01: GW2API.cpp local ProfessionFromCode and its sole lookup table PROFESSION_CODES; no caller in its translation unit. The other profession mapping is retained.
DC-02: dllmain.cpp local NowMs; no remaining use in its translation unit.

The following 44 declaration/definition pairs have exactly two raw identifier occurrences in the complete indexed corpus, both the declaration and definition, rather than a caller. Eleven additional inline/member functions have only their definition. ExportBuildLibraryToFile has its declaration, definition and the removed obsolete comment. Counts include tests and conditional source. The table gives precise baseline definition/declaration locations for review:

| Pinned source | Removed functions/methods (baseline line) |
| --- | --- |
| `src/AddonShared.h` | `RenderEmptyCard` (L82), `WriteFileAtomic` (L139) |
| `src/SharedPresentation.cpp` | `RenderEmptyCard` (L158) |
| `src/dllmain.cpp` | `WriteFileAtomic` (L1009) |
| `src/Commerce.cpp` | `FormatCoins` (L66), `GetPriceFetchStatus` (L193), `GetItemIdForSkin` (L221), `SaveItemMap` (L312) |
| `src/Commerce.h` | `FormatCoins` (L16), `GetPriceFetchStatus` (L59), `GetItemIdForSkin` (L71), `SaveItemMap` (L78) |
| `src/ComposableLoadouts.cpp` | `ReuseComparableBuild` (L1233) |
| `src/ComposableLoadouts.h` | `ReuseComparableBuild` (L320) |
| `src/GW2API.cpp` | `GetAllCharacterNamesFromAccounts` (L233), `QueryItemLocation` (L243), `GetItemLocation` (L244), `RequestCharacterRefresh` (L256), `RequestCharacterRefreshSelected` (L257), `GetFetchStatusMessage` (L1276), `HasCharacterData` (L1287), `GetLastUpdated` (L1292), `GetCharacter` (L1315) |
| `src/GW2API.h` | `GetAllCharacterNamesFromAccounts` (L297), `QueryItemLocation` (L287), `GetItemLocation` (L331), `RequestCharacterRefresh` (L275), `RequestCharacterRefreshSelected` (L277), `GetFetchStatusMessage` (L306), `HasCharacterData` (L310), `GetLastUpdated` (L311), `GetCharacter` (L317), `UpdateSavedBuild` (L403), `SetSavedBuildGameMode` (L406), `ReorderSavedBuild` (L408), `CopyLoadoutComponent` (L424), `EditSharedLoadoutComponent` (L435), `SuggestCapturedComponentName` (L465), `GetPets` (L502), `GetLegendSwapSkill` (L506), `ReplaceSavedBuildDefinition` (L537), `ImportBuildLibraryFromFile` (L544), `ExportBuildLibraryToFile` (L539) |
| `src/GW2APILibrary.cpp` | `UpdateSavedBuild` (L112), `SetSavedBuildGameMode` (L170), `ReorderSavedBuild` (L182), `CopyLoadoutComponent` (L1030), `EditSharedLoadoutComponent` (L1084), `SuggestCapturedComponentName` (L1261), `ReplaceSavedBuildDefinition` (L167), `ImportBuildLibraryFromFile` (L1482), `ExportBuildLibraryToFile` (L1479) |
| `src/GW2APIMetadata.cpp` | `GetPets` (L1062), `GetLegendSwapSkill` (L1072) |
| `src/IconManager.cpp` | `RequestIcon` (L324), `IsIconLoaded` (L546) |
| `src/IconManager.h` | `RequestIcon` (L40), `IsIconLoaded` (L46) |
| `src/InventorySource.h` | `IsScopeFresh` (L36) |
| `src/NativeAccounts.cpp` | `IsScopeFresh` (L2036), `HasCharacterBinding` (L1127) |
| `src/NativeAccounts.h` | `HasCharacterBinding` (L47) |
| `src/OwnedSkins.cpp` | `ConsumeDataUpdatedFlag` (L89), `RefreshDue` (L110), `RequestOwnedSkins` (L191), `IsAccountAvailable` (L232), `IsQuerying` (L239), `LastAttemptFailed` (L248), `GetOwnedCount` (L257), `GetQueriedCount` (L262) |
| `src/OwnedSkins.h` | `ConsumeDataUpdatedFlag` (L62), `RefreshDue` (L38), `RequestOwnedSkins` (L42), `IsAccountAvailable` (L56), `IsQuerying` (L59), `LastAttemptFailed` (L66), `GetOwnedCount` (L70), `GetQueriedCount` (L71) |
| `src/SkinCache.cpp` | `GetSkinsByCategory` (L51), `GetArmorWeights` (L61), `GetArmorSlots` (L65), `GetTotalSkinCount` (L74), `GetCategorySkinCount` (L79), `GetAllSkinIds` (L96) |
| `src/SkinCache.h` | `GetSkinsByCategory` (L71), `GetArmorWeights` (L76), `GetArmorSlots` (L78), `GetTotalSkinCount` (L83), `GetCategorySkinCount` (L87), `GetAllSkinIds` (L84) |
| `src/CompletionTheme.h` | `ProgressColor` (L133) |
| `src/ComposableSemantics.h` | `Part` (L32) |
| `src/RaidChipWidths.h` | `IsWideBoss` (L18) |
| `src/RefreshEngine.h` | `WaitForScope` (L200) |
| `src/ShoppingAcquisitionCore.h` | `AffordabilityLabel` (L54), `RequirementsLabel` (L55) |
| `src/UIControls.h` | `CatalogMatches` (L665) |
| `src/AutoRefreshCore.h` | `LiveSpecialization` (L56), `CurrentCharacter` (L57), `CancelPending` (L59) |
| `src/StartupCoordinator.h` | `PreparationSettled` (L140) |
| `src/LibraryEditorPresentation.cpp` |  |
| `src/LibraryView.cpp` |  |
| `src/WikiImage.h` |  |
| `src/AchievementView.cpp` |  |
| `src/GW2APILibrary.cpp` / `src/GW2API.h` | ExportBuildLibraryToFile (definition/declaration; third hit was comment) |
| `src/GW2API.cpp` | ProfessionFromCode (local) |
| `src/dllmain.cpp` | NowMs (local) |

58 function/method implementations in total (44 pairs + 11 inline/member + export wrapper + two local functions), with corresponding declarations removed. Two retired API-only structures ItemLocationEntry/ItemLocationResult are removed because their only consumers were the removed GetItemLocation interface and each other. Sixteen obsolete state/constant/table definitions are removed: PROFESSION_CODES, g_GW2StyleBuilt, normalCol, SMALL_ICON_SIZE, SPEC_PORTRAIT_SIZE, EQUIPMENT_SLOTS_LEFT/RIGHT/WEAPONS, kRowBackground, kCompleteBorder, kSelectedGold, PERSISTENT_RETRY_DAYS, s_has_character_data, priceStatus, s_queried_skins and s_data_updated. All references of the last four are obsolete accessor/declaration or maintenance-only writes/clear operations; their remaining writes were removed as well. Preserve actual character freshness and last-update persistence, Commerce progress and retained-failure policy, skin ownership generation/query state and cache publication.

### Domain evidence and replacement paths

- GW2API: old unscoped/name-based retrieval and status wrappers have no consumer; scoped character/address retrieval and current ownership/refresh inspection remain. Item location uses the existing canonical Inventory presentation and owner; no storage identities or quantity calculations changed.
- Library: old saved-build mutation, edit and import/export wrappers had no call sites. Current composable edit/save, copy/edit, rename, import, Backup::ReadPackage/Prepare/Apply/Export in LibraryBackupUI, storage codecs and schema/migration paths remain. No supported data format was removed. Remove the now-unused LibraryBackup include from GW2APILibrary.cpp; no other Backup call there.
- Commerce/SkinCache/OwnedSkins: legacy accessor, map persistence entry and status wrappers are unused; retain actual map/cache reading, ownership request, publication and refresh tracking paths. Remove write-only string and never-populated queried-set/never-set flag, not the active counters.
- UI and infrastructure: unused empty card, atomic-write forwarding wrapper, stale layout tables, obsolete color constants and helper methods are absent from actual call sites. Retain active UI controls, shared presentation, actual atomic persistence, active artwork queue, refresh policy and startup gates. Achievements now invokes UI::UnavailableTabButton just as the other unavailable account tabs do; label and tooltip unchanged.

## Retained and unresolved candidates

| Classification | Evidence / disposition |
| --- | --- |
| Probable dead but broader owner review | RequestCharacterActivityRefresh has only declaration/definition, but carries legacy manual-account discovery logic; keep until recovery/legacy contract reviewed. |
| Probable dead but larger pipeline | WikiImage::GetCurrencyIcon has only declaration/definition; currency artwork preload/worker and host texture ownership remain active. Do not remove pipeline without tracing all host/resource paths. |
| Possible orphan derived index | SkinCache::s_category_index still populated/cleared by canonical publication after old getters removed. Portable projection tests and accepted startup design cover category index construction. Evaluate measured benefit and dependencies separately; preserve architecture now. |
| Compatibility / recovery | CharacterActivity::DecodeLoginHistory and MergeLoginHistory lack direct production references; EncodeLoginHistory has a test reference. Preserve historical backup/login behavior pending explicit compatibility review. StoragePaths::PublicSeedInput has unclear historical path intent; retain. WikiEventCore::LocationLink documents fallback; retain. |
| Intentionally dormant / optional | BuildRelayPolicy.h Enabled=false is developer-controlled, with retained conditional import path. PublicCatalog::RefreshAdditionalCatalog and RefreshGeographyScope lack direct callers but may be optional acquisition entry points; retain. |
| Qualification infrastructure | PublicSeedCatalogs::NumericCoverage and StringCoverage lack direct callers; preserve seed verification/portable input paths rather than trigger unnecessary seed changes. Test/development-only code is not automatically obsolete. |
| False positives / live | DllMain, GetAddonDef, scoped locks, font scopes, objective/item RAII scopes, enum tags with referenced enumerators; preserve. QuerySkinUnlocks/HasSkinUnlockData/IsSkinUnlocked and other status helpers with actual consumers are not removed. s_last_updated has persistence reads. |
| Not established | No entire module, redundant header set, resource, configuration field, test suite or unreachable conditional path was proven safely removable beyond the selected definitions and include. No broad claim that all 850 candidate spellings have been individually semantically resolved. |

## Measured source delta

Git tree byte sizes and physical line counts, src only; no generated or vendor files, no documentation.

| Scope | Before files | After files | Before bytes | After bytes | Before lines | After lines |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| C++ | 76 | 76 | 3,397,598 | 3,377,498 | 58,588 | 58,191 |
| Headers | 290 | 290 | 1,978,428 | 1,969,489 | 36,962 | 36,800 |
| Other src | 3 | 3 | 3,041 | 3,041 | 67 | 67 |
| Total | 369 | 369 | 5,379,067 | 5,350,028 | 95,617 | 95,058 |

Net 29,039 bytes and 559 lines removed across 32 source files. No performance gain inferred. Baseline #1492 artifact ZIP 6,440,688 bytes (not raw DLL size); C3.1 #1493 artifact ZIP 6,408,426 bytes (32,262 bytes smaller, approximately 0.50%; not raw DLL size). Final accepted runtime `d0eea382ab43976a70fe6c3d64f4ae37bc7f3549`, [Windows #1493](https://github.com/abeachco-git/alter_ego/actions/runs/48309284068), [DLL artifact 16288492311](https://github.com/abeachco-git/alter_ego/actions/runs/48309284068/artifacts/16288492311): 49/49 native regression suites, ASan/UBSan qualification, SQLite benchmark, Windows x64 UCRT, embedded version/assets, distribution notices and companion ArenaNet #633, Wiki #245 and dependency #1470 workflows passed. Artifact metadata: ZIP 6,408,426 bytes, SHA-256 `077ea79b4404be501379aa36d9e0312712f6172e3dfa5eac8e7fe7ecfcbc4ab0`. Independent archive/DLL inspection expressly owner-waived; no live host acceptance asserted. Independent DLL archive inspection remains waived. No owner host acceptance asserted.

## Actual examined source manifest

All pinned first-party source/header/template paths indexed (not a claim of line-by-line manual review):
- src/AccountCacheSchema.cpp
- src/AccountCacheSchema.h
- src/AccountCharacterTypes.h
- src/AccountCommitGate.h
- src/AccountIdentity.h
- src/AccountScopeCore.h
- src/AccountTransportCore.h
- src/AchievementBrowserProjection.h
- src/AchievementCatalogCache.cpp
- src/AchievementCatalogCache.h
- src/AchievementDefinitionCore.cpp
- src/AchievementDefinitionCore.h
- src/AchievementDefinitionOwner.h
- src/AchievementNamesCore.h
- src/AchievementPresentationCore.h
- src/AchievementRuntime.cpp
- src/AchievementRuntime.h
- src/AchievementView.cpp
- src/AchievementView.h
- src/AcquisitionGraph.h
- src/AcquisitionQuery.h
- src/AcquisitionRuntime.cpp
- src/AcquisitionRuntime.h
- src/AcquisitionSources.h
- src/AdditionalCatalogAcquisition.h
- src/AdditionalCatalogCore.h
- src/AdditionalCatalogStore.cpp
- src/AdditionalCatalogStore.h
- src/AddonShared.h
- src/AlterEgoAlertArtwork.h
- src/ApiActivity.h
- src/ArenaNetAdmission.h
- src/ArenaNetTransport.cpp
- src/ArenaNetTransport.h
- src/ArtworkIndex.cpp
- src/ArtworkIndex.h
- src/ArtworkRequest.h
- src/ArtworkScheduling.h
- src/AscendedStatNames.h
- src/AtomicFile.h
- src/AutoRefreshCore.h
- src/AutoRefreshPolicy.h
- src/BackgroundWorkers.h
- src/BackupZip.h
- src/BuildCompareCore.h
- src/BuildGroupOrder.h
- src/BuildInfo.cpp.in
- src/BuildRelayPolicy.h
- src/BuildVersion.rc.in
- src/CacheDatabase.cpp
- src/CacheDatabase.h
- src/CacheDiagnostics.h
- src/CacheMaintenance.h
- src/CachePathGuard.h
- src/CallbackLifetime.h
- src/CatalogEquipmentFilters.h
- src/CatalogLinkSearch.h
- src/CatalogPresentation.h
- src/CatalogRowCore.h
- src/CharacterActivity.h
- src/CharacterActivityStore.h
- src/CharacterBatchCore.h
- src/CharacterCache.h
- src/CharacterCalendar.h
- src/CharacterCoordination.cpp
- src/CharacterCoordination.h
- src/CharacterDetailView.cpp
- src/CharacterDetailView.h
- src/CharacterIdentityCache.h
- src/CharacterIdentityCore.h
- src/CharacterIdentityRuntime.h
- src/CharacterIdentityStore.cpp
- src/CharacterIdentityStore.h
- src/CharacterLoadoutExpectation.h
- src/CharacterOrderCore.h
- src/CharacterOrderStore.h
- src/CharacterPreferenceStore.h
- src/CharacterProvenance.h
- src/CharacterRequest.h
- src/CharacterRosterLayout.h
- src/CharacterRosterSearch.h
- src/CharacterScopes.h
- src/CharacterSelectionCore.h
- src/CharacterToolsCore.h
- src/ChatLink.cpp
- src/ChatLink.h
- src/Clears.cpp
- src/Clears.h
- src/ClearsPublicEpoch.h
- src/ClearsReset.h
- src/ClearsRotation.h
- src/Commerce.cpp
- src/Commerce.h
- src/CommerceCache.h
- src/CommerceMappingCore.h
- src/CommercePriceCore.h
- src/CompareView.cpp
- src/CompareView.h
- src/ComparisonRuntime.cpp
- src/ComparisonRuntime.h
- src/CompletionCache.h
- src/CompletionTheme.h
- src/ComponentBrowseCore.h
- src/ComponentGearEditCore.h
- src/ComponentNameOrigin.h
- src/ComposableGearPresentation.h
- src/ComposableLoadouts.cpp
- src/ComposableLoadouts.h
- src/ComposableSemantics.h
- src/ComposableView.cpp
- src/ComposableView.h
- src/ConnectionOwner.h
- src/DashboardGridCore.h
- src/DashboardGridImGui.h
- src/Database.cpp
- src/Database.h
- src/DatabaseLayout.h
- src/EditorLifecycle.h
- src/EntityMenuCore.h
- src/EquipmentChoiceCore.h
- src/EquipmentLayout.h
- src/EquipmentTabCore.h
- src/EventReminderCore.h
- src/ExternalResourceSafety.h
- src/FashionBrowseCore.h
- src/FashionLibrary.h
- src/FashionModel.h
- src/FashionUI.cpp
- src/FashionUI.h
- src/FastLoadUIState.h
- src/FontManager.cpp
- src/FontManager.h
- src/FontRenderScope.h
- src/FontResolve.h
- src/FractalCardLayout.h
- src/FractalScales.h
- src/GW2API.cpp
- src/GW2API.h
- src/GW2APILibrary.cpp
- src/GW2APILibraryState.h
- src/GW2APIMetadata.cpp
- src/GW2APIMetadataState.h
- src/GameMemory.h
- src/GameMemoryCore.h
- src/GearEditCore.h
- src/Geography.cpp
- src/Geography.h
- src/GroupBrowseCore.h
- src/HttpClient.cpp
- src/HttpClient.h
- src/HttpSafety.h
- src/IconManager.cpp
- src/IconManager.h
- src/InfusionMatchCore.h
- src/InfusionTotalsCore.h
- src/InfusionTotalsView.cpp
- src/InfusionTotalsView.h
- src/InventoryGroupCore.h
- src/InventoryNavigationTypes.h
- src/InventoryPhysicalCore.h
- src/InventorySearchCore.h
- src/InventoryShortcutArtwork.h
- src/InventorySource.h
- src/InventoryView.cpp
- src/ItemDefinitionCore.h
- src/ItemDefinitionTypes.h
- src/ItemMetadataCache.h
- src/ItemMetadataOwner.h
- src/ItemPresentation.cpp
- src/ItemPresentation.h
- src/ItemStartupProjection.h
- src/LibraryBackup.h
- src/LibraryBackupUI.cpp
- src/LibraryBackupUI.h
- src/LibraryDraft.cpp
- src/LibraryDraft.h
- src/LibraryEditorPresentation.cpp
- src/LibraryEditorPresentation.h
- src/LibraryHost.h
- src/LibraryModeFilter.h
- src/LibraryView.cpp
- src/LibraryView.h
- src/LoadoutAlertCore.h
- src/MarketAcquisitionCore.h
- src/MarketStore.cpp
- src/MarketStore.h
- src/MetaBattleImport.h
- src/NativeAccountCredentials.cpp
- src/NativeAccountCredentials.h
- src/NativeAccounts.cpp
- src/NativeAccounts.h
- src/NativeInventoryCore.h
- src/NativeInventoryStore.cpp
- src/NativeInventoryStore.h
- src/NativeLibrary.cpp
- src/NativeLibrary.h
- src/NativeLibraryCodec.h
- src/NativeLibraryEditing.cpp
- src/NativeLibraryEditing.h
- src/NativeLibraryPortable.h
- src/NativeLibrarySchema.cpp
- src/NativeLibrarySchema.h
- src/NativeLibraryStore.cpp
- src/NativeLibraryStore.h
- src/NativeProgress.h
- src/NativeProgressCore.h
- src/NavigationHistory.h
- src/NavigationUI.cpp
- src/NavigationUI.h
- src/ObservationTime.h
- src/OwnedSkins.cpp
- src/OwnedSkins.h
- src/PetOwnership.h
- src/PrivateAccountAcquisition.h
- src/PrivateObservationCore.h
- src/PrivateObservations.h
- src/ProfessionMetadataCore.h
- src/ProfessionMetadataTypes.h
- src/PublicCacheSchema.cpp
- src/PublicCacheSchema.h
- src/PublicCatalog.h
- src/PublicCatalogCache.cpp
- src/PublicCatalogCache.h
- src/PublicCurrencyOwner.h
- src/PublicCurrencyStore.h
- src/PublicDatabaseIdentity.h
- src/PublicItemFields.h
- src/PublicReferenceTypes.h
- src/PublicRetry.h
- src/PublicSeedBootstrap.h
- src/PublicSeedCatalogs.h
- src/PublicSeedGroups.h
- src/PublicSeedImport.cpp
- src/PublicSeedImport.h
- src/PublicSeedItems.h
- src/PublicSeedReferences.h
- src/PublicSeedRuntime.cpp
- src/PublicSeedRuntime.h
- src/PublicSeedStage.h
- src/PublicSeedValidation.cpp
- src/PublicSeedValidation.h
- src/PublicSourceRows.h
- src/RaidChipWidths.h
- src/RaidEncounterCatalog.h
- src/RecordSelectionCore.h
- src/ReferenceExtras.h
- src/ReferenceMetadataCache.cpp
- src/ReferenceMetadataCache.h
- src/ReferenceObservation.cpp
- src/ReferenceObservation.h
- src/ReferenceScope.h
- src/ReferenceStartupProjection.h
- src/RefreshEngine.h
- src/RefreshPolicy.h
- src/RefreshPrimitives.h
- src/RefreshProgress.h
- src/RefreshStatusCore.h
- src/RefreshUI.h
- src/RepositoryTiming.h
- src/RepositoryWorker.h
- src/RetrievalPreferences.h
- src/RevisionSnapshot.h
- src/SearchCore.h
- src/SectionLayout.h
- src/SectionRefresh.h
- src/SeedArchive.cpp
- src/SeedArchive.h
- src/SeedChecksum.h
- src/SeedFileValidation.h
- src/SettingsStore.cpp
- src/SettingsStore.h
- src/SettingsView.cpp
- src/SettingsView.h
- src/SharedPresentation.cpp
- src/ShoppingAcquisitionCore.h
- src/SkillEditCore.cpp
- src/SkillEditCore.h
- src/SkillEditTypes.h
- src/SkillFlagEvidence.h
- src/SkinBrowserCore.h
- src/SkinCache.cpp
- src/SkinCache.h
- src/SkinCategoryIndex.h
- src/SkinDataCache.h
- src/SkinFilters.h
- src/SkinOwnershipCache.cpp
- src/SkinSearchCore.h
- src/SkinventoryStartupProjection.h
- src/SkinventoryView.cpp
- src/SkinventoryView.h
- src/SnowCrowsImport.h
- src/SourceRefreshCore.h
- src/SpecDescriptions.h
- src/SplitPanelCore.h
- src/StartupCoordinator.h
- src/StartupPersonalCore.h
- src/StatisticsCore.h
- src/StatisticsDashboard.h
- src/StatisticsDashboardImGui.h
- src/StatisticsMosaic.h
- src/StatisticsMosaicImGui.h
- src/StatisticsMosaicSettings.h
- src/StatisticsView.cpp
- src/StatisticsView.h
- src/StoragePaths.h
- src/StrikeDisplayName.h
- src/StrikePicker.h
- src/TooltipCore.cpp
- src/TooltipCore.h
- src/UIContentMeasurement.h
- src/UIContentMeasurementImGui.h
- src/UIControlTypes.h
- src/UIControls.cpp
- src/UIControls.h
- src/UiCallbackInbox.h
- src/UntrustedInput.h
- src/VaultAssistance.h
- src/VaultAssistanceUI.h
- src/VaultObjectiveFacts.h
- src/VaultReminderUI.h
- src/VisibleItemDemand.h
- src/WeaponSkillConditional.cpp
- src/WeaponSkillPresentation.h
- src/WeaponSkillResolution.cpp
- src/WeaponSkillResolution.h
- src/WeaponSkillRuntime.h
- src/WeeklyRaidModifiers.h
- src/WikiAcquisition.h
- src/WikiArtworkCore.h
- src/WikiCacheOwner.cpp
- src/WikiCacheSchema.cpp
- src/WikiCacheSchema.h
- src/WikiConsumerParser.h
- src/WikiConsumerRuntime.h
- src/WikiConsumerStore.h
- src/WikiCostQualification.h
- src/WikiDatabase.h
- src/WikiEventCache.h
- src/WikiEventCore.h
- src/WikiEventInterpreter.cpp
- src/WikiEventInterpreter.h
- src/WikiEventPhaseIdentities.inc
- src/WikiEventRuntime.h
- src/WikiEventSchema.cpp
- src/WikiEventSchema.h
- src/WikiEventStore.cpp
- src/WikiEventStore.h
- src/WikiFreshness.h
- src/WikiIdentityQualification.h
- src/WikiImage.cpp
- src/WikiImage.h
- src/WikiMetadataCache.h
- src/WikiPreviewStore.h
- src/WikiQualification.h
- src/WikiReferenceParser.cpp
- src/WikiReferenceQuery.h
- src/WikiReferenceStore.cpp
- src/WikiReferenceStore.h
- src/WikiRotationCache.h
- src/WikiRotationCore.h
- src/WikiRotationStore.h
- src/WikiSeed.cpp
- src/WikiSeed.h
- src/WikiSeedStartup.h
- src/WikiSkinDescription.h
- src/WikiStartupReferences.h
- src/WikiVaultFactCache.h
- src/WikiVaultFactStore.h
- src/dllmain.cpp

Additional indexed test, include, tool and build input paths:
- .github/ISSUE_TEMPLATE/bug_report.yml
- .github/ISSUE_TEMPLATE/feature_request.yml
- .github/dependabot.yml
- .github/workflows/ci-toolchain.yml
- .github/workflows/dependencies.yml
- .github/workflows/geography-qualification.yml
- .github/workflows/public-seed-candidate.yml
- .github/workflows/skill-icon-research.yml
- .github/workflows/stage-companion-artwork.yml
- .github/workflows/wiki-identity-promotion.yml
- .github/workflows/wiki-seed-candidate.yml
- .github/workflows/windows-dll.yml
- AlterEgo.def
- CMakeLists.txt
- cmake/ArenaNetSeedTargets.cmake
- cmake/DataCore.cmake
- cmake/RuntimeDataCore.cmake
- cmake/RuntimeTargets.cmake
- cmake/RuntimeTests.cmake
- cmake/SQLite.cmake
- cmake/SeedTargets.cmake
- cmake/SeedTransport.cmake
- cmake/WikiDataCore.cmake
- cmake/WikiSeedTargets.cmake
- include/BuildInfo.h
- include/HoardAndSeekAPI.h
- include/nexus/Nexus.h
- tests/BoundedWait.h
- tests/CMakeLists.txt
- tests/LegacyMosaicSettings.h
- tests/ScratchDirectory.h
- tests/WikiReferenceFixtures.h
- tests/achievement_names.cpp
- tests/artwork_index.cpp
- tests/artwork_pipeline.cpp
- tests/ascended_stat_names.cpp
- tests/auto_refresh_policy.cpp
- tests/auto_refresh_tracker.cpp
- tests/background_workers.cpp
- tests/build_compare_core.cpp
- tests/build_group_order.cpp
- tests/build_relay_policy.cpp
- tests/callback_lifetime.cpp
- tests/character_request.cpp
- tests/chat_link_entities.cpp
- tests/clears_rotation.cpp
- tests/composable_backup.cpp
- tests/composable_gear_presentation.cpp
- tests/composable_loadouts.cpp
- tests/dashboard_grid.cpp
- tests/dashboard_grid_imgui.cpp
- tests/database_core.cpp
- tests/equipment_choice_core.cpp
- tests/equipment_tab_core.cpp
- tests/fashion_library.cpp
- tests/font_resolve_test.cpp
- tests/gear_edit_core.cpp
- tests/infusion_match_core.cpp
- tests/infusion_totals.cpp
- tests/library_backup.cpp
- tests/native_editing.cpp
- tests/native_inventory.cpp
- tests/native_library.cpp
- tests/native_migration.cpp
- tests/native_portable.cpp
- tests/navigation_history.cpp
- tests/public_seed_regression.cpp
- tests/public_seed_regression.h
- tests/raid_chip_widths.cpp
- tests/reference_initialization.cpp
- tests/section_refresh.cpp
- tests/seed_transport.cpp
- tests/selector_context.cpp
- tests/skill_edit_core.cpp
- tests/skin_search.cpp
- tests/snowcrows_import.cpp
- tests/statistics_mosaic_imgui.cpp
- tests/strike_display_name.cpp
- tests/suite_main.cpp.in
- tests/untrusted_fuzz.cpp
- tests/vault_assistance.cpp
- tests/wiki_reference.cpp
- tests/wiki_seed_regression.cpp
- tools/anet_seed_difference.h
- tools/anet_seed_refresh.cpp
- tools/anet_seed_refresh.h
- tools/audit_skill_icons.py
- tools/benchmark_artwork_index.py
- tools/benchmark_reference_initialization.py
- tools/benchmark_sqlite.py
- tools/build_decomposition_metrics.py
- tools/build_metrics.py
- tools/build_scenarios.py
- tools/check_action_runtime.py
- tools/classify_seed_dependencies.py
- tools/collect_wiki_d1_evidence.ps1
- tools/dependency_inventory.py
- tools/dependency_vex.py
- tools/fetch_item_ids.py
- tools/gen_ae_icon.py
- tools/gen_qa_alert.py
- tools/generate_embedded_icons.py
- tools/geography_qualification.py
- tools/probe_snowcrows.py
- tools/probe_weapon_reference.py
- tools/public_seed_cli.cpp
- tools/public_seed_cli.h
- tools/public_seed_http.h
- tools/public_seed_items.cpp
- tools/public_seed_runner.h
- tools/publish_seed_release.sh
- tools/report_dll_size.py
- tools/reuse_d2_seed_pair.py
- tools/scrape_wiki_ids.py
- tools/seed_archive.py
- tools/seed_candidate_stage.h
- tools/seed_difference_report.h
- tools/seed_publication_verify.py
- tools/seed_refresh_evidence.h
- tools/stage_companion_icons.py
- tools/test_build_metrics.py
- tools/test_check_action_runtime.py
- tools/test_classify_seed_dependencies.py
- tools/test_dependency_vex.py
- tools/test_seed_archive.py
- tools/test_seed_publication.py
- tools/test_wiki_production_cycle.py
- tools/test_wiki_resources.py
- tools/test_wiki_seed_schedule.py
- tools/update_embedded_icons.py
- tools/vendor_sqlite.py
- tools/verify_build_version.py
- tools/verify_embedded_icons.py
- tools/wiki_auth_probe.py
- tools/wiki_checkpoint_action/action.yml
- tools/wiki_checkpoint_restore.py
- tools/wiki_event_tool.cpp
- tools/wiki_production_cycle.py
- tools/wiki_resources.py
- tools/wiki_seed_cli.cpp
- tools/wiki_seed_cli.h
- tools/wiki_seed_collection_journal.h
- tools/wiki_seed_http.h
- tools/wiki_seed_main.cpp
- tools/wiki_seed_remote_checkpoint.h
- tools/wiki_seed_retry.h
- tools/wiki_seed_schedule.py
- tools/wiki_vendor_partition.h
