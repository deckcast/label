# SPDX-License-Identifier: GPL-3.0-or-later
# label_model: the files, their tags, the edits, the format strings and the conversions of Label. No UI.

label_add_library(model
  SOURCES
    src/convert.cpp
    src/fields.cpp
    src/format.cpp
    src/library_link.cpp
    src/picture.cpp
    src/session.cpp
    src/text.cpp
  DEPS
    deckcast::base
    deckcast::tags
    deckcast::db
    deckcast::library
  PRIVATE_DEPS
    deckcast::exchange
  TESTS
    tests/convert_test.cpp
    tests/fields_test.cpp
    tests/format_test.cpp
    tests/library_link_test.cpp
    tests/picture_test.cpp
    tests/session_test.cpp
    tests/text_test.cpp
  TEST_DEPS
    deckcast::formats
  BENCHMARKS
    bench/model_bench.cpp
  BENCH_DEPS
    deckcast::formats)

if(TARGET label_model_tests)
  # The text helpers are private to the library. Their tests include the private header.
  target_include_directories(label_model_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
endif()
