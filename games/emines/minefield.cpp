// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "minefield.h"

#include <algorithm>
#include <cstdlib>

namespace mines {

namespace {

int clamp_int(int value, int low, int high) noexcept
{
    return std::min(std::max(value, low), high);
}

} // namespace

Field::Field(int width, int height, int mines, std::uint32_t seed)
    : rng_(seed)
{
    reset(width, height, mines);
}

void Field::reset(int width, int height, int mines)
{
    width_ = clamp_int(width, kMinSide, kMaxSide);
    height_ = clamp_int(height, kMinSide, kMaxSide);
    mines_ = clamp_int(mines, 1, width_ * height_ - 1);
    clear_cells();
}

void Field::clear_cells()
{
    const std::size_t cells = static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_);
    mark_.assign(cells, Mark::hidden);
    mine_.assign(cells, false);
    count_.assign(cells, 0);
    flags_ = 0;
    opened_ = 0;
    exploded_ = 0;
    phase_ = Phase::ready;
}

bool Field::inside(int x, int y) const noexcept
{
    return x >= 0 && y >= 0 && x < width_ && y < height_;
}

void Field::load_mines(const std::vector<int> &cells)
{
    clear_cells();
    const int total = width_ * height_;
    int placed = 0;
    for (const int cell : cells) {
        if (cell < 0 || cell >= total || mine_[static_cast<std::size_t>(cell)])
            continue;
        mine_[static_cast<std::size_t>(cell)] = true;
        ++placed;
    }
    // At least one mine and one free cell, as in every other game.
    if (placed == 0 || placed == total) {
        clear_cells();
        return;
    }
    mines_ = placed;
    count_neighbours();
    phase_ = Phase::playing;
}

void Field::place_mines(std::size_t safe)
{
    const int safe_x = static_cast<int>(safe % static_cast<std::size_t>(width_));
    const int safe_y = static_cast<int>(safe / static_cast<std::size_t>(width_));

    // The clicked cell and its neighbours are free when the field has room for it.
    std::vector<int> candidates;
    for (int y = 0; y < height_; ++y) {
        for (int x = 0; x < width_; ++x) {
            if (std::abs(x - safe_x) <= 1 && std::abs(y - safe_y) <= 1)
                continue;
            candidates.push_back(y * width_ + x);
        }
    }
    if (candidates.size() < static_cast<std::size_t>(mines_)) {
        candidates.clear();
        for (std::size_t i = 0; i < mine_.size(); ++i) {
            if (i != safe)
                candidates.push_back(static_cast<int>(i));
        }
    }
    std::shuffle(candidates.begin(), candidates.end(), rng_);
    for (int i = 0; i < mines_; ++i)
        mine_[static_cast<std::size_t>(candidates[static_cast<std::size_t>(i)])] = true;
    count_neighbours();
}

void Field::count_neighbours()
{
    for (int y = 0; y < height_; ++y) {
        for (int x = 0; x < width_; ++x) {
            int around = 0;
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    if ((dx != 0 || dy != 0) && inside(x + dx, y + dy) && mine_[index(x + dx, y + dy)])
                        ++around;
                }
            }
            count_[index(x, y)] = static_cast<std::uint8_t>(around);
        }
    }
}

void Field::flood(std::size_t start)
{
    std::vector<std::size_t> pending{start};
    while (!pending.empty()) {
        const std::size_t cell = pending.back();
        pending.pop_back();
        if (mark_[cell] != Mark::hidden)
            continue;
        mark_[cell] = Mark::open;
        ++opened_;
        if (count_[cell] != 0)
            continue;
        const int x = static_cast<int>(cell % static_cast<std::size_t>(width_));
        const int y = static_cast<int>(cell / static_cast<std::size_t>(width_));
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                if (inside(x + dx, y + dy) && mark_[index(x + dx, y + dy)] == Mark::hidden)
                    pending.push_back(index(x + dx, y + dy));
            }
        }
    }
}

void Field::open_cell(int x, int y)
{
    const std::size_t cell = index(x, y);
    if (mark_[cell] != Mark::hidden)
        return;
    if (phase_ == Phase::ready) {
        place_mines(cell);
        phase_ = Phase::playing;
    }
    if (mine_[cell]) {
        lose(cell);
        return;
    }
    flood(cell);
}

void Field::open(int x, int y)
{
    if (!inside(x, y) || (phase_ != Phase::ready && phase_ != Phase::playing))
        return;
    open_cell(x, y);
    check_win();
}

void Field::toggle_flag(int x, int y)
{
    if (!inside(x, y) || (phase_ != Phase::ready && phase_ != Phase::playing))
        return;
    Mark &m = mark_[index(x, y)];
    if (m == Mark::hidden) {
        m = Mark::flagged;
        ++flags_;
    } else if (m == Mark::flagged) {
        m = Mark::hidden;
        --flags_;
    }
}

void Field::chord(int x, int y)
{
    if (!inside(x, y) || phase_ != Phase::playing || mark_[index(x, y)] != Mark::open)
        return;
    const int wanted = count_[index(x, y)];
    if (wanted == 0)
        return;
    int flagged = 0;
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            if ((dx != 0 || dy != 0) && inside(x + dx, y + dy) && mark_[index(x + dx, y + dy)] == Mark::flagged)
                ++flagged;
        }
    }
    if (flagged != wanted)
        return;
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            if ((dx != 0 || dy != 0) && inside(x + dx, y + dy) && phase_ == Phase::playing)
                open_cell(x + dx, y + dy);
        }
    }
    check_win();
}

void Field::check_win()
{
    if (phase_ != Phase::playing)
        return;
    if (opened_ != width_ * height_ - mines_)
        return;
    phase_ = Phase::won;
    for (std::size_t i = 0; i < mark_.size(); ++i) {
        if (mine_[i] && mark_[i] != Mark::flagged) {
            mark_[i] = Mark::flagged;
            ++flags_;
        }
    }
}

void Field::lose(std::size_t cell)
{
    phase_ = Phase::lost;
    exploded_ = cell;
}

Mark Field::mark(int x, int y) const noexcept
{
    return inside(x, y) ? mark_[index(x, y)] : Mark::hidden;
}

int Field::adjacent(int x, int y) const noexcept
{
    if (!inside(x, y) || mark_[index(x, y)] != Mark::open)
        return 0;
    return count_[index(x, y)];
}

bool Field::has_mine(int x, int y) const noexcept
{
    return inside(x, y) && mine_[index(x, y)];
}

bool Field::exploded(int x, int y) const noexcept
{
    return phase_ == Phase::lost && inside(x, y) && index(x, y) == exploded_;
}

bool Field::wrong_flag(int x, int y) const noexcept
{
    return phase_ == Phase::lost && inside(x, y) && mark_[index(x, y)] == Mark::flagged && !mine_[index(x, y)];
}

} // namespace mines
