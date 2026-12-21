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

target_compile_definitions(echess PRIVATE
    ECHESS_LOCALEDIR="${CMAKE_INSTALL_FULL_LOCALEDIR}")

ede_game_translations(DOMAIN echess DIR locale)
