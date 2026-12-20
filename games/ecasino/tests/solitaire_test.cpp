// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Tests of the Klondike rules of eCasino. No FLTK, no display.

#include "solitaire.h"

#include <cstdio>
#include <set>

namespace {

using namespace solitaire;

int failures = 0;

void check(bool ok, const char *what, int line)
{
    if (!ok) {
        std::printf("FAIL line %d: %s\n", line, what);
        ++failures;
    }
}
#define CHECK(x) check((x), #x, __LINE__)

constexpr int card(int value, int colour) { return value * 4 + colour; }
constexpr int kClubs = 0, kSpades = 1, kHearts = 2, kDiamonds = 3;

int total_cards(const State &s)
{
    int n = static_cast<int>(s.stock.size() + s.waste.size());
    for (const auto &c : s.column)
        n += static_cast<int>(c.size());
    for (const auto &f : s.foundation)
        n += static_cast<int>(f.size());
    return n;
}

// A table with every card in the stock, then the given ones taken out of it.
struct Builder {
    State s;
    std::set<int> used;

    Builder() = default;
    void column(std::size_t c, std::initializer_list<Placed> cards)
    {
        for (const Placed &p : cards) {
            s.column[c].push_back(p);
            used.insert(p.card);
        }
    }
    void found(std::size_t f, int up_to)   // the foundation holds value 0 to up_to - 1
    {
        for (int v = 0; v < up_to; ++v) {
            s.foundation[f].push_back(card(v, static_cast<int>(f)));
            used.insert(card(v, static_cast<int>(f)));
        }
    }
    void waste(int c)
    {
        s.waste.push_back(c);
        used.insert(c);
    }
    State finish()
    {
        for (int c = 0; c < kCards; ++c)
            if (used.count(c) == 0)
                s.stock.push_back(c);
        return s;
    }
};

void test_new_game()
{
    Game g(5);
    g.new_game(false);
    const State &s = g.state();
    CHECK(total_cards(s) == kCards);
    CHECK(s.stock.size() == 24);
    CHECK(s.waste.empty());
    std::set<int> seen;
    for (std::size_t c = 0; c < static_cast<std::size_t>(kColumns); ++c) {
        CHECK(s.column[c].size() == c + 1);
        for (std::size_t k = 0; k < s.column[c].size(); ++k) {
            CHECK(s.column[c][k].up == (k == c));
            seen.insert(s.column[c][k].card);
        }
    }
    for (const int c : s.stock)
        seen.insert(c);
    CHECK(seen.size() == static_cast<std::size_t>(kCards));
    CHECK(!g.can_undo());
    CHECK(!g.won());
}

void test_draw()
{
    Game one(1);
    one.new_game(false);
    const int top = one.state().stock.back();
    CHECK(one.draw());
    CHECK(one.state().waste.back() == top);
    CHECK(one.state().stock.size() == 23);

    Game three(1);
    three.new_game(true);
    CHECK(three.draw());
    CHECK(three.state().waste.size() == 3);
    CHECK(three.state().stock.size() == 21);

    // Empty the stock, then turn the waste over: the first card drawn is on top again.
    Game g(2);
    g.new_game(false);
    const int first = g.state().stock.back();
    while (!g.state().stock.empty())
        CHECK(g.draw());
    CHECK(g.state().waste.size() == 24);
    CHECK(g.draw());
    CHECK(g.state().waste.empty());
    CHECK(g.state().stock.back() == first);
    CHECK(total_cards(g.state()) == kCards);

    // 25 cards in the stock with draw three leaves one at the end.
    Game t(3);
    t.new_game(true);
    for (int i = 0; i < 8; ++i)
        CHECK(t.draw());
    CHECK(t.state().stock.empty());
    CHECK(t.state().waste.size() == 24);
}

void test_tableau_rules()
{
    Builder b;
    b.column(0, {{card(5, kHearts), true}});                         // 6 of hearts
    b.column(1, {{card(7, kClubs), true}});                          // 8 of clubs
    b.column(2, {{card(8, kSpades), false}, {card(4, kSpades), true}, {card(3, kHearts), true}});
    b.column(3, {});
    b.column(4, {{card(kKing, kDiamonds), true}});
    b.column(5, {{card(6, kHearts), true}});                         // 7 of hearts
    Game g(1);
    CHECK(g.load(b.finish(), false));

    // 5 of spades on the 6 of hearts: black on red, one lower.
    CHECK(g.can_move({Where::tableau, 2, 1}, {Where::tableau, 0, 0}));
    // The same colour is refused.
    CHECK(!g.can_move({Where::tableau, 2, 1}, {Where::tableau, 5, 0}));   // 5 on 7 is not one lower
    CHECK(!g.can_move({Where::tableau, 0, 0}, {Where::tableau, 5, 0}));   // 6 on 7, both hearts
    // 6 of hearts on 8 of clubs is not one lower.
    CHECK(!g.can_move({Where::tableau, 0, 0}, {Where::tableau, 1, 0}));
    // A face-down card cannot be lifted.
    CHECK(!g.can_move({Where::tableau, 2, 0}, {Where::tableau, 3, 0}));
    // Only a king goes to an empty column.
    CHECK(!g.can_move({Where::tableau, 0, 0}, {Where::tableau, 3, 0}));
    CHECK(g.can_move({Where::tableau, 4, 0}, {Where::tableau, 3, 0}));

    // A sequence moves together, and the card under it is turned up.
    CHECK(g.move({Where::tableau, 2, 1}, {Where::tableau, 0, 0}));
    CHECK(g.state().column[0].size() == 3);
    CHECK(g.state().column[0][2].card == card(3, kHearts));
    CHECK(g.state().column[2].size() == 1);
    CHECK(g.state().column[2][0].up);
    CHECK(g.moves() == 1);
    CHECK(total_cards(g.state()) == kCards);

    // Undo puts everything back, face down again.
    CHECK(g.undo());
    CHECK(g.state().column[2].size() == 3);
    CHECK(!g.state().column[2][0].up);
    CHECK(g.moves() == 0);
    CHECK(!g.undo());
}

void test_foundation_rules()
{
    Builder b;
    b.column(0, {{card(0, kSpades), true}});
    b.column(1, {{card(0, kHearts), true}, {card(1, kHearts), true}});   // not a real sequence, a test
    b.found(kClubs, 1);                                                  // ace of clubs is up
    b.waste(card(1, kClubs));
    b.column(2, {{card(2, kClubs), true}});
    Game g(1);
    CHECK(g.load(b.finish(), false));

    CHECK(g.can_move({Where::tableau, 0, 0}, {Where::foundation, kSpades, 0}));
    CHECK(!g.can_move({Where::tableau, 0, 0}, {Where::foundation, kClubs, 0}));   // wrong colour
    CHECK(!g.can_move({Where::tableau, 1, 0}, {Where::foundation, kHearts, 0}));  // two cards
    CHECK(g.can_move({Where::waste, 0, 0}, {Where::foundation, kClubs, 0}));      // 2 of clubs
    CHECK(!g.can_move({Where::tableau, 2, 0}, {Where::foundation, kClubs, 0}));   // 3 of clubs, 2 missing

    CHECK(g.to_foundation({Where::waste, 0, 0}));
    CHECK(g.state().foundation[kClubs].size() == 2);
    CHECK(g.to_foundation({Where::tableau, 2, 0}));
    CHECK(g.state().column[2].empty());
    CHECK(!g.to_foundation({Where::tableau, 2, 0}));   // nothing there
    CHECK(!g.to_foundation({Where::stock, 0, 0}));

    // A card can come back down from a foundation.
    Builder c;
    c.found(kHearts, 5);   // up to the 5 of hearts (value 4)
    c.column(0, {{card(5, kSpades), true}});
    Game h(1);
    CHECK(h.load(c.finish(), false));
    CHECK(h.can_move({Where::foundation, kHearts, 0}, {Where::tableau, 0, 0}));
    CHECK(h.move({Where::foundation, kHearts, 0}, {Where::tableau, 0, 0}));
    CHECK(h.state().foundation[kHearts].size() == 4);
    CHECK(!h.can_move({Where::foundation, kHearts, 0}, {Where::foundation, kHearts, 0}));
}

void test_win()
{
    Builder b;
    for (std::size_t f = 0; f < 3; ++f)
        b.found(f, 13);
    b.found(kDiamonds, 12);
    b.column(0, {{card(kKing, kDiamonds), true}});
    Game g(1);
    CHECK(g.load(b.finish(), false));
    CHECK(!g.won());
    CHECK(g.to_foundation({Where::tableau, 0, 0}));
    CHECK(g.won());
}

void test_load_and_bad_input()
{
    Game g(1);
    State empty;
    CHECK(!g.load(empty, false));
    Builder b;
    b.column(0, {{card(0, kClubs), true}, {card(0, kClubs), true}});   // a card twice
    CHECK(!g.load(b.finish(), false));
    State bad;
    bad.stock.push_back(99);
    CHECK(!g.load(bad, false));

    g.new_game(false);
    CHECK(!g.move({Where::tableau, 9, 0}, {Where::tableau, 0, 0}));
    CHECK(!g.move({Where::tableau, 0, 5}, {Where::tableau, 1, 0}));
    CHECK(!g.move({Where::tableau, 0, -1}, {Where::tableau, 1, 0}));
    CHECK(!g.move({Where::stock, 0, 0}, {Where::tableau, 1, 0}));
    CHECK(!g.move({Where::waste, 0, 0}, {Where::tableau, 1, 0}));   // empty waste
    CHECK(!g.move({Where::tableau, 6, 6}, {Where::tableau, 40, 0}));
    CHECK(!g.move({Where::tableau, 6, 6}, {Where::waste, 0, 0}));
    CHECK(total_cards(g.state()) == kCards);
}

// Plays random legal moves and checks that no card is ever lost or repeated.
void test_random_play()
{
    for (std::uint32_t seed = 1; seed <= 40; ++seed) {
        Game g(seed);
        g.new_game(seed % 2 == 0);
        std::mt19937 rng(seed);
        for (int step = 0; step < 400; ++step) {
            std::vector<std::pair<Spot, Spot>> legal;
            for (int c = 0; c < kColumns; ++c) {
                const auto &col = g.state().column[static_cast<std::size_t>(c)];
                for (int d = 0; d < static_cast<int>(col.size()); ++d) {
                    for (int t = 0; t < kColumns; ++t)
                        if (g.can_move({Where::tableau, c, d}, {Where::tableau, t, 0}))
                            legal.push_back({{Where::tableau, c, d}, {Where::tableau, t, 0}});
                    for (int f = 0; f < kSuits; ++f)
                        if (g.can_move({Where::tableau, c, d}, {Where::foundation, f, 0}))
                            legal.push_back({{Where::tableau, c, d}, {Where::foundation, f, 0}});
                }
            }
            for (int t = 0; t < kColumns; ++t)
                if (g.can_move({Where::waste, 0, 0}, {Where::tableau, t, 0}))
                    legal.push_back({{Where::waste, 0, 0}, {Where::tableau, t, 0}});
            for (int f = 0; f < kSuits; ++f)
                if (g.can_move({Where::waste, 0, 0}, {Where::foundation, f, 0}))
                    legal.push_back({{Where::waste, 0, 0}, {Where::foundation, f, 0}});
            if (legal.empty() || rng() % 4 == 0) {
                g.draw();
            } else {
                const auto &m = legal[rng() % legal.size()];
                CHECK(g.move(m.first, m.second));
            }
            if (total_cards(g.state()) != kCards) {
                CHECK(false);
                return;
            }
            // A face-up card never sits under a face-down one.
            for (const auto &col : g.state().column) {
                bool up_seen = false;
                for (const Placed &p : col) {
                    CHECK(!(up_seen && !p.up));
                    up_seen = up_seen || p.up;
                }
                if (!col.empty())
                    CHECK(col.back().up);
            }
        }
        // Undo everything: back to the first table.
        while (g.undo()) {
        }
        CHECK(g.state().stock.size() == 24);
        CHECK(g.moves() == 0);
    }
}

} // namespace

int main()
{
    test_new_game();
    test_draw();
    test_tableau_rules();
    test_foundation_rules();
    test_win();
    test_load_and_bad_input();
    test_random_play();
    if (failures != 0) {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::puts("solitaire: all tests passed");
    return 0;
}
