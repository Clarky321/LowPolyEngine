cmake_minimum_required(VERSION 3.25)

# C is needed for the generated GLAD loader (third_party/glad) and for Raven
# (third_party/raven), both compiled as their own libraries.
project(LowPolyEngine
    VERSION 0.1.0
    DESCRIPTION "Low-poly 3D engine and editor"
    LANGUAGES C CXX)

# C++20 without compiler extensions (AGENTS.md section 2).
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Source files are UTF-8. Without this MSVC reads them in the system code page
# (e.g. CP1251), which silently corrupts non-ASCII string literals.
if(MSVC)
    add_compile_options(/utf-8)
endif()

option(LPE_BUILD_TESTS "Build the tests" ON)
option(LPE_BUILD_LEGACY_TESTS "Include the standalone engine and island-preview suites" OFF)
option(LPE_WARNINGS_AS_ERRORS "Treat compiler warnings as errors in first-party code" OFF)

# All executables of a configuration go to one folder (build/<preset>/bin/<Config>/
# with Visual Studio) so scripts/windows/run.bat can find them by target name.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(CompilerWarnings)
include(EmbedFiles)

# Before any add_subdirectory(): CMake then (re)writes the CTest files of every
# directory, so tests removed from a folder do not linger in existing build trees.
if(LPE_BUILD_TESTS)
    enable_testing()
endif()

add_subdirectory(third_party/glad)
add_subdirectory(third_party/imgui_backends)
add_subdirectory(third_party/stb_image)
add_subdirectory(third_party/stb_image_write)
# Raven, the editor's UI library: target `raven` from the vendored source (ADR 0026).
include(RavenDependency)
add_subdirectory(engine)
if(LPE_BUILD_TESTS AND NOT LPE_BUILD_LEGACY_TESTS)
    add_subdirectory(sandbox/island-preview EXCLUDE_FROM_ALL)
else()
    add_subdirectory(sandbox/island-preview)
endif()
# The editor (M5): lpe-editor on Raven (ADR 0019, ADR 0027).
add_subdirectory(editor)

if(LPE_BUILD_TESTS)
    add_subdirectory(tests)
endif()
