# SPDX-License-Identifier: GPL-2.0-or-later
# eSudoku (esudoku): sudoku with a generator that makes puzzles with one solution

ede_game_executable(
    NAME esudoku
    SOURCES main.cpp sudoku.cpp
)

install(FILES esudoku.desktop DESTINATION share/applications)

ede_game_test(
    NAME sudoku_test
    SOURCES tests/sudoku_test.cpp sudoku.cpp
    INCLUDE ${CMAKE_CURRENT_SOURCE_DIR}
)

target_compile_definitions(esudoku PRIVATE
    ESUDOKU_LOCALEDIR="${CMAKE_INSTALL_FULL_LOCALEDIR}")

ede_game_translations(DOMAIN esudoku DIR locale)
