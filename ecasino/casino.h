// SPDX-License-Identifier: GPL-2.0-or-later
// eCasino rules and the computer player. No FLTK here, so it can be tested alone.
//
// A card is numbered value * 4 + colour, where value 0 is the ace and 12 the
// king. The rules and the computer's search are those of the original game.

#ifndef ECASINO_CASINO_H
#define ECASINO_CASINO_H

#include <array>
#include <cstddef>
#include <random>
#include <vector>

namespace casino {

inline constexpr int kTreff = 0;
inline constexpr int kPikk = 1;   // spades
inline constexpr int kHart = 2;
inline constexpr int kRomb = 3;   // diamonds

inline constexpr int kPikk2 = 1 * 4 + kPikk;   // two of spades: one point
inline constexpr int kRomb10 = 9 * 4 + kRomb;  // ten of diamonds: two points

inline constexpr int kCards = 52;
inline constexpr int kHandSize = 3;
inline constexpr int kMaxSum = 13;
inline constexpr std::size_t kBoxes = 12;

constexpr int value_of(int card) noexcept { return card / 4 + 1; }
constexpr int colour_of(int card) noexcept { return card % 4; }

// A group of cards, each with its selection flag.
struct Pile {
    std::vector<int> card;
    std::vector<bool> sel;

    void add(int c)
    {
        card.push_back(c);
        sel.push_back(false);
    }
    void remove_at(std::size_t i)
    {
        card.erase(card.begin() + static_cast<std::ptrdiff_t>(i));
        sel.erase(sel.begin() + static_cast<std::ptrdiff_t>(i));
    }
    void clear()
    {
        card.clear();
        sel.clear();
    }
    void clear_selection() { sel.assign(sel.size(), false); }
    [[nodiscard]] std::size_t size() const noexcept { return card.size(); }
    [[nodiscard]] bool empty() const noexcept { return card.empty(); }
};

// Results of a player's actions; the window shows the matching message.
enum class Take { ok, not_your_turn, too_big, no_hand_card, no_desk_card, bad_sum, cannot, two_steps };
enum class Drop { ok, not_your_turn, not_one_card };

// The game tells the window about every change and about the pauses between
// the moves, so the cards can be seen while they are dealt and played.
class Listener {
public:
    virtual ~Listener() = default;
    virtual void changed() = 0;
    virtual void pause(int milliseconds) = 0;
    // A round ended: its scores (computer, player), then the running totals.
    virtual void round_over(int computer, int player, int total_computer, int total_player) = 0;
};

// Side numbers used everywhere: 0 is the computer, 1 is the player.
inline constexpr int kComputer = 0;
inline constexpr int kPlayer = 1;

class Game {
public:
    explicit Game(Listener &listener);

    // Starts a new game. Ignored while a move is being played.
    void new_game();

    Take take();
    Drop drop();
    void hint();
    void toggle_desk(std::size_t index);
    void toggle_hand(std::size_t index);

    [[nodiscard]] bool started() const noexcept { return started_; }
    [[nodiscard]] bool busy() const noexcept { return busy_; }
    [[nodiscard]] bool player_turn() const noexcept { return started_ && player_ == kPlayer && !busy_; }
    [[nodiscard]] int player() const noexcept { return player_; }
    [[nodiscard]] int round_score(int side) const noexcept { return score_[idx(side)]; }
    [[nodiscard]] int total(int side) const noexcept { return totals_[idx(side)]; }
    [[nodiscard]] bool box_on(std::size_t i) const noexcept { return i < kBoxes && boxes_[i]; }
    [[nodiscard]] int dealt_percent() const noexcept { return drawpos_ * 100 / kCards; }
    [[nodiscard]] const Pile &desk() const noexcept { return desk_; }
    [[nodiscard]] const Pile &computer_hand() const noexcept { return mine_; }
    [[nodiscard]] const Pile &player_hand() const noexcept { return your_; }

private:
    static std::size_t idx(int side) noexcept { return side == kPlayer ? 1u : 0u; }

    void start_round();
    void advance();
    bool draw();
    void finish_round();
    void end_turn();
    void computer_move();
    void take_for(int side);
    void score_card(int card, int side);
    void wait(int milliseconds);
    int next_card();

    Listener &listener_;
    std::mt19937 rng_;

    Pile desk_;
    Pile mine_;   // the computer's hand
    Pile your_;   // the player's hand
    std::array<int, kCards> order_{};
    std::array<int, kCards> owner_{};   // side that took the card, -1 while on the table
    std::array<bool, kBoxes> boxes_{};
    std::array<int, 2> score_{};        // this round, per side
    std::array<int, 2> totals_{};       // all rounds of this game, per side
    std::array<int, 2> aces_{};         // aces taken so far, per side
    int drawpos_ = 0;
    int last_ = -1;                     // side that took cards last
    int player_ = kPlayer;
    bool started_ = false;
    bool finished_ = false;
    bool busy_ = false;                 // a move is being played
};

} // namespace casino

#endif // ECASINO_CASINO_H
