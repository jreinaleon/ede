// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// eMines rules: the mine field, with no FLTK so it can be tested alone.

#pragma once

#include <cstddef>
#include <cstdint>
#include <random>
#include <vector>

namespace mines {

enum class Phase { ready, playing, won, lost };
enum class Mark { hidden, flagged, open };

class Field {
public:
    static constexpr int kMinSide = 2;
    static constexpr int kMaxSide = 64;

    // The size is kept between kMinSide and kMaxSide and the mines between 1 and
    // width * height - 1, so a field is always playable.
    Field(int width, int height, int mines, std::uint32_t seed);

    // New game with the same or another size. The mines are placed at the first
    // opened cell, so the first click is never a mine.
    void reset(int width, int height, int mines);
    void restart() { reset(width_, height_, mines_); }

    // Starts a game with exactly these mines (cell index = y * width + x). Used by
    // the tests; invalid or repeated cells are ignored.
    void load_mines(const std::vector<int> &cells);

    void open(int x, int y);
    void toggle_flag(int x, int y);
    // On an open number whose flags match it, opens the other neighbours.
    void chord(int x, int y);

    [[nodiscard]] int width() const noexcept { return width_; }
    [[nodiscard]] int height() const noexcept { return height_; }
    [[nodiscard]] int mines() const noexcept { return mines_; }
    [[nodiscard]] Phase phase() const noexcept { return phase_; }
    // Mines minus flags; negative when there are more flags than mines.
    [[nodiscard]] int flags_left() const noexcept { return mines_ - flags_; }
    [[nodiscard]] bool inside(int x, int y) const noexcept;

    [[nodiscard]] Mark mark(int x, int y) const noexcept;
    // Mines around an open cell (0 for any other cell).
    [[nodiscard]] int adjacent(int x, int y) const noexcept;
    [[nodiscard]] bool has_mine(int x, int y) const noexcept;
    // After a lost game: the mine that was opened, and the flags put on free cells.
    [[nodiscard]] bool exploded(int x, int y) const noexcept;
    [[nodiscard]] bool wrong_flag(int x, int y) const noexcept;

private:
    [[nodiscard]] std::size_t index(int x, int y) const noexcept
    {
        return static_cast<std::size_t>(y) * static_cast<std::size_t>(width_) + static_cast<std::size_t>(x);
    }
    void clear_cells();
    void place_mines(std::size_t safe);
    void count_neighbours();
    void flood(std::size_t start);
    void open_cell(int x, int y);
    void check_win();
    void lose(std::size_t cell);

    int width_ = 0;
    int height_ = 0;
    int mines_ = 0;
    int flags_ = 0;
    int opened_ = 0;
    Phase phase_ = Phase::ready;
    std::size_t exploded_ = 0;
    std::vector<Mark> mark_;
    std::vector<bool> mine_;
    std::vector<std::uint8_t> count_;
    std::mt19937 rng_;
};

} // namespace mines
