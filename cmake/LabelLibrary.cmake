# SPDX-License-Identifier: GPL-3.0-or-later
# Helper that adds one Label library, its tests and its benchmarks.

# label_add_library(<name> SOURCES <files...> [DEPS <targets...>] [PRIVATE_DEPS <targets...>]
#                   [TESTS <files...>] [TEST_DEPS <targets...>] [TEST_LABEL <label>]
#                   [BENCHMARKS <files...>] [BENCH_DEPS <targets...>])
# Makes the target label_<name> and the alias label::<name>. When LABEL_BUILD_TESTS is ON, it makes the test
# executable label_<name>_tests. When LABEL_BUILD_BENCHMARKS is ON, it makes the Google Benchmark executable
# label_<name>_bench. TEST_LABEL is the ctest label of the tests (default: unit).
function(label_add_library name)
  cmake_parse_arguments(ARG "" "TEST_LABEL" "SOURCES;DEPS;PRIVATE_DEPS;TESTS;TEST_DEPS;BENCHMARKS;BENCH_DEPS" ${ARGN})
  set(target label_${name})
  if(NOT ARG_TEST_LABEL)
    set(ARG_TEST_LABEL unit)
  endif()

  add_library(${target} ${ARG_SOURCES})
  add_library(label::${name} ALIAS ${target})
  target_include_directories(${target}
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
  target_compile_features(${target} PUBLIC cxx_std_20)
  target_link_libraries(${target} PUBLIC ${ARG_DEPS} PRIVATE ${ARG_PRIVATE_DEPS})
  dc_set_warnings(${target})

  if(LABEL_BUILD_TESTS AND ARG_TESTS)
    add_executable(${target}_tests ${ARG_TESTS})
    target_link_libraries(${target}_tests PRIVATE ${target} ${ARG_TEST_DEPS} GTest::gtest_main)
    dc_set_warnings(${target}_tests)
    gtest_discover_tests(${target}_tests PROPERTIES LABELS ${ARG_TEST_LABEL} DISCOVERY_TIMEOUT 60)
  endif()

  if(LABEL_BUILD_BENCHMARKS AND ARG_BENCHMARKS)
    add_executable(${target}_bench ${ARG_BENCHMARKS})
    target_link_libraries(${target}_bench PRIVATE ${target} ${ARG_BENCH_DEPS} benchmark::benchmark_main)
    dc_set_warnings(${target}_bench)
  endif()
endfunction()
