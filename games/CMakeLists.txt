# SPDX-License-Identifier: GPL-2.0-or-later
#
# ede-games: small games for EDE, ported from eFLTK to FLTK 1.4.
#
# Build (uses the FLTK installed on the system):
#   cmake -S . -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo
#   cmake --build build
#   cmake --install build
#
# emame (a front end for xmame) is discarded and is not built.

cmake_minimum_required(VERSION 3.20)

# The series (x.y) is shared by all the EDE components; the third digit stays 0 here: this
# component does not use ede-core, which is where it is computed from git.
project(ede-games
    VERSION 2.99.0
    DESCRIPTION "Collection of games for the Equinox Desktop Environment"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(EDE_GAMES_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
option(EDE_GAMES_SANITIZERS "Build with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)

find_package(FLTK 1.4 CONFIG REQUIRED)
# optional: with ede-core the games follow the "rounded corners" setting
find_package(ede-core QUIET)

include(GNUInstallDirs)
enable_testing()
include(cmake/EdeGamesTarget.cmake)

add_subdirectory(eck)
add_subdirectory(equbix)
add_subdirectory(ecasino)
add_subdirectory(emastermind)
add_subdirectory(exbill)
add_subdirectory(emines)
add_subdirectory(esudoku)
add_subdirectory(echess)

# One icon per game in the hicolor theme (the .desktop files name them): the SVG is the
# source, the PNGs are rendered from it (icons/<size>/).
set(EDE_GAMES "eck;equbix;ecasino;emastermind;exbill;emines;esudoku;echess")
foreach(game IN LISTS EDE_GAMES)
    install(FILES icons/${game}.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
    foreach(size 16 22 32 48 64 128)
        install(FILES icons/${size}/${game}.png
                DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/${size}x${size}/apps)
    endforeach()
endforeach()
