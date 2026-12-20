// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "sudoku.h"

#include <algorithm>
#include <bit>
#include <numeric>
#include <vector>

namespace sudoku {

namespace {

constexpr unsigned kAllDigits = 0x3feu;   // bits 1 to 9

constexpr std::size_t row_of(std::size_t cell) noexcept { return cell / 9; }
constexpr std::size_t col_of(std::size_t cell) noexcept { return cell % 9; }
constexpr std::size_t box_of(std::size_t cell) noexcept { return (row_of(cell) / 3) * 3 + col_of(cell) / 3; }

// The bit masks of the digits used in each row, column and box.
struct Used {
    std::array<unsigned, 9> row{};
    std::array<unsigned, 9> col{};
    std::array<unsigned, 9> box{};

    void put(std::size_t cell, unsigned digit) noexcept
    {
        const unsigned bit = 1u << digit;
        row[row_of(cell)] |= bit;
        col[col_of(cell)] |= bit;
        box[box_of(cell)] |= bit;
    }
    void remove(std::size_t cell, unsigned digit) noexcept
    {
        const unsigned bit = ~(1u << digit);
        row[row_of(cell)] &= bit;
        col[col_of(cell)] &= bit;
        box[box_of(cell)] &= bit;
    }
    [[nodiscard]] unsigned free_digits(std::size_t cell) const noexcept
    {
        return kAllDigits & ~(row[row_of(cell)] | col[col_of(cell)] | box[box_of(cell)]);
    }
};

// Backtracking that always continues with the empty cell that has the fewest
// candidates. With `rng` the candidates are tried in random order (to make grids).
class Search {
public:
    Search(Grid &grid, int limit, std::mt19937 *rng)
        : grid_(grid), limit_(limit), rng_(rng)
    {
    }

    // False if the given digits already repeat.
    bool start()
    {
        for (std::size_t i = 0; i < kCells; ++i) {
            if (grid_[i] == 0)
                continue;
            if (grid_[i] > 9 || (used_.free_digits(i) & (1u << grid_[i])) == 0)
                return false;
            used_.put(i, grid_[i]);
        }
        return true;
    }

    void run() { step(); }
    [[nodiscard]] int found() const noexcept { return found_; }
    // The first solution found.
    [[nodiscard]] const Grid &first() const noexcept { return first_; }

private:
    void step()
    {
        if (found_ >= limit_)
            return;
        std::size_t best = kCells;
        unsigned best_free = 0;
        int best_count = 10;
        for (std::size_t i = 0; i < kCells; ++i) {
            if (grid_[i] != 0)
                continue;
            const unsigned free = used_.free_digits(i);
            const int n = std::popcount(free);
            if (n < best_count) {
                best = i;
                best_free = free;
                best_count = n;
                if (n <= 1)
                    break;
            }
        }
        if (best == kCells) {
            if (found_ == 0)
                first_ = grid_;
            ++found_;
            return;
        }
        std::array<unsigned, 9> digits{};
        std::size_t n = 0;
        for (unsigned d = 1; d <= 9; ++d) {
            if ((best_free & (1u << d)) != 0)
                digits[n++] = d;
        }
        if (rng_ != nullptr)
            std::shuffle(digits.begin(), digits.begin() + static_cast<std::ptrdiff_t>(n), *rng_);
        for (std::size_t k = 0; k < n && found_ < limit_; ++k) {
            grid_[best] = static_cast<std::uint8_t>(digits[k]);
            used_.put(best, digits[k]);
            step();
            used_.remove(best, digits[k]);
            grid_[best] = 0;
        }
    }

    Grid &grid_;
    int limit_;
    std::mt19937 *rng_;
    Used used_;
    Grid first_{};
    int found_ = 0;
};

int clue_target(Difficulty d) noexcept
{
    switch (d) {
    case Difficulty::easy: return 40;
    case Difficulty::medium: return 32;
    case Difficulty::hard: return 26;
    }
    return 32;
}

} // namespace

bool is_consistent(const Grid &grid) noexcept
{
    Used used;
    for (std::size_t i = 0; i < kCells; ++i) {
        if (grid[i] == 0)
            continue;
        if (grid[i] > 9 || (used.free_digits(i) & (1u << grid[i])) == 0)
            return false;
        used.put(i, grid[i]);
    }
    return true;
}

bool is_solved(const Grid &grid) noexcept
{
    return std::none_of(grid.begin(), grid.end(), [](std::uint8_t v) { return v == 0; }) && is_consistent(grid);
}

int count_solutions(const Grid &grid, int limit)
{
    Grid work = grid;
    Search search(work, limit, nullptr);
    if (!search.start())
        return 0;
    search.run();
    return search.found();
}

bool solve(Grid &grid)
{
    Grid work = grid;
    Search search(work, 1, nullptr);
    if (!search.start())
        return false;
    search.run();
    if (search.found() == 0)
        return false;
    grid = search.first();
    return true;
}

Puzzle generate(Difficulty difficulty, std::mt19937 &rng)
{
    Puzzle puzzle;
    Grid full{};
    Search search(full, 1, &rng);
    (void)search.start();   // an empty grid is consistent
    search.run();
    puzzle.solution = search.first();
    puzzle.cells = puzzle.solution;

    std::array<std::size_t, kCells> order{};
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::shuffle(order.begin(), order.end(), rng);

    int clues = static_cast<int>(kCells);
    const int target = clue_target(difficulty);
    for (const std::size_t cell : order) {
        if (clues <= target)
            break;
        const std::uint8_t keep = puzzle.cells[cell];
        puzzle.cells[cell] = 0;
        if (count_solutions(puzzle.cells, 2) == 1)
            --clues;
        else
            puzzle.cells[cell] = keep;
    }
    return puzzle;
}

Game::Game(std::uint32_t seed)
    : rng_(seed)
{
    new_game(Difficulty::easy);
}

void Game::new_game(Difficulty difficulty)
{
    const Puzzle puzzle = generate(difficulty, rng_);
    given_ = puzzle.cells;
    current_ = puzzle.cells;
    solution_ = puzzle.solution;
    notes_.fill(0);
}

bool Game::load(const Grid &cells)
{
    Grid solution = cells;
    if (count_solutions(cells, 2) != 1 || !solve(solution))
        return false;
    given_ = cells;
    current_ = cells;
    solution_ = solution;
    notes_.fill(0);
    return true;
}

bool Game::set(std::size_t cell, int digit, bool note)
{
    if (cell >= kCells || digit < 0 || digit > 9 || given_[cell] != 0)
        return false;
    if (digit == 0) {
        const bool changed = current_[cell] != 0 || notes_[cell] != 0;
        current_[cell] = 0;
        notes_[cell] = 0;
        return changed;
    }
    const auto bit = static_cast<std::uint16_t>(1u << digit);
    if (note) {
        if (current_[cell] != 0)
            return false;   // pencil marks only go into empty cells
        notes_[cell] ^= bit;
        return true;
    }
    if (current_[cell] == digit)
        return false;
    current_[cell] = static_cast<std::uint8_t>(digit);
    notes_[cell] = 0;
    // The digit is no longer a candidate in the cells that see this one.
    for (std::size_t other = 0; other < kCells; ++other) {
        if (row_of(other) == row_of(cell) || col_of(other) == col_of(cell) || box_of(other) == box_of(cell))
            notes_[other] = static_cast<std::uint16_t>(notes_[other] & ~bit);
    }
    return true;
}

bool Game::hint(std::size_t cell)
{
    if (cell >= kCells || given_[cell] != 0 || current_[cell] == solution_[cell])
        return false;
    return set(cell, solution_[cell], false);
}

bool Game::conflict(std::size_t cell) const noexcept
{
    if (cell >= kCells || current_[cell] == 0)
        return false;
    for (std::size_t other = 0; other < kCells; ++other) {
        if (other == cell || current_[other] != current_[cell])
            continue;
        if (row_of(other) == row_of(cell) || col_of(other) == col_of(cell) || box_of(other) == box_of(cell))
            return true;
    }
    return false;
}

bool Game::wrong(std::size_t cell) const noexcept
{
    return cell < kCells && current_[cell] != 0 && current_[cell] != solution_[cell];
}

int Game::mistakes() const noexcept
{
    int n = 0;
    for (std::size_t i = 0; i < kCells; ++i)
        n += wrong(i) ? 1 : 0;
    return n;
}

int Game::empty_cells() const noexcept
{
    return static_cast<int>(std::count(current_.begin(), current_.end(), std::uint8_t{0}));
}

} // namespace sudoku
