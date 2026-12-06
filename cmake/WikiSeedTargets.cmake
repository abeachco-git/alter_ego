include("${CMAKE_CURRENT_LIST_DIR}/WikiDataCore.cmake")
add_library(ae_wiki_seed_commands STATIC ../tools/wiki_seed_cli.cpp)
target_link_libraries(ae_wiki_seed_commands PUBLIC ae_wiki_data_core)
add_executable(ae_wiki_seed ../tools/wiki_seed_main.cpp)
target_link_libraries(ae_wiki_seed PRIVATE ae_wiki_seed_commands)

option(AE_SEED_LIVE_HTTP "Build host-only native seed HTTP transport" OFF)
if(AE_SEED_LIVE_HTTP)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(AE_SEED_CURL REQUIRED IMPORTED_TARGET libcurl)
    target_link_libraries(ae_wiki_seed_commands PRIVATE PkgConfig::AE_SEED_CURL)
    target_compile_definitions(ae_wiki_seed_commands PRIVATE AE_SEED_LIVE_HTTP)
endif()
add_executable(ae_wiki_seed_regression wiki_seed_regression.cpp)
target_link_libraries(ae_wiki_seed_regression PRIVATE ae_wiki_seed_commands)
add_test(NAME persistence.wiki_seed COMMAND ae_wiki_seed_regression)


# End-to-end test links the actual runtime startup/archive adapter separately
# from the ordinary native seed dependency closure.
option(AE_WIKI_STARTUP_REGRESSION "Exercise startup import of a generated Wiki seed" OFF)
if(AE_WIKI_STARTUP_REGRESSION)
    include("${CMAKE_CURRENT_LIST_DIR}/SeedTransport.cmake")
    target_compile_definitions(ae_wiki_seed_regression PRIVATE AE_WIKI_STARTUP_REGRESSION)
    target_link_libraries(ae_wiki_seed_regression PRIVATE ae_seed_transport)
endif()
