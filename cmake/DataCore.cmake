# Canonical portable C++ data library. Host seeder/tests and Windows addon
# each build their own static archive for the target platform.
# No Nexus, ImGui, transport orchestration or seed executable sources.
include_guard(GLOBAL)
include("${CMAKE_CURRENT_LIST_DIR}/SQLite.cmake")
set(AE_DATA_ROOT "${CMAKE_CURRENT_LIST_DIR}/..")
add_library(ae_data_core STATIC
    "${AE_DATA_ROOT}/src/Database.cpp"
    "${AE_DATA_ROOT}/src/PublicCacheSchema.cpp"
    "${AE_DATA_ROOT}/src/Geography.cpp"
    "${AE_DATA_ROOT}/src/WikiEventInterpreter.cpp"
    "${AE_DATA_ROOT}/src/WikiEventStore.cpp"
    "${AE_DATA_ROOT}/src/AccountCacheSchema.cpp"
    "${AE_DATA_ROOT}/src/NativeLibrarySchema.cpp"
    "${AE_DATA_ROOT}/src/MarketStore.cpp"
    "${AE_DATA_ROOT}/src/SettingsStore.cpp"
    "${AE_DATA_ROOT}/src/CharacterIdentityStore.cpp"
    "${AE_DATA_ROOT}/src/CacheDatabase.cpp"
    "${AE_DATA_ROOT}/src/AdditionalCatalogStore.cpp"
    "${AE_DATA_ROOT}/src/ReferenceMetadataCache.cpp"
    "${AE_DATA_ROOT}/src/PublicCatalogCache.cpp"
    "${AE_DATA_ROOT}/src/ChatLink.cpp"
    "${AE_DATA_ROOT}/src/NativeLibrary.cpp"
    "${AE_DATA_ROOT}/src/NativeLibraryStore.cpp"
    "${AE_DATA_ROOT}/src/AchievementDefinitionCore.cpp"
    "${AE_DATA_ROOT}/src/AchievementCatalogCache.cpp"
    "${AE_DATA_ROOT}/src/PublicSeedValidation.cpp"
    "${AE_DATA_ROOT}/src/PublicSeedImport.cpp")
target_include_directories(ae_data_core PUBLIC "${AE_DATA_ROOT}/lib")
target_compile_features(ae_data_core PUBLIC cxx_std_17)
target_link_libraries(ae_data_core PUBLIC ae_sqlite)
if(WIN32)
    target_compile_options(ae_data_core PRIVATE -ffunction-sections -fdata-sections)
else()
    # Preserve native regression warnings and assertions for formerly
    # directly compiled repository and codec sources.
    target_compile_options(ae_data_core PRIVATE -Wall -Wextra -Werror -pedantic -UNDEBUG)
    set_target_properties(ae_data_core PROPERTIES CXX_EXTENSIONS OFF)
endif()
