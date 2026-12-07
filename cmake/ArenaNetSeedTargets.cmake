# Native seed-only targets and independent synthetic fixture. Shared public Data Core
# is configured by tests/CMakeLists.txt before entering this module.
add_library(ae_public_seed_cli STATIC ../tools/public_seed_cli.cpp ../tools/anet_seed_refresh.cpp)
target_link_libraries(ae_public_seed_cli PUBLIC ae_data_core)
add_executable(ae_public_seed_items ../tools/public_seed_items.cpp)
target_link_libraries(ae_public_seed_items PRIVATE ae_public_seed_cli)
add_executable(ae_public_seed_regression public_seed_regression.cpp)
target_link_libraries(ae_public_seed_regression PRIVATE ae_public_seed_cli)
option(AE_SEED_LIVE_HTTP "Build host-only native seed HTTP transport" OFF)
if(AE_SEED_LIVE_HTTP)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(AE_SEED_CURL REQUIRED IMPORTED_TARGET libcurl)
    target_link_libraries(ae_public_seed_cli PRIVATE PkgConfig::AE_SEED_CURL)
    target_compile_definitions(ae_public_seed_cli PRIVATE AE_SEED_LIVE_HTTP)
endif()
add_test(NAME persistence.public_seed_items COMMAND ae_public_seed_regression
    "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/public_seed.json" "${CMAKE_COMMAND}")
set_tests_properties(persistence.public_seed_items PROPERTIES TIMEOUT 120)
