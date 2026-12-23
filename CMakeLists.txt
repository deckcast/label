# SPDX-License-Identifier: GPL-3.0-or-later
# Top-level build file for DeckCast Label, the tag editor of the DeckCast suite.
cmake_minimum_required(VERSION 3.25)

project(deckcast-label
  VERSION 0.1.0
  DESCRIPTION "DeckCast Label: the music tag editor of the DeckCast suite"
  LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# The shared presets of core set the defaults of these options (cmake/presets/app-presets.json).
include(external/core/cmake/AppOptions.cmake)
dc_app_option(LABEL_BUILD_TESTS TESTS "Build the Label GoogleTest executables" ON)
dc_app_option(LABEL_BUILD_BENCHMARKS BENCHMARKS "Build the Label Google Benchmark executables" OFF)
dc_app_option(LABEL_BUILD_APP APP "Build the Label program (needs the dc_ui toolkit)" ON)
option(DC_FETCH_DEPS "Download missing dependencies with FetchContent (for builds without vcpkg)" OFF)
option(DC_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

# Core comes from the external/core submodule. DC_LIBRARIES selects the core libraries that Label uses, so core
# finds only their third-party libraries. Core builds no tests, benchmarks or examples here, and no FFmpeg.
# EXCLUDE_FROM_ALL builds only the core targets that Label links.
if(LABEL_BUILD_APP)
  set(DC_LIBRARIES "tags;library;exchange;ui;app" CACHE STRING "" FORCE)
else()
  set(DC_LIBRARIES "tags;library;exchange" CACHE STRING "" FORCE)
endif()
set(DC_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(DC_BUILD_BENCHMARKS OFF CACHE BOOL "" FORCE)
set(DC_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(DC_WITH_FFMPEG OFF CACHE BOOL "" FORCE)
set(DC_BUILD_UI ${LABEL_BUILD_APP} CACHE BOOL "" FORCE)
if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/external/core/CMakeLists.txt")
  message(FATAL_ERROR "external/core is empty. Run: git submodule update --init")
endif()
add_subdirectory(external/core EXCLUDE_FROM_ALL)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake" "${CMAKE_CURRENT_SOURCE_DIR}/external/core/cmake")
include(Warnings)
include(LabelDependencies)
include(LabelLibrary)

if(LABEL_BUILD_TESTS)
  enable_testing()
  include(GoogleTest)
endif()

add_subdirectory(libs/model)
if(LABEL_BUILD_APP)
  add_subdirectory(libs/app)
  add_subdirectory(app)
endif()
