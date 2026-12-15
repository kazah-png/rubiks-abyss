# Rubik's Abyss - computational research platform for the 3x3x3 cube
cmake_minimum_required(VERSION 3.28)

project(
    rubiks_abyss
    VERSION 0.1.0
    DESCRIPTION "An autonomous computational research platform for the Rubik's Cube"
    HOMEPAGE_URL "https://github.com/kazah-png/rubiks-abyss"
    LANGUAGES C CXX
)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake/modules")
include(AbyssOptions)
include(AbyssWarnings)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

if(ABYSS_NATIVE_ARCH)
    include(CheckCXXCompilerFlag)
    check_cxx_compiler_flag("-march=native" ABYSS_HAS_MARCH_NATIVE)
    if(ABYSS_HAS_MARCH_NATIVE)
        add_compile_options(-march=native)
    endif()
endif()

# C++23 across the platform. MSVC needs /std:c++latest for std::expected-style
# library facilities as of Visual Studio 17.10+, other toolchains accept c++23.
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

include(GNUInstallDirs)
include(CTest)

add_subdirectory(core)
add_subdirectory(algorithms)
add_subdirectory(data)
add_subdirectory(discovery)
add_subdirectory(apps/cli)

if(ABYSS_BUILD_VISUAL)
    add_subdirectory(apps/visual)
endif()

add_subdirectory(tools)

if(ABYSS_BUILD_TESTS)
    add_subdirectory(tests)
endif()

if(ABYSS_BUILD_BENCH)
    add_subdirectory(benchmarks)
endif()

message(STATUS "Rubik's Abyss ${PROJECT_VERSION} | build type: ${CMAKE_BUILD_TYPE}")
message(STATUS "  tests: ${ABYSS_BUILD_TESTS} benchmarks: ${ABYSS_BUILD_BENCH} visual: ${ABYSS_BUILD_VISUAL}")
