# Configure one host acquisition workload. Both can link the canonical portable
# Data Core. Runtime CMake never enters these target definitions.
set(AE_SEED_SOURCE "anet" CACHE STRING "Host seed acquisition source (anet or wiki)")
set_property(CACHE AE_SEED_SOURCE PROPERTY STRINGS anet wiki)
if(AE_SEED_SOURCE STREQUAL "anet")
    include("${CMAKE_CURRENT_LIST_DIR}/ArenaNetSeedTargets.cmake")
elseif(AE_SEED_SOURCE STREQUAL "wiki")
    include("${CMAKE_CURRENT_LIST_DIR}/WikiSeedTargets.cmake")
else()
    message(FATAL_ERROR "Unknown host seed source: ${AE_SEED_SOURCE}")
endif()
