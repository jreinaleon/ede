// SPDX-License-Identifier: GPL-2.0-or-later
// eQubix game rules and computer player. No FLTK here, so it can be tested alone.

#ifndef EQUBIX_GAME_H
#define EQUBIX_GAME_H

#include "projection.h"

#include <array>
#include <cstddef>
#include <random>
#include <vector>

// Four-in-a-row in 3D on a 4x4x4 board. Cells are numbered 1..64, as in the
// original game; 0 means "no cell".
class Game {
public:
    static constexpr int cell_count = 64;
    static constexpr int line_count = 76;

    // Values stored in the board. Line sums are used to recognise the state
    // of each line, so these must keep their original values.
    static constexpr int empty = 0;
    static constexpr int mark = 1;      // computer's scratch marks
    static constexpr int player = 8;
    static constexpr int computer = 64;

    Game();

    void new_game();

    // (mx, my) is a point of the plane the cells are projected to.
    // While the button is held, preview_at() shows a ghost piece on the cell
    // nearest to the pointer; play_at() places a real piece there and the
    // computer answers.
    void preview_at(double mx, double my, const Projection &p);
    void play_at(double mx, double my, const Projection &p);

    void flip_sides();
    void undo();

    [[nodiscard]] int cell(int index) const noexcept;
    [[nodiscard]] bool player_is_black() const noexcept { return playerblack_; }
    [[nodiscard]] bool is_winning_cell(int index) const noexcept;
    [[nodiscard]] const char *remark() const noexcept { return remark_; }

private:
    [[nodiscard]] int line_sum(int line) const noexcept;
    [[nodiscard]] int find_in_line(int value, int line) const noexcept;
    void mark_line(int line) noexcept;
    void erase_marks() noexcept;

    [[nodiscard]] int make_move();
    void computer_move();
    void flip_board() noexcept;
    [[nodiscard]] int nearest_empty_cell(double mx, double my, const Projection &p) const;
    void clear_preview() noexcept;

    std::array<int, cell_count + 1> board_{};   // index 0 is unused
    std::vector<int> history_;                  // moves, 0 for a turn with no move
    int win_row_ = 0;                           // 1-based index into the lines, 0 = none
    int mark_count_ = 0;
    bool playerblack_ = false;
    int preview_cell_ = 0;
    const char *remark_ = nullptr;
    std::mt19937 rng_;
};

#endif // EQUBIX_GAME_H
