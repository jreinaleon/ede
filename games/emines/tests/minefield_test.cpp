// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Tests of the eMines rules. No FLTK, no display.

#include "minefield.h"

#include <cstdio>
#include <cstdlib>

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

int count_mines(const mines::Field &f)
{
    int n = 0;
    for (int y = 0; y < f.height(); ++y)
        for (int x = 0; x < f.width(); ++x)
            n += f.has_mine(x, y) ? 1 : 0;
    return n;
}

void test_clamping()
{
    mines::Field f(1, 1000, 0, 1);
    CHECK(f.width() == mines::Field::kMinSide);
    CHECK(f.height() == mines::Field::kMaxSide);
    CHECK(f.mines() == 1);
    mines::Field g(3, 3, 100, 1);
    CHECK(g.mines() == 8);
}

void test_first_click_is_safe()
{
    for (std::uint32_t seed = 1; seed <= 400; ++seed) {
        mines::Field f(9, 9, 10, seed);
        f.open(4, 4);
        CHECK(f.phase() != mines::Phase::lost);
        CHECK(f.mark(4, 4) == mines::Mark::open);
        CHECK(count_mines(f) == 10);
        // With room for it, the neighbours of the first click are free too, so it opens an area.
        CHECK(f.adjacent(4, 4) == 0);
    }
    // A field full of mines: only the clicked cell is free.
    for (std::uint32_t seed = 1; seed <= 50; ++seed) {
        mines::Field f(4, 4, 15, seed);
        f.open(2, 1);
        CHECK(f.phase() == mines::Phase::won);
        CHECK(count_mines(f) == 15);
        CHECK(!f.has_mine(2, 1));
    }
}

void test_flood_and_win()
{
    mines::Field f(3, 3, 1, 1);
    f.load_mines({0});
    CHECK(f.phase() == mines::Phase::playing);
    CHECK(f.adjacent(0, 0) == 0);
    f.open(2, 2);
    CHECK(f.phase() == mines::Phase::won);
    CHECK(f.mark(1, 1) == mines::Mark::open);
    CHECK(f.adjacent(1, 1) == 1);
    CHECK(f.mark(0, 0) == mines::Mark::flagged);
    CHECK(f.flags_left() == 0);
}

void test_flags()
{
    mines::Field f(3, 3, 1, 1);
    f.load_mines({4});
    f.toggle_flag(0, 0);
    CHECK(f.mark(0, 0) == mines::Mark::flagged);
    CHECK(f.flags_left() == 0);
    f.open(0, 0);   // a flagged cell is not opened
    CHECK(f.mark(0, 0) == mines::Mark::flagged);
    f.toggle_flag(1, 0);
    CHECK(f.flags_left() == -1);
    f.toggle_flag(1, 0);
    f.toggle_flag(0, 0);
    CHECK(f.mark(0, 0) == mines::Mark::hidden);
    CHECK(f.flags_left() == 1);
    f.open(0, 1);
    f.toggle_flag(0, 1);   // an open cell takes no flag
    CHECK(f.mark(0, 1) == mines::Mark::open);
}

void test_chord()
{
    mines::Field f(3, 3, 1, 1);
    f.load_mines({4});
    f.open(0, 0);
    CHECK(f.adjacent(0, 0) == 1);
    f.chord(0, 0);   // no flag yet: nothing happens
    CHECK(f.mark(1, 0) == mines::Mark::hidden);
    f.toggle_flag(1, 1);
    f.chord(0, 0);
    CHECK(f.mark(1, 0) == mines::Mark::open);
    CHECK(f.mark(0, 1) == mines::Mark::open);
    CHECK(f.phase() == mines::Phase::playing);

    // A wrong flag makes the chord open the mine.
    mines::Field g(3, 3, 1, 1);
    g.load_mines({4});
    g.open(0, 0);
    g.toggle_flag(1, 0);
    g.chord(0, 0);
    CHECK(g.phase() == mines::Phase::lost);
    CHECK(g.exploded(1, 1));
    CHECK(g.wrong_flag(1, 0));
    g.open(2, 2);   // nothing after the end
    CHECK(g.mark(2, 2) == mines::Mark::hidden);
}

void test_counts()
{
    mines::Field f(5, 4, 1, 1);
    f.load_mines({0, 1, 7, 19});
    CHECK(f.mines() == 4);
    for (int y = 0; y < f.height(); ++y) {
        for (int x = 0; x < f.width(); ++x) {
            if (f.has_mine(x, y))
                continue;
            int want = 0;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx)
                    want += f.has_mine(x + dx, y + dy) ? 1 : 0;
            mines::Field g(5, 4, 1, 1);
            g.load_mines({0, 1, 7, 19});
            g.open(x, y);
            if (g.phase() != mines::Phase::lost)
                CHECK(g.adjacent(x, y) == want);
        }
    }
}

void test_bad_input()
{
    mines::Field f(9, 9, 10, 7);
    f.open(-1, 0);
    f.open(99, 99);
    f.toggle_flag(-5, 3);
    f.chord(100, -1);
    CHECK(f.phase() == mines::Phase::ready);
    CHECK(f.mark(-1, -1) == mines::Mark::hidden);
    CHECK(f.adjacent(50, 50) == 0);
    f.load_mines({-3, 9999, 5, 5});
    CHECK(f.mines() == 1);
    f.restart();
    CHECK(f.phase() == mines::Phase::ready);
    CHECK(f.flags_left() == 1);
}

} // namespace

int main()
{
    test_clamping();
    test_first_click_is_safe();
    test_flood_and_win();
    test_flags();
    test_chord();
    test_counts();
    test_bad_input();
    if (failures != 0) {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::puts("emines: all tests passed");
    return 0;
}
