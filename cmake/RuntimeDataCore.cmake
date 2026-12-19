# Portable runtime-only repository extension of the canonical Data Core.
# No duplicate source, schemas or SQLite owner. Never included by seed-only CMake.
include_guard(GLOBAL)
include("${CMAKE_CURRENT_LIST_DIR}/WikiDataCore.cmake")
add_library(ae_runtime_data_core STATIC
    "${AE_DATA_ROOT}/src/WikiCacheOwner.cpp"
    "${AE_DATA_ROOT}/src/AccountCacheSchema.cpp"
    "${AE_DATA_ROOT}/src/AccountCacheRevision2.cpp"
    "${AE_DATA_ROOT}/src/NativeLibrarySchema.cpp"
    "${AE_DATA_ROOT}/src/MarketStore.cpp"
    "${AE_DATA_ROOT}/src/SettingsStore.cpp"
    "${AE_DATA_ROOT}/src/DashboardGridCore.cpp"
    "${AE_DATA_ROOT}/src/RefreshStatusCore.cpp"
    "${AE_DATA_ROOT}/src/CharacterIdentityStore.cpp"
    "${AE_DATA_ROOT}/src/CharacterActivity.cpp"
    "${AE_DATA_ROOT}/src/CacheDatabase.cpp"
    "${AE_DATA_ROOT}/src/ArtworkIndex.cpp"
    "${AE_DATA_ROOT}/src/ComposableLoadouts.cpp"
    "${AE_DATA_ROOT}/src/ComposableNames.cpp"
    "${AE_DATA_ROOT}/src/ComposableInterchange.cpp"
    "${AE_DATA_ROOT}/src/ComposableSkillCompatibility.cpp"
    "${AE_DATA_ROOT}/src/SkillEditCore.cpp"
    "${AE_DATA_ROOT}/src/NativeLibrary.cpp"
    "${AE_DATA_ROOT}/src/NativeLibraryCodec.cpp"
    "${AE_DATA_ROOT}/src/LibraryBackup.cpp"
    "${AE_DATA_ROOT}/src/NativeLibraryEditing.cpp"
    "${AE_DATA_ROOT}/src/NativeInventoryStore.cpp"
    "${AE_DATA_ROOT}/src/NativeInventoryCore.cpp"
    "${AE_DATA_ROOT}/src/PrivateObservations.cpp"
    "${AE_DATA_ROOT}/src/NativeLibraryStore.cpp"
    "${AE_DATA_ROOT}/src/SkinOwnershipCache.cpp")
ae_configure_data_core(ae_runtime_data_core)
target_link_libraries(ae_runtime_data_core PUBLIC ae_data_core ae_wiki_data_core)
