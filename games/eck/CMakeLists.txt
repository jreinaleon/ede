# SPDX-License-Identifier: GPL-2.0-or-later
# eColourKiller (eck)

ede_game_executable(
    NAME eck
    SOURCES main.cpp Board.cpp
    DATA_SUBDIR eck
    DATA images/desktop.gif
)

install(FILES eck.desktop DESTINATION share/applications)
