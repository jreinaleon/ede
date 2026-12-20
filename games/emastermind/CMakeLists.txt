# SPDX-License-Identifier: GPL-2.0-or-later
# eMaster Mind (emastermind): find the secret colour code

ede_game_executable(
    NAME emastermind
    SOURCES main.cpp mastermind.cpp
)

target_compile_definitions(emastermind PRIVATE
    EMASTERMIND_LOCALEDIR="${CMAKE_INSTALL_FULL_LOCALEDIR}")

ede_game_translations(DOMAIN emastermind DIR locale)

install(FILES emastermind.desktop DESTINATION share/applications)
