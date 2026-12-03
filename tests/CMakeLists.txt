cmake_minimum_required(VERSION 3.20)
# Standalone native host tests. Never use the Windows DLL cross-toolchain here.
project(AlterEgoRegression LANGUAGES C CXX)
include(../cmake/DataCore.cmake)
enable_testing()
option(AE_SEED_ONLY "Build and test the native public seed without Wiki tooling" OFF)
option(AE_RUNTIME_ONLY "Build ordinary runtime regressions without the seed CLI" OFF)
if(AE_SEED_ONLY AND AE_RUNTIME_ONLY)
    message(FATAL_ERROR "AE_SEED_ONLY and AE_RUNTIME_ONLY are mutually exclusive")
endif()
if(NOT AE_RUNTIME_ONLY)
    include(../cmake/SeedTargets.cmake)
endif()
if(NOT AE_SEED_ONLY)
    include(../cmake/RuntimeTests.cmake)
endif()

# The classifier uses independent temporary Git/CMake fixtures and up to two
# concurrent graph scans. Until every other fixture has been separately
# qualified, keep all other cases mutually exclusive, including the seed
# case on full dispatch. The classifier alone may overlap that serial lane.
if(NOT AE_SEED_ONLY)
    get_property(_ae_regression_cases DIRECTORY PROPERTY TESTS)
    foreach(_ae_case IN LISTS _ae_regression_cases)
        if(_ae_case STREQUAL "ci.seed_dependency_classifier")
            set_tests_properties("${_ae_case}" PROPERTIES PROCESSORS 2)
        else()
            set_tests_properties("${_ae_case}" PROPERTIES RESOURCE_LOCK ae_regression_fixtures)
        endif()
    endforeach()
endif()
