# SPDX-License-Identifier: GPL-3.0-or-later
# deckcast-label: the Label program.

add_executable(deckcast-label WIN32 MACOSX_BUNDLE main.cpp)
target_link_libraries(deckcast-label PRIVATE label::app)
set_target_properties(deckcast-label PROPERTIES OUTPUT_NAME deckcast-label)
dc_set_warnings(deckcast-label)
if(MSVC)
  # The program starts at main() on Windows too.
  target_link_options(deckcast-label PRIVATE /ENTRY:mainCRTStartup)
endif()
