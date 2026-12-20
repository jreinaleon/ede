# SPDX-License-Identifier: GPL-2.0-or-later
# eQubix (equbix): four-in-a-row in 3D

ede_game_executable(
    NAME equbix
    SOURCES main.cpp game.cpp view.cpp
)

target_compile_definitions(equbix PRIVATE
    EQUBIX_LOCALEDIR="${CMAKE_INSTALL_FULL_LOCALEDIR}")

ede_game_translations(DOMAIN equbix DIR locale)

install(FILES equbix.desktop DESTINATION share/applications)
