# SPDX-License-Identifier: GPL-3.0-or-later
# label_app: the views of Label with the dc_app frame and the dc_ui toolkit. The program in app/ opens them in a native window.

label_add_library(app
  SOURCES
    src/file_table.cpp
    src/main_view.cpp
  DEPS
    label::model
    deckcast::app
    deckcast::ui
  TESTS
    tests/file_table_test.cpp
    tests/main_view_test.cpp
  TEST_DEPS
    deckcast::formats)

if(TARGET label_app_tests)
  target_include_directories(label_app_tests PRIVATE ${PROJECT_SOURCE_DIR}/libs/model/tests)
  target_compile_definitions(label_app_tests PRIVATE LABEL_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/golden")
endif()
