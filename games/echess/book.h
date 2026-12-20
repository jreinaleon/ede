// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// eChess opening book: a few dozen well known opening lines, so the computer does not
// play the first moves from scratch. About 3 KB, in the program itself.

#pragma once

#include "chess.h"

#include <cstddef>
#include <random>
#include <span>

namespace chess {

// The lines, each a list of moves ("e2e4 e7e5 ...") from the start position.
[[nodiscard]] std::span<const char *const> book_lines() noexcept;

// A move for the position of `game`, taken at random among the continuations that the
// lines have (a continuation in more lines is more likely). False once the game has left
// the book. The game must start from the usual position.
[[nodiscard]] bool book_move(const Game &game, std::mt19937 &rng, Move &out);

} // namespace chess
