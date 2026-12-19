// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Klondike solitaire rules for eCasino, with no FLTK so they can be tested alone.
//
// Cards are numbered like in casino.h: value * 4 + colour, where value 0 is the ace and
// 12 the king, and the colours are clubs, spades, hearts and diamonds (0 to 3). The
// first two are black, the last two red.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <random>
#include <vector>

namespace solitaire {

inline constexpr int kCards = 52;
inline constexpr int kColumns = 7;
inline constexpr int kSuits = 4;
inline constexpr int kKing = 12;

constexpr int value_of(int card) noexcept { return card / 4; }
constexpr int colour_of(int card) noexcept { return card % 4; }
constexpr bool is_red(int card) noexcept { return colour_of(card) >= 2; }

struct Placed {
    int card = 0;
    bool up = false;
};

enum class Where { stock, waste, foundation, tableau };

// A place on the table. `depth` is the position of the card in a tableau column (0 is
// the bottom card); it is ignored elsewhere. A foundation is the one of the colour `index`.
struct Spot {
    Where where = Where::stock;
    int index = 0;
    int depth = 0;
};

// The stock, the waste and the foundations have their top card last.
struct State {
    std::array<std::vector<Placed>, kColumns> column;
    std::array<std::vector<int>, kSuits> foundation;
    std::vector<int> stock;
    std::vector<int> waste;
};

class Game {
public:
    explicit Game(std::uint32_t seed);

    void new_game(bool draw_three);
    // Starts from this table (tests); false if it does not hold the 52 cards once each.
    [[nodiscard]] bool load(const State &state, bool draw_three);

    // Turns cards from the stock to the waste, or the waste back to the stock when the
    // stock is empty. False if both are empty.
    bool draw();
    // True if there is a card at `from` that can be taken (a face-up one).
    [[nodiscard]] bool can_lift(Spot from) const;
    [[nodiscard]] bool can_move(Spot from, Spot to) const;
    // Moves the card (and the ones on top of it in a column). False if the rules refuse it.
    bool move(Spot from, Spot to);
    // Sends the card to its foundation if it can go there.
    bool to_foundation(Spot from);
    bool undo();

    [[nodiscard]] const State &state() const noexcept { return state_; }
    [[nodiscard]] bool draw_three() const noexcept { return draw_three_; }
    [[nodiscard]] int moves() const noexcept { return moves_; }
    [[nodiscard]] bool can_undo() const noexcept { return !history_.empty(); }
    [[nodiscard]] bool won() const noexcept;

private:
    // The cards that `from` would lift: false if it is not a place a card can be taken from.
    [[nodiscard]] bool lift(Spot from, int &first_card, std::size_t &count) const;
    void remember();

    State state_;
    std::vector<State> history_;
    std::mt19937 rng_;
    bool draw_three_ = false;
    int moves_ = 0;
};

} // namespace solitaire
