// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// "--version" for the games. They do not use ede-core, so they cannot use EDE_APPLICATION;
// CMake (ede_game_executable) defines EDE_PROGRAM_VERSION with the version of the project.

#pragma once

#include <cstdio>
#include <cstring>

#ifndef EDE_PROGRAM_VERSION
#define EDE_PROGRAM_VERSION "unknown"
#endif

// True (after printing "<name> x.y.z") if the first argument is --version; the caller
// then returns 0 from main() before it opens any window.
inline bool ede_games_version(int argc, char **argv, const char *name)
{
    if (argc > 1 && std::strcmp(argv[1], "--version") == 0) {
        std::printf("%s %s\n", name, EDE_PROGRAM_VERSION);
        return true;
    }
    return false;
}
