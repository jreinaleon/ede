// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "engine.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <utility>
#include <vector>

namespace chess {

namespace {

constexpr int kInfinity = 32000;
constexpr int kMaxPly = 64;

constexpr std::array<int, 7> kValue{0, 100, 320, 330, 500, 900, 0};

constexpr int piece_of(Cell c) noexcept { return c < 0 ? -c : c; }

// 0 on the edge of the board to 6 in the four middle squares.
constexpr int centrality(int square) noexcept
{
    const int f = std::abs(2 * file_of(square) - 7);
    const int r = std::abs(2 * rank_of(square) - 7);
    return 7 - (f + r) / 2;
}

// Bonus of a piece for its place, seen from the side that owns it.
int place_bonus(int piece, int square, bool white, bool endgame) noexcept
{
    const int rank = white ? rank_of(square) : 7 - rank_of(square);
    const int file = file_of(square);
    const int centre = centrality(square);
    switch (piece) {
    case kPawn: {
        int bonus = 6 * rank;
        if (file == 3 || file == 4)
            bonus += 8 * std::min(rank, 3);
        if (rank >= 5)
            bonus += 15 * (rank - 4);   // close to promotion
        return bonus;
    }
    case kKnight:
        return 8 * centre - 20;
    case kBishop:
        return 4 * centre - 8;
    case kRook:
        return rank == 6 ? 20 : 0;
    case kQueen:
        return 2 * centre;
    case kKing:
        if (endgame)
            return 8 * centre - 20;
        // Safe in a corner of the first rank; castling squares are the best.
        return (rank == 0 ? 15 : -10 * rank) - 4 * centre + ((file == 6 || file == 2) && rank == 0 ? 15 : 0);
    default:
        return 0;
    }
}

class Searcher {
public:
    explicit Searcher(std::uint64_t node_limit) : node_limit_(node_limit) {}

    [[nodiscard]] bool aborted() const noexcept { return aborted_; }
    [[nodiscard]] std::uint64_t nodes() const noexcept { return nodes_; }

    int negamax(const Position &pos, int depth, int alpha, int beta, int ply)
    {
        if (++nodes_ > node_limit_) {
            aborted_ = true;
            return 0;
        }
        if (pos.halfmove_clock() >= 100)
            return 0;
        if (depth <= 0)
            return quiesce(pos, alpha, beta, ply);

        MoveList legal = pos.legal_moves();
        if (legal.count == 0)
            return pos.in_check() ? -kMateScore + ply : 0;
        order(pos, legal);

        int best = -kInfinity;
        for (const Move &m : legal) {
            const int score = -negamax(pos.after(m), depth - 1, -beta, -alpha, ply + 1);
            if (aborted_)
                return 0;
            best = std::max(best, score);
            alpha = std::max(alpha, score);
            if (alpha >= beta)
                break;
        }
        return best;
    }

    // Root: every move gets its own score (needed to choose among nearly equal moves).
    int score_root_move(const Position &pos, Move m, int depth, int alpha, int beta)
    {
        return -negamax(pos.after(m), depth - 1, -beta, -alpha, 1);
    }

    void order(const Position &pos, MoveList &list) const noexcept
    {
        std::array<int, 256> keys{};
        for (int i = 0; i < list.count; ++i) {
            const Move &m = list.moves[static_cast<std::size_t>(i)];
            const int victim = piece_of(pos.at(m.to));
            int key = 0;
            if (victim != 0)
                key = 1000 + kValue[static_cast<std::size_t>(victim)] - piece_of(pos.at(m.from));
            if (m.promotion != 0)
                key += 800 + m.promotion;
            keys[static_cast<std::size_t>(i)] = key;
        }
        // Insertion sort: lists are short.
        for (int i = 1; i < list.count; ++i) {
            const Move m = list.moves[static_cast<std::size_t>(i)];
            const int key = keys[static_cast<std::size_t>(i)];
            int j = i - 1;
            while (j >= 0 && keys[static_cast<std::size_t>(j)] < key) {
                list.moves[static_cast<std::size_t>(j + 1)] = list.moves[static_cast<std::size_t>(j)];
                keys[static_cast<std::size_t>(j + 1)] = keys[static_cast<std::size_t>(j)];
                --j;
            }
            list.moves[static_cast<std::size_t>(j + 1)] = m;
            keys[static_cast<std::size_t>(j + 1)] = key;
        }
    }

private:
    // Only captures and promotions, so the score is not taken in the middle of an exchange.
    int quiesce(const Position &pos, int alpha, int beta, int ply)
    {
        if (++nodes_ > node_limit_) {
            aborted_ = true;
            return 0;
        }
        const int stand = evaluate(pos);
        if (ply >= kMaxPly || stand >= beta)
            return stand;
        alpha = std::max(alpha, stand);

        MoveList noisy;
        pos.pseudo_moves(noisy, true);
        order(pos, noisy);
        for (const Move &m : noisy) {
            if (!pos.leaves_king_safe(m))
                continue;
            const int score = -quiesce(pos.after(m), -beta, -alpha, ply + 1);
            if (aborted_)
                return 0;
            if (score >= beta)
                return score;
            alpha = std::max(alpha, score);
        }
        return alpha;
    }

    std::uint64_t node_limit_;
    std::uint64_t nodes_ = 0;
    bool aborted_ = false;
};

} // namespace

int evaluate(const Position &pos) noexcept
{
    int score = 0;
    int material = 0;
    int bishops[2] = {0, 0};
    for (int sq = 0; sq < kSquares; ++sq) {
        const int piece = piece_of(pos.at(sq));
        if (piece != 0 && piece != kPawn && piece != kKing)
            material += kValue[static_cast<std::size_t>(piece)];
    }
    const bool endgame = material < 2600;
    for (int sq = 0; sq < kSquares; ++sq) {
        const Cell c = pos.at(sq);
        if (c == 0)
            continue;
        const int piece = piece_of(c);
        const bool white = c > 0;
        const int value = kValue[static_cast<std::size_t>(piece)] + place_bonus(piece, sq, white, endgame);
        score += white ? value : -value;
        if (piece == kBishop)
            ++bishops[white ? 0 : 1];
    }
    if (bishops[0] >= 2)
        score += 30;
    if (bishops[1] >= 2)
        score -= 30;
    return pos.side() == Colour::white ? score : -score;
}

Choice choose(const Position &pos, int depth, std::uint64_t node_limit, std::mt19937 *rng, int randomness)
{
    Choice choice;
    MoveList root = pos.legal_moves();
    if (root.count == 0)
        return choice;
    depth = std::max(depth, 1);

    Searcher searcher(node_limit);
    searcher.order(pos, root);
    choice.move = root.moves[0];
    choice.valid = true;

    std::vector<std::pair<Move, int>> last_round;
    for (int d = 1; d <= depth; ++d) {
        std::vector<std::pair<Move, int>> round;
        round.reserve(static_cast<std::size_t>(root.count));
        int best = -kInfinity;
        Move best_move = root.moves[0];
        bool complete = true;
        // For a random choice every move of the last depth needs its true score.
        const bool all_scores = randomness > 0 && rng != nullptr && d == depth;
        for (int i = 0; i < root.count; ++i) {
            const Move m = root.moves[static_cast<std::size_t>(i)];
            const int alpha = all_scores ? -kInfinity : best;
            const int score = searcher.score_root_move(pos, m, d, alpha, kInfinity);
            if (searcher.aborted()) {
                complete = false;
                break;
            }
            round.emplace_back(m, score);
            if (score > best) {
                best = score;
                best_move = m;
            }
        }
        if (!complete)
            break;
        last_round = std::move(round);
        choice.move = best_move;
        choice.score = best;
        choice.depth = d;
        // The best move goes first in the next round.
        const auto it = std::find(root.begin(), root.end(), best_move);
        const auto at = root.moves.begin() + (it - root.begin());
        std::rotate(root.moves.begin(), at, at + 1);
        if (best >= kMateScore - kMaxPly)
            break;
    }

    if (randomness > 0 && rng != nullptr && choice.depth == depth && !last_round.empty()) {
        std::vector<std::pair<Move, int>> pool;
        for (const auto &entry : last_round) {
            if (entry.second >= choice.score - randomness)
                pool.push_back(entry);
        }
        std::uniform_int_distribution<std::size_t> pick(0, pool.size() - 1);
        const auto &chosen = pool[pick(*rng)];
        choice.move = chosen.first;
        choice.score = chosen.second;
    }
    choice.nodes = searcher.nodes();
    return choice;
}

} // namespace chess
