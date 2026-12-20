# SPDX-License-Identifier: GPL-2.0-or-later
# eChess (echess): chess against the computer

ede_game_executable(
    NAME echess
    SOURCES main.cpp chess.cpp engine.cpp book.cpp
)

install(FILES echess.desktop DESTINATION share/applications)

ede_game_test(
    NAME chess_test
    SOURCES tests/chess_test.cpp chess.cpp engine.cpp book.cpp
    INCLUDE ${CMAKE_CURRENT_SOURCE_DIR}
)
