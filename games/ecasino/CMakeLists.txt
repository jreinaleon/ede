# SPDX-License-Identifier: GPL-2.0-or-later
# eCasino (ecasino): card game against the computer

ede_game_executable(
    NAME ecasino
    SOURCES main.cpp casino.cpp solitaire.cpp solitaire_window.cpp
    DATA_SUBDIR ecasino
)

target_compile_definitions(ecasino PRIVATE
    ECASINO_LOCALEDIR="${CMAKE_INSTALL_FULL_LOCALEDIR}")

install(DIRECTORY cards help
    DESTINATION share/ede-games/ecasino
    PATTERN "Makefile*" EXCLUDE)

ede_game_translations(DOMAIN ecasino DIR locale)

ede_game_test(
    NAME solitaire_test
    SOURCES tests/solitaire_test.cpp solitaire.cpp
    INCLUDE ${CMAKE_CURRENT_SOURCE_DIR}
)

install(FILES ecasino.desktop DESTINATION share/applications)
