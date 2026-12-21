# SPDX-License-Identifier: GPL-2.0-or-later
# eMines (emines): minesweeper

ede_game_executable(
    NAME emines
    SOURCES main.cpp minefield.cpp
)

install(FILES emines.desktop DESTINATION share/applications)

ede_game_test(
    NAME minefield_test
    SOURCES tests/minefield_test.cpp minefield.cpp
    INCLUDE ${CMAKE_CURRENT_SOURCE_DIR}
)

target_compile_definitions(emines PRIVATE
    EMINES_LOCALEDIR="${CMAKE_INSTALL_FULL_LOCALEDIR}")

ede_game_translations(DOMAIN emines DIR locale)
