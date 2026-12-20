// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// eChess computer player: a plain alpha-beta search over the rules of chess.h.

#pragma once

#include "chess.h"

#include <cstdint>
#include <random>

namespace chess {

inline constexpr int kMateScore = 30000;

struct Choice {
    Move move;
    int score = 0;             // centipawns for the side to move; near kMateScore is a mate
    bool valid = false;        // false if the position has no legal move
    int depth = 0;             // the depth of the search that gave the move
    std::uint64_t nodes = 0;
};

// Static value of a position for the side to move (material and the place of the pieces).
[[nodiscard]] int evaluate(const Position &pos) noexcept;

// Picks a move. The search goes deeper one step at a time up to `depth` and stops when it
// has visited `node_limit` positions (the move of the last complete depth is used), so it
// always answers in a bounded time. With `randomness` above 0 the move is drawn at random
// among those worth at most that many centipawns less than the best.
[[nodiscard]] Choice choose(const Position &pos, int depth, std::uint64_t node_limit, std::mt19937 *rng = nullptr,
                            int randomness = 0);

} // namespace chess
