// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// eSudoku rules: solver, generator and the game state, with no FLTK so it can be
// tested alone.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <random>

namespace sudoku {

inline constexpr std::size_t kCells = 81;

// 81 cells, row by row; 0 is an empty cell, 1 to 9 a digit.
using Grid = std::array<std::uint8_t, kCells>;

enum class Difficulty { easy, medium, hard };

// True if no digit repeats in a row, a column or a 3x3 box (empty cells are ignored).
[[nodiscard]] bool is_consistent(const Grid &grid) noexcept;
// True for a full grid with every row, column and box holding 1 to 9.
[[nodiscard]] bool is_solved(const Grid &grid) noexcept;
// Number of solutions, counted up to `limit` (so 2 tells "unique" from "several").
// A grid with a repeated digit has none.
[[nodiscard]] int count_solutions(const Grid &grid, int limit);
// Fills the first solution found; false (grid unchanged) if there is none.
[[nodiscard]] bool solve(Grid &grid);

struct Puzzle {
    Grid cells{};      // the given digits
    Grid solution{};   // the only solution
};

// A puzzle with one solution. The clues are about 40, 32 and 26 (the generator stops
// early when no more can be removed and keep the solution unique).
[[nodiscard]] Puzzle generate(Difficulty difficulty, std::mt19937 &rng);

class Game {
public:
    explicit Game(std::uint32_t seed);

    void new_game(Difficulty difficulty);
    // Loads a puzzle given from outside (tests); false if it does not have one solution.
    [[nodiscard]] bool load(const Grid &cells);

    // Writes a digit (1 to 9) or erases (0). Ignored on a given cell. Returns whether
    // it changed something. With `note` the digit is toggled as a pencil mark.
    bool set(std::size_t cell, int digit, bool note);
    // Fills the cell with the right digit; false on a given cell or one already right.
    bool hint(std::size_t cell);

    [[nodiscard]] bool is_given(std::size_t cell) const noexcept { return cell < kCells && given_[cell] != 0; }
    [[nodiscard]] int value(std::size_t cell) const noexcept { return cell < kCells ? current_[cell] : 0; }
    [[nodiscard]] unsigned notes(std::size_t cell) const noexcept { return cell < kCells ? notes_[cell] : 0u; }
    // The digit repeats in its row, column or box.
    [[nodiscard]] bool conflict(std::size_t cell) const noexcept;
    // The digit is not the one of the solution.
    [[nodiscard]] bool wrong(std::size_t cell) const noexcept;
    [[nodiscard]] int mistakes() const noexcept;
    [[nodiscard]] bool solved() const noexcept { return is_solved(current_); }
    [[nodiscard]] int empty_cells() const noexcept;
    [[nodiscard]] const Grid &solution() const noexcept { return solution_; }

private:
    std::mt19937 rng_;
    Grid given_{};
    Grid current_{};
    Grid solution_{};
    std::array<std::uint16_t, kCells> notes_{};   // bit d set: digit d is a pencil mark
};

} // namespace sudoku
