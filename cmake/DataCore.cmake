# Canonical portable public/shared C++ data library. The public seed CLI
# consumes this archive only; runtime-only owners live in RuntimeDataCore.
# No Nexus, ImGui, transport orchestration or seed executable sources.
include_guard(GLOBAL)
include("${CMAKE_CURRENT_LIST_DIR}/SQLite.cmake")
set(AE_DATA_ROOT "${CMAKE_CURRENT_LIST_DIR}/..")
add_library(ae_data_core STATIC
    "${AE_DATA_ROOT}/src/Database.cpp"
    "${AE_DATA_ROOT}/src/ChatLink.cpp"
    "${AE_DATA_ROOT}/src/PublicCacheSchema.cpp"
    "${AE_DATA_ROOT}/src/Geography.cpp"
    "${AE_DATA_ROOT}/src/WikiEventInterpreter.cpp"
    "${AE_DATA_ROOT}/src/WikiEventStore.cpp"
    "${AE_DATA_ROOT}/src/AdditionalCatalogStore.cpp"
    "${AE_DATA_ROOT}/src/ReferenceMetadataCache.cpp"
    "${AE_DATA_ROOT}/src/ReferenceObservation.cpp"
    "${AE_DATA_ROOT}/src/WeaponSkillResolution.cpp"
    "${AE_DATA_ROOT}/src/WeaponSkillConditional.cpp"
    "${AE_DATA_ROOT}/src/PublicCatalogCache.cpp"
    "${AE_DATA_ROOT}/src/AchievementDefinitionCore.cpp"
    "${AE_DATA_ROOT}/src/AchievementCatalogCache.cpp"
    "${AE_DATA_ROOT}/src/PublicSeedValidation.cpp"
    "${AE_DATA_ROOT}/src/PublicSeedImport.cpp")
function(ae_configure_data_core target)
    target_include_directories(${target} PUBLIC "${AE_DATA_ROOT}/lib")
    target_compile_features(${target} PUBLIC cxx_std_17)
    target_link_libraries(${target} PUBLIC ae_sqlite)
    if(WIN32)
        target_compile_options(${target} PRIVATE -ffunction-sections -fdata-sections)
    else()
        # Preserve native regression warnings and assertions for formerly
        # directly compiled repository and codec sources.
        target_compile_options(${target} PRIVATE -Wall -Wextra -Werror -pedantic -UNDEBUG)
        set_target_properties(${target} PROPERTIES CXX_EXTENSIONS OFF)
    endif()
endfunction()
ae_configure_data_core(ae_data_core)
