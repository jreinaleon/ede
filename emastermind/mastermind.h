// SPDX-License-Identifier: GPL-2.0-or-later
// eMaster Mind: the secret code and the scoring. No FLTK here, so it can be tested alone.

#ifndef EMASTERMIND_MASTERMIND_H
#define EMASTERMIND_MASTERMIND_H

#include <array>
#include <random>

namespace mm {

inline constexpr int kCols = 4;
inline constexpr int kColours = 6;
inline constexpr int kRows = 10;

enum Colour : int { kRed = 0, kGreen, kBlue, kYellow, kCyan, kMagenta };

using Code = std::array<int, kCols>;

// Right colour in the right place (black peg) and right colour in the wrong
// place (red peg), as in the original game.
struct Score {
    int right_place = 0;
    int wrong_place = 0;
};

Score score_guess(const Code &guess, const Code &code) noexcept;

enum class Outcome { placed, row_scored, won, lost };

class Game {
public:
    Game();

    // A new secret code; the board starts again at the first row.
    void new_game();

    // Puts a colour at a column of the current row. Scores the row when all
    // columns are filled. Ignored when the game is over or the input is out of range.
    Outcome place(int col, int colour);

    [[nodiscard]] int row() const noexcept { return row_; }
    [[nodiscard]] bool over() const noexcept { return over_; }
    [[nodiscard]] const Code &code() const noexcept { return code_; }
    [[nodiscard]] const Score &last_score() const noexcept { return last_; }

private:
    std::mt19937 rng_;
    Code code_{};
    Code guess_{};
    std::array<bool, kCols> filled_{};
    int row_ = 0;
    bool over_ = false;
    Score last_{};
};

} // namespace mm

#endif // EMASTERMIND_MASTERMIND_H
