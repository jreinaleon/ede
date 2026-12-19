// SPDX-License-Identifier: GPL-2.0-or-later
// eCasino rules and the computer player. No FLTK here, so it can be tested alone.

#include "casino.h"

#include <algorithm>
#include <numeric>

namespace casino {
namespace {

constexpr int kWait = 100;      // pause after each card dealt
constexpr int kDealWait = 350;  // pause after each card of the first four
constexpr int kMoveWait = 600;  // pause before the computer's move is taken

// Marks a move in progress. While it lives, clicks and buttons are ignored.
class Busy {
public:
    explicit Busy(bool &flag) noexcept : flag_(flag) { flag_ = true; }
    ~Busy() { flag_ = false; }
    Busy(const Busy &) = delete;
    Busy &operator=(const Busy &) = delete;

private:
    bool &flag_;
};

// Witness subsets: for every sum, one list of values that makes it.
using Poss = std::array<std::vector<int>, kMaxSum + 1>;

enum class Fit { impossible, possible, two_steps };

void new_nr_to_poss(Poss &p, int v)
{
    for (int i = kMaxSum - v; i > 0; --i) {
        if (p[static_cast<std::size_t>(i + v)].empty() && !p[static_cast<std::size_t>(i)].empty()) {
            p[static_cast<std::size_t>(i + v)] = p[static_cast<std::size_t>(i)];
            p[static_cast<std::size_t>(i + v)].push_back(v);
        }
    }
    if (p[static_cast<std::size_t>(v)].empty())
        p[static_cast<std::size_t>(v)].push_back(v);
}

bool make_sum(Poss &p, const std::vector<int> &values, int sum)
{
    for (int v : values) {
        new_nr_to_poss(p, v);
        if (!p[static_cast<std::size_t>(sum)].empty())
            return true;
    }
    return false;
}

void erase_first(std::vector<int> &values, int v)
{
    if (const auto it = std::find(values.begin(), values.end(), v); it != values.end())
        values.erase(it);
}

// Removes the witness of sum from values, then checks that no selected card
// of the hand could still be paired with the rest on the table.
bool check_psum(std::vector<int> &values, int sum, const Poss &found, const Pile &hand)
{
    const std::vector<int> used = found[static_cast<std::size_t>(sum)];
    for (int v : used)
        erase_first(values, v);

    Poss rest{};
    for (int v : used)
        new_nr_to_poss(rest, v);

    for (std::size_t i = 0; i < hand.size(); ++i) {
        if (!hand.sel[i])
            continue;
        const int nsum = sum - value_of(hand.card[i]);
        if (nsum >= 0 && nsum <= kMaxSum && !rest[static_cast<std::size_t>(nsum)].empty())
            return false;
    }
    return true;
}

Fit check_sum(std::vector<int> values, int sum, const Pile &hand)
{
    int good = 0;
    while (!values.empty()) {
        Poss p{};
        if (!make_sum(p, values, sum))
            return Fit::impossible;
        if (check_psum(values, sum, p, hand))
            ++good;
    }
    return good != 0 ? Fit::possible : Fit::two_steps;
}

// Can the selected cards on the table make the sum of the selected hand cards?
Fit fit(const Pile &desk, const Pile &hand, int sum)
{
    std::vector<int> values;
    for (std::size_t i = 0; i < desk.size(); ++i)
        if (desk.sel[i])
            values.push_back(value_of(desk.card[i]));
    return check_sum(std::move(values), sum, hand);
}

// Value the computer gives to a card: aces, the two of spades and the ten of
// diamonds are the valuable ones.
int card_value(int card) noexcept
{
    int val = 1;
    if (card < 4)
        val += 1000;
    if (colour_of(card) == kPikk)
        val += 4;
    if (card == kRomb10)
        val += 2000;
    if (card == kPikk2)
        val += 1000;
    return val;
}

// The computer's search state: the selections it tries, and the best so far.
struct Search {
    Pile &desk;
    Pile &hand;
    int best_value = -1;
    std::vector<bool> best_desk;
    std::vector<bool> best_hand;
};

void evaluate(Search &s)
{
    int v = 0;
    for (std::size_t i = 0; i < s.hand.size(); ++i)
        if (s.hand.sel[i])
            v += card_value(s.hand.card[i]);
    for (std::size_t i = 0; i < s.desk.size(); ++i)
        if (s.desk.sel[i])
            v += card_value(s.desk.card[i]);
    if (v > s.best_value) {
        s.best_value = v;
        s.best_desk = s.desk.sel;
        s.best_hand = s.hand.sel;
    }
}

void got_desk(Search &s, int dsum, int hsum)
{
    if (dsum < hsum || dsum % hsum != 0)
        return;
    if (fit(s.desk, s.hand, hsum) != Fit::possible)
        return;
    evaluate(s);
}

void rec_desk(Search &s, std::size_t step, int csum, int hsum)
{
    if (step >= s.desk.size()) {
        got_desk(s, csum, hsum);
        return;
    }
    const int cv = value_of(s.desk.card[step]);
    s.desk.sel[step] = false;
    rec_desk(s, step + 1, csum, hsum);
    s.desk.sel[step] = true;
    rec_desk(s, step + 1, csum + cv, hsum);
}

void got_hand(Search &s, int hsum)
{
    if (hsum == 0)
        return;
    rec_desk(s, 0, 0, hsum);
}

void rec_hand(Search &s, std::size_t step, int csum)
{
    if (step >= s.hand.size()) {
        got_hand(s, csum);
        return;
    }
    const int cv = value_of(s.hand.card[step]);
    s.hand.sel[step] = false;
    rec_hand(s, step + 1, csum);
    if (csum + cv <= kMaxSum) {
        s.hand.sel[step] = true;
        rec_hand(s, step + 1, csum + cv);
    }
}

// Looks for the best take. On success the selections hold it; otherwise they
// are all cleared.
bool search_best(Pile &desk, Pile &hand)
{
    if (hand.empty() || desk.empty()) {
        desk.clear_selection();
        hand.clear_selection();
        return false;
    }
    Search s{.desk = desk, .hand = hand, .best_value = -1, .best_desk = {}, .best_hand = {}};
    rec_hand(s, 0, 0);
    if (s.best_value > 0) {
        desk.sel = s.best_desk;
        hand.sel = s.best_hand;
        return true;
    }
    desk.clear_selection();
    hand.clear_selection();
    return false;
}

// Index of the lowest card in the hand, or -1 when the hand is empty.
int lowest(const Pile &hand)
{
    if (hand.empty())
        return -1;
    std::size_t best = 0;
    for (std::size_t i = 1; i < hand.size(); ++i)
        if (hand.card[i] < hand.card[best])
            best = i;
    return static_cast<int>(best);
}

} // namespace

Game::Game(Listener &listener)
    : listener_(listener),
      rng_(std::random_device{}())
{
    owner_.fill(-1);
}

void Game::new_game()
{
    if (busy_)
        return;
    Busy guard(busy_);
    started_ = true;
    player_ = kPlayer;
    last_ = -1;
    totals_.fill(0);
    start_round();
    advance();
}

void Game::start_round()
{
    std::iota(order_.begin(), order_.end(), 0);
    std::shuffle(order_.begin(), order_.end(), rng_);
    owner_.fill(-1);
    boxes_.fill(false);
    score_.fill(0);
    aces_.fill(0);
    finished_ = false;
    drawpos_ = 0;
    desk_.clear();
    mine_.clear();
    your_.clear();

    for (int i = 0; i < 4; ++i) {
        desk_.add(next_card());
        wait(kDealWait);
    }
    draw();
}

int Game::next_card()
{
    return order_[static_cast<std::size_t>(drawpos_++)];
}

// Deals three cards to each hand. Returns false when the deck is used up.
bool Game::draw()
{
    if (drawpos_ + 2 * kHandSize > kCards)
        return false;
    for (int i = 0; i < kHandSize; ++i) {
        mine_.add(next_card());
        wait(kWait);
        your_.add(next_card());
        wait(kWait);
    }
    return true;
}

void Game::wait(int milliseconds)
{
    listener_.changed();
    listener_.pause(milliseconds);
}

// Plays on until it is the player's turn with cards in hand, or the game is
// over. Each pass changes the turn, deals when both hands are empty, and ends
// the round when the deck is finished.
void Game::advance()
{
    for (;;) {
        if (mine_.empty() && your_.empty() && !draw()) {
            finish_round();
            continue;
        }
        if (player_ == kPlayer) {
            if (!your_.empty())
                return;
            end_turn();
            continue;
        }
        computer_move();
        end_turn();
    }
}

void Game::end_turn()
{
    mine_.clear_selection();
    your_.clear_selection();
    desk_.clear_selection();
    player_ = 1 - player_;
    listener_.changed();
}

// The computer takes the best set of cards it can; otherwise it drops its
// lowest card on the table.
void Game::computer_move()
{
    if (search_best(desk_, mine_)) {
        wait(kMoveWait);
        take_for(kComputer);
        return;
    }
    const int idx = lowest(mine_);
    if (idx < 0)
        return;
    mine_.sel[static_cast<std::size_t>(idx)] = true;
    wait(kMoveWait);
    const int card = mine_.card[static_cast<std::size_t>(idx)];
    mine_.remove_at(static_cast<std::size_t>(idx));
    desk_.add(card);
}

// Takes the selected cards of the hand and of the table for a side.
void Game::take_for(int side)
{
    Pile &hand = side == kPlayer ? your_ : mine_;
    for (std::size_t i = hand.size(); i-- > 0;) {
        if (hand.sel[i]) {
            const int card = hand.card[i];
            hand.remove_at(i);
            score_card(card, side);
        }
    }
    for (std::size_t i = desk_.size(); i-- > 0;) {
        if (desk_.sel[i]) {
            const int card = desk_.card[i];
            desk_.remove_at(i);
            score_card(card, side);
        }
    }
    if (desk_.empty() && !finished_)
        ++score_[idx(side)];   // clearing the table scores one point
    last_ = side;
}

void Game::score_card(int card, int side)
{
    owner_[static_cast<std::size_t>(card)] = side;
    const std::size_t s = idx(side);
    const std::size_t base = side == kPlayer ? 6 : 0;
    if (card < 4) {
        ++score_[s];
        if (aces_[s] < 4)
            boxes_[base + static_cast<std::size_t>(aces_[s])] = true;
        ++aces_[s];
    } else if (card == kRomb10) {
        score_[s] += 2;
        boxes_[base + 4] = true;
    } else if (card == kPikk2) {
        ++score_[s];
        boxes_[base + 5] = true;
    }
}

// The round is over: the last taker gets what is left on the table, then the
// cards are counted. A new round starts at once.
void Game::finish_round()
{
    finished_ = true;
    for (std::size_t i = 0; i < desk_.size(); ++i)
        desk_.sel[i] = true;
    if (last_ != -1)
        take_for(last_);

    std::array<int, 2> cards{};
    std::array<int, 2> spades{};
    for (int c = 0; c < kCards; ++c) {
        const int o = owner_[static_cast<std::size_t>(c)];
        if (o == kComputer || o == kPlayer) {
            ++cards[idx(o)];
            if (colour_of(c) == kPikk)
                ++spades[idx(o)];
        }
    }
    for (int s = 0; s < 2; ++s) {
        if (cards[static_cast<std::size_t>(s)] > 26)
            score_[static_cast<std::size_t>(s)] += 2;
        if (spades[static_cast<std::size_t>(s)] > 6)
            score_[static_cast<std::size_t>(s)] += 1;
    }
    totals_[0] += score_[0];
    totals_[1] += score_[1];
    listener_.round_over(score_[0], score_[1], totals_[0], totals_[1]);
    start_round();
}

Take Game::take()
{
    if (!player_turn())
        return Take::not_your_turn;
    Busy guard(busy_);

    int count = 0;
    int sum = 0;
    for (std::size_t i = 0; i < your_.size(); ++i) {
        if (your_.sel[i]) {
            ++count;
            sum += value_of(your_.card[i]);
        }
    }
    if (sum > kMaxSum)
        return Take::too_big;
    if (count == 0)
        return Take::no_hand_card;

    int dcount = 0;
    int dsum = 0;
    for (std::size_t i = 0; i < desk_.size(); ++i) {
        if (desk_.sel[i]) {
            ++dcount;
            dsum += value_of(desk_.card[i]);
        }
    }
    if (dcount == 0)
        return Take::no_desk_card;
    if (dsum % sum != 0)
        return Take::bad_sum;

    switch (fit(desk_, your_, sum)) {
    case Fit::impossible:
        return Take::cannot;
    case Fit::two_steps:
        return Take::two_steps;
    case Fit::possible:
        break;
    }

    take_for(kPlayer);
    end_turn();
    advance();
    return Take::ok;
}

Drop Game::drop()
{
    if (!player_turn())
        return Drop::not_your_turn;
    Busy guard(busy_);

    int count = 0;
    std::size_t sel = 0;
    for (std::size_t i = 0; i < your_.size(); ++i) {
        if (your_.sel[i]) {
            ++count;
            sel = i;
        }
    }
    if (count != 1)
        return Drop::not_one_card;

    const int card = your_.card[sel];
    your_.remove_at(sel);
    desk_.add(card);
    end_turn();
    advance();
    return Drop::ok;
}

void Game::hint()
{
    if (!player_turn())
        return;
    Busy guard(busy_);
    desk_.clear_selection();
    your_.clear_selection();
    if (!search_best(desk_, your_)) {
        const int idx = lowest(your_);
        if (idx >= 0)
            your_.sel[static_cast<std::size_t>(idx)] = true;
    }
    listener_.changed();
}

void Game::toggle_desk(std::size_t index)
{
    if (!player_turn() || index >= desk_.size())
        return;
    desk_.sel[index] = !desk_.sel[index];
    listener_.changed();
}

void Game::toggle_hand(std::size_t index)
{
    if (!player_turn() || index >= your_.size())
        return;
    your_.sel[index] = !your_.sel[index];
    listener_.changed();
}

} // namespace casino
