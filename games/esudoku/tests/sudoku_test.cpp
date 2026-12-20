// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Tests of the eSudoku rules. No FLTK, no display.

#include "sudoku.h"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>

namespace {

int failures = 0;

void check(bool ok, const char *what, int line)
{
    if (!ok) {
        std::printf("FAIL line %d: %s\n", line, what);
        ++failures;
    }
}
#define CHECK(x) check((x), #x, __LINE__)

sudoku::Grid parse(const char *text)
{
    sudoku::Grid g{};
    for (std::size_t i = 0; i < sudoku::kCells && text[i] != '\0'; ++i)
        g[i] = static_cast<std::uint8_t>(text[i] - '0');
    return g;
}

// The example of the Wikipedia article on Sudoku, and its solution.
const char *const kPuzzle = "530070000600195000098000060800060003400803001700020006060000280000419005000080079";
const char *const kSolution = "534678912672195348198342567859761423426853791713924856961537284287419635345286179";

void test_known_puzzle()
{
    sudoku::Grid g = parse(kPuzzle);
    CHECK(sudoku::is_consistent(g));
    CHECK(!sudoku::is_solved(g));
    CHECK(sudoku::count_solutions(g, 2) == 1);
    CHECK(sudoku::solve(g));
    CHECK(g == parse(kSolution));
    CHECK(sudoku::is_solved(g));
}

void test_empty_and_invalid()
{
    const sudoku::Grid empty{};
    CHECK(sudoku::count_solutions(empty, 2) == 2);
    CHECK(sudoku::count_solutions(empty, 5) == 5);

    sudoku::Grid bad{};
    bad[0] = 5;
    bad[8] = 5;   // two fives in the first row
    CHECK(!sudoku::is_consistent(bad));
    CHECK(sudoku::count_solutions(bad, 2) == 0);
    sudoku::Grid copy = bad;
    CHECK(!sudoku::solve(copy));
    CHECK(copy == bad);

    sudoku::Grid out_of_range{};
    out_of_range[3] = 12;
    CHECK(!sudoku::is_consistent(out_of_range));

    // Consistent but with no solution: the cell has no digit left.
    sudoku::Grid stuck = parse("123456780000000009000000000000000000000000000000000000000000000000000000000000000");
    CHECK(sudoku::is_consistent(stuck));
    CHECK(sudoku::count_solutions(stuck, 2) == 0);
}

void test_generator()
{
    const sudoku::Difficulty levels[] = {sudoku::Difficulty::easy, sudoku::Difficulty::medium, sudoku::Difficulty::hard};
    const int targets[] = {40, 32, 26};
    for (unsigned seed = 1; seed <= 12; ++seed) {
        for (std::size_t l = 0; l < 3; ++l) {
            std::mt19937 rng(seed);
            const sudoku::Puzzle p = sudoku::generate(levels[l], rng);
            CHECK(sudoku::is_solved(p.solution));
            CHECK(sudoku::count_solutions(p.cells, 2) == 1);
            int clues = 0;
            bool same = true;
            for (std::size_t i = 0; i < sudoku::kCells; ++i) {
                if (p.cells[i] != 0) {
                    ++clues;
                    same = same && p.cells[i] == p.solution[i];
                }
            }
            CHECK(same);
            // Never fewer clues than the target, and not many more.
            CHECK(clues >= targets[l]);
            CHECK(clues <= targets[l] + 6);
            sudoku::Grid solved = p.cells;
            CHECK(sudoku::solve(solved));
            CHECK(solved == p.solution);
        }
    }
}

void test_game()
{
    sudoku::Game game(7);
    CHECK(game.load(parse(kPuzzle)));
    CHECK(game.is_given(0));
    CHECK(!game.is_given(2));
    CHECK(game.value(0) == 5);
    CHECK(game.empty_cells() == 51);

    CHECK(!game.set(0, 9, false));   // a given cell is fixed
    CHECK(game.value(0) == 5);
    CHECK(game.set(2, 4, false));    // the right digit
    CHECK(game.value(2) == 4);
    CHECK(!game.wrong(2));
    CHECK(!game.conflict(2));
    CHECK(!game.set(2, 4, false));   // nothing changes the second time

    CHECK(game.set(3, 5, false));    // a five next to the given 5 and 3: repeated in the row
    CHECK(game.conflict(3));
    CHECK(game.conflict(0));
    CHECK(game.wrong(3));
    CHECK(game.mistakes() == 1);
    CHECK(game.set(3, 0, false));
    CHECK(game.value(3) == 0);
    CHECK(game.mistakes() == 0);

    // Pencil marks: toggled, and removed from the cells that see a placed digit.
    CHECK(game.set(5, 1, true));
    CHECK((game.notes(5) & (1u << 1)) != 0);
    CHECK(game.set(5, 1, true));
    CHECK(game.notes(5) == 0);
    CHECK(game.set(5, 6, true));
    CHECK(game.set(5, 9, true));
    CHECK(game.set(6, 9, true));
    CHECK(game.set(3, 6, false));    // 6 is in the solution at cell 3
    CHECK((game.notes(5) & (1u << 6)) == 0);   // same row
    CHECK((game.notes(5) & (1u << 9)) != 0);
    CHECK(!game.set(2, 7, true));    // no pencil marks on a filled cell

    // Hints and the end of the game.
    CHECK(!game.hint(0));
    for (std::size_t i = 0; i < sudoku::kCells; ++i) {
        (void)game.hint(i);
    }
    CHECK(game.solved());
    CHECK(game.empty_cells() == 0);
    CHECK(game.mistakes() == 0);
    CHECK(game.solution() == parse(kSolution));

    // Bad input.
    CHECK(!game.set(81, 1, false));
    CHECK(!game.set(2, 10, false));
    CHECK(!game.set(2, -1, false));
    CHECK(game.value(500) == 0);
    CHECK(!game.conflict(500));

    // A puzzle with several solutions is refused.
    CHECK(!game.load(sudoku::Grid{}));
    CHECK(game.value(0) == 5);
}

void test_new_game_and_speed()
{
    const auto start = std::chrono::steady_clock::now();
    sudoku::Game game(99);
    game.new_game(sudoku::Difficulty::hard);
    CHECK(game.empty_cells() > 40);
    CHECK(game.mistakes() == 0);
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
    std::printf("generation of a hard puzzle and an easy one: %lld ms\n", static_cast<long long>(ms));
    CHECK(ms < 10000);
}

} // namespace

int main()
{
    test_known_puzzle();
    test_empty_and_invalid();
    test_generator();
    test_game();
    test_new_game_and_speed();
    if (failures != 0) {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::puts("esudoku: all tests passed");
    return 0;
}
