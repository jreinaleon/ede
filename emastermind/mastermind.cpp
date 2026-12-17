// SPDX-License-Identifier: GPL-2.0-or-later
// eMaster Mind: the secret code and the scoring. No FLTK here, so it can be tested alone.

#include "mastermind.h"

namespace mm {
namespace {

constexpr int kUnmatched = 0;
constexpr int kRightPlace = 1;
constexpr int kWrongPlace = 2;

} // namespace

// Exact matches are counted first. Each remaining guess colour is then paired
// once with an unpaired code colour, so one code peg is never counted twice.
Score score_guess(const Code &guess, const Code &code) noexcept
{
    Score s;
    std::array<int, kCols> guess_mark{};
    std::array<int, kCols> code_mark{};
    guess_mark.fill(kUnmatched);
    code_mark.fill(kUnmatched);

    for (std::size_t i = 0; i < kCols; ++i) {
        if (guess[i] == code[i]) {
            guess_mark[i] = code_mark[i] = kRightPlace;
            ++s.right_place;
        }
    }
    if (s.right_place != kCols) {
        for (std::size_t i = 0; i < kCols; ++i) {
            for (std::size_t j = 0; j < kCols; ++j) {
                if (guess[i] == code[j] && code_mark[j] == kUnmatched && guess_mark[i] == kUnmatched) {
                    guess_mark[i] = code_mark[j] = kWrongPlace;
                    ++s.wrong_place;
                }
            }
        }
    }
    return s;
}

Game::Game()
    : rng_(std::random_device{}())
{
    new_game();
}

void Game::new_game()
{
    std::uniform_int_distribution<int> pick(0, kColours - 1);
    for (int &peg : code_)
        peg = pick(rng_);
    guess_.fill(kRed);
    filled_.fill(false);
    row_ = 0;
    over_ = false;
    last_ = Score{};
}

Outcome Game::place(int col, int colour)
{
    if (over_ || col < 0 || col >= kCols || colour < 0 || colour >= kColours)
        return Outcome::placed;

    const auto c = static_cast<std::size_t>(col);
    guess_[c] = colour;
    filled_[c] = true;
    for (bool f : filled_)
        if (!f)
            return Outcome::placed;

    last_ = score_guess(guess_, code_);
    filled_.fill(false);
    ++row_;
    if (last_.right_place == kCols) {
        over_ = true;
        return Outcome::won;
    }
    if (row_ >= kRows) {
        over_ = true;
        return Outcome::lost;
    }
    return Outcome::row_scored;
}

} // namespace mm
