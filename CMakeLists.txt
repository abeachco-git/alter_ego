cmake_minimum_required(VERSION 3.20)

# Cross-compilation setup for Windows on Linux (must be before project()).
# Use the UCRT variant to match the upstream DLL runtime family. Do not switch
# to generic x86_64-w64-mingw32 (MSVCRT) for production builds.
set(CMAKE_SYSTEM_NAME Windows)
if(DEFINED ENV{AE_WINDOWS_TOOLCHAIN_PREFIX})
    set(AE_WINDOWS_TOOLCHAIN_PREFIX "$ENV{AE_WINDOWS_TOOLCHAIN_PREFIX}")
else()
    set(AE_WINDOWS_TOOLCHAIN_PREFIX x86_64-w64-mingw32ucrt)
endif()
set(CMAKE_C_COMPILER "${AE_WINDOWS_TOOLCHAIN_PREFIX}-gcc")
set(CMAKE_CXX_COMPILER "${AE_WINDOWS_TOOLCHAIN_PREFIX}-g++")
set(CMAKE_RC_COMPILER "${AE_WINDOWS_TOOLCHAIN_PREFIX}-windres")
# Set before any runtime data-core target is created (GCC 16 defaults to C++20).
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

project(AlterEgo VERSION 1.1.2)
enable_language(RC)

# Windows runtime entry point; native seed and tests configure independently.
include(cmake/RuntimeTargets.cmake)
