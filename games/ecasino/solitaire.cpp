// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "solitaire.h"

#include <algorithm>
#include <numeric>

namespace solitaire {

namespace {

// Enough to undo a whole game; each entry is about 52 cards.
constexpr std::size_t kMaxHistory = 2000;

} // namespace

Game::Game(std::uint32_t seed)
    : rng_(seed)
{
    new_game(false);
}

void Game::new_game(bool draw_three)
{
    std::array<int, kCards> deck{};
    std::iota(deck.begin(), deck.end(), 0);
    std::shuffle(deck.begin(), deck.end(), rng_);

    state_ = State{};
    std::size_t next = 0;
    for (std::size_t c = 0; c < static_cast<std::size_t>(kColumns); ++c) {
        for (std::size_t k = 0; k <= c; ++k)
            state_.column[c].push_back({deck[next++], k == c});
    }
    state_.stock.assign(deck.begin() + static_cast<std::ptrdiff_t>(next), deck.end());
    history_.clear();
    draw_three_ = draw_three;
    moves_ = 0;
}

bool Game::load(const State &state, bool draw_three)
{
    std::array<int, kCards> seen{};
    int total = 0;
    const auto count = [&](int card) {
        if (card < 0 || card >= kCards)
            return false;
        ++seen[static_cast<std::size_t>(card)];
        ++total;
        return true;
    };
    for (const auto &column : state.column)
        for (const Placed &p : column)
            if (!count(p.card))
                return false;
    for (const auto &pile : state.foundation)
        for (const int card : pile)
            if (!count(card))
                return false;
    for (const int card : state.stock)
        if (!count(card))
            return false;
    for (const int card : state.waste)
        if (!count(card))
            return false;
    if (total != kCards || std::any_of(seen.begin(), seen.end(), [](int n) { return n != 1; }))
        return false;
    state_ = state;
    history_.clear();
    draw_three_ = draw_three;
    moves_ = 0;
    return true;
}

void Game::remember()
{
    if (history_.size() >= kMaxHistory)
        history_.erase(history_.begin());
    history_.push_back(state_);
    ++moves_;
}

bool Game::draw()
{
    if (state_.stock.empty() && state_.waste.empty())
        return false;
    remember();
    if (state_.stock.empty()) {
        state_.stock.assign(state_.waste.rbegin(), state_.waste.rend());
        state_.waste.clear();
        return true;
    }
    const std::size_t n = std::min<std::size_t>(draw_three_ ? 3 : 1, state_.stock.size());
    for (std::size_t i = 0; i < n; ++i) {
        state_.waste.push_back(state_.stock.back());
        state_.stock.pop_back();
    }
    return true;
}

bool Game::lift(Spot from, int &first_card, std::size_t &count) const
{
    switch (from.where) {
    case Where::waste:
        if (state_.waste.empty())
            return false;
        first_card = state_.waste.back();
        count = 1;
        return true;
    case Where::foundation:
        if (from.index < 0 || from.index >= kSuits || state_.foundation[static_cast<std::size_t>(from.index)].empty())
            return false;
        first_card = state_.foundation[static_cast<std::size_t>(from.index)].back();
        count = 1;
        return true;
    case Where::tableau: {
        if (from.index < 0 || from.index >= kColumns)
            return false;
        const auto &column = state_.column[static_cast<std::size_t>(from.index)];
        if (from.depth < 0 || static_cast<std::size_t>(from.depth) >= column.size())
            return false;
        const Placed &p = column[static_cast<std::size_t>(from.depth)];
        if (!p.up)
            return false;
        first_card = p.card;
        count = column.size() - static_cast<std::size_t>(from.depth);
        return true;
    }
    case Where::stock:
        break;
    }
    return false;
}

bool Game::can_lift(Spot from) const
{
    int card = 0;
    std::size_t count = 0;
    return lift(from, card, count);
}

bool Game::can_move(Spot from, Spot to) const
{
    int card = 0;
    std::size_t count = 0;
    if (!lift(from, card, count))
        return false;

    if (to.where == Where::foundation) {
        if (count != 1 || to.index < 0 || to.index >= kSuits || from.where == Where::foundation)
            return false;
        const auto &pile = state_.foundation[static_cast<std::size_t>(to.index)];
        return colour_of(card) == to.index && value_of(card) == static_cast<int>(pile.size());
    }
    if (to.where == Where::tableau) {
        if (to.index < 0 || to.index >= kColumns)
            return false;
        if (from.where == Where::tableau && from.index == to.index)
            return false;
        const auto &column = state_.column[static_cast<std::size_t>(to.index)];
        if (column.empty())
            return value_of(card) == kKing;
        const Placed &top = column.back();
        return top.up && is_red(top.card) != is_red(card) && value_of(card) + 1 == value_of(top.card);
    }
    return false;
}

bool Game::move(Spot from, Spot to)
{
    if (!can_move(from, to))
        return false;
    int card = 0;
    std::size_t count = 0;
    (void)lift(from, card, count);

    remember();
    std::vector<Placed> carried;
    switch (from.where) {
    case Where::waste:
        carried.push_back({state_.waste.back(), true});
        state_.waste.pop_back();
        break;
    case Where::foundation: {
        auto &pile = state_.foundation[static_cast<std::size_t>(from.index)];
        carried.push_back({pile.back(), true});
        pile.pop_back();
        break;
    }
    case Where::tableau: {
        auto &column = state_.column[static_cast<std::size_t>(from.index)];
        const auto first = column.end() - static_cast<std::ptrdiff_t>(count);
        carried.assign(first, column.end());
        column.erase(first, column.end());
        if (!column.empty())
            column.back().up = true;
        break;
    }
    case Where::stock:
        break;
    }

    if (to.where == Where::foundation) {
        state_.foundation[static_cast<std::size_t>(to.index)].push_back(carried.front().card);
    } else {
        auto &column = state_.column[static_cast<std::size_t>(to.index)];
        column.insert(column.end(), carried.begin(), carried.end());
    }
    return true;
}

bool Game::to_foundation(Spot from)
{
    int card = 0;
    std::size_t count = 0;
    if (!lift(from, card, count))
        return false;
    return move(from, {Where::foundation, colour_of(card), 0});
}

bool Game::undo()
{
    if (history_.empty())
        return false;
    state_ = std::move(history_.back());
    history_.pop_back();
    moves_ = std::max(moves_ - 1, 0);
    return true;
}

bool Game::won() const noexcept
{
    return std::all_of(state_.foundation.begin(), state_.foundation.end(),
                       [](const std::vector<int> &pile) { return pile.size() == 13; });
}

} // namespace solitaire
