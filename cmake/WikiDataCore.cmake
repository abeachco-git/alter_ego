# Canonical Wiki reference owner, reusable by runtime and future host seed.
# No runtime worker, account, library, artwork, transport or UI sources.
include_guard(GLOBAL)
include("${CMAKE_CURRENT_LIST_DIR}/DataCore.cmake")
add_library(ae_wiki_data_core STATIC
    "${AE_DATA_ROOT}/src/WikiCacheSchema.cpp"
    "${AE_DATA_ROOT}/src/WikiEventSchema.cpp"
    "${AE_DATA_ROOT}/src/WikiEventInterpreter.cpp"
    "${AE_DATA_ROOT}/src/WikiEventStore.cpp"
    "${AE_DATA_ROOT}/src/WikiSeed.cpp"
    "${AE_DATA_ROOT}/src/WikiReferenceStore.cpp"
    "${AE_DATA_ROOT}/src/WikiReferenceParser.cpp")
ae_configure_data_core(ae_wiki_data_core)
target_link_libraries(ae_wiki_data_core PUBLIC ae_data_core)
