# SPDX-License-Identifier: GPL-3.0-or-later
# deckcast-label: the Label program.

add_executable(deckcast-label WIN32 MACOSX_BUNDLE main.cpp)
target_link_libraries(deckcast-label PRIVATE label::app)
set_target_properties(deckcast-label PROPERTIES OUTPUT_NAME deckcast-label)
dc_set_warnings(deckcast-label)

# The About data: the version, the repository, the licence text and the third-party components with their notices.
# See external/core/docs/about.md.
dc_add_about(deckcast-label
  FUNCTION label::app::about_info
  PRODUCT "DeckCast Label"
  VERSION ${PROJECT_VERSION}
  DESCRIPTION "Music tag editor"
  REPOSITORY https://github.com/deckcast/label
  LICENSE GPL-3.0-or-later
  LICENSE_FILE ${PROJECT_SOURCE_DIR}/LICENSE)
# The app icon in the program file, the app bundle and the Linux menu. See external/core/docs/app-icons.md.
dc_add_app_icon(deckcast-label
  PRODUCT label
  VERSION ${PROJECT_VERSION}
  COMMENT "Music tag editor")
# The audio files in the "Open with" list of the file manager. See external/core/docs/file-types.md.
dc_add_file_types(deckcast-label
  FILE file_types.json
  FUNCTION label::app::file_types
  PRODUCT label
  COMMENT "Music tag editor"
  MULTIPLE)
if(MSVC)
  # The program starts at main() on Windows too.
  target_link_options(deckcast-label PRIVATE /ENTRY:mainCRTStartup)
endif()
