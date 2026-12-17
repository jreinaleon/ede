// SPDX-License-Identifier: GPL-2.0-or-later
// eQubix game rules and computer player.
//
// The move search is the one from the original Qubix (Bill Spitzak, Frank
// Siegert). Only the random generator and the containers are new.

#include "game.h"

#include <libintl.h>

#include <algorithm>

namespace {

// The 76 lines of the 4x4x4 cube, four cells each.
constexpr std::array<int, 4 * Game::line_count> lines = {
    1, 2, 3, 4,       8, 7, 6, 5,       12, 11, 10, 9,      13, 14, 15, 16,
    20, 19, 18, 17,   21, 22, 23, 24,   25, 26, 27, 28,     32, 31, 30, 29,
    36, 35, 34, 33,   37, 38, 39, 40,   41, 42, 43, 44,     48, 47, 46, 45,
    49, 50, 51, 52,   56, 55, 54, 53,   60, 59, 58, 57,     61, 62, 63, 64,

    1, 5, 9, 13,      14, 10, 6, 2,     15, 11, 7, 3,       4, 8, 12, 16,
    29, 25, 21, 17,   18, 22, 26, 30,   19, 23, 27, 31,     32, 28, 24, 20,
    45, 41, 37, 33,   34, 38, 42, 46,   35, 39, 43, 47,     48, 44, 40, 36,
    49, 53, 57, 61,   62, 58, 54, 50,   63, 59, 55, 51,     52, 56, 60, 64,

    1, 17, 33, 49,    53, 37, 21, 5,    57, 41, 25, 9,      13, 29, 45, 61,
    50, 34, 18, 2,    6, 22, 38, 54,    10, 26, 42, 58,     62, 46, 30, 14,
    51, 35, 19, 3,    7, 23, 39, 55,    11, 27, 43, 59,     63, 47, 31, 15,
    4, 20, 36, 52,    56, 40, 24, 8,    60, 44, 28, 12,     16, 32, 48, 64,

    1, 6, 11, 16,     32, 27, 22, 17,   48, 43, 38, 33,     49, 54, 59, 64,
    13, 10, 7, 4,     20, 23, 26, 29,   36, 39, 42, 45,     61, 58, 55, 52,
    1, 21, 41, 61,    62, 42, 22, 2,    63, 43, 23, 3,      4, 24, 44, 64,
    49, 37, 25, 13,   14, 26, 38, 50,   15, 27, 39, 51,     52, 40, 28, 16,
    1, 18, 35, 52,    56, 39, 22, 5,    60, 43, 26, 9,      13, 30, 47, 64,
    49, 34, 19, 4,    8, 23, 38, 53,    12, 27, 42, 57,     61, 46, 31, 16,

    1, 22, 43, 64,    49, 38, 27, 16,   61, 42, 23, 4,      13, 26, 39, 52,
};

const char *tr(const char *text)
{
    return gettext(text);
}

} // namespace

Game::Game()
    : rng_(std::random_device{}())
{
    new_game();
}

void Game::new_game()
{
    board_.fill(empty);
    history_.clear();
    win_row_ = 0;
    mark_count_ = 0;
    playerblack_ = false;
    preview_cell_ = 0;
    remark_ = nullptr;
}

int Game::cell(int index) const noexcept
{
    if (index < 1 || index > cell_count) return empty;
    return board_[static_cast<std::size_t>(index)];
}

bool Game::is_winning_cell(int index) const noexcept
{
    if (win_row_ == 0) return false;
    const std::size_t base = static_cast<std::size_t>(4 * (win_row_ - 1));
    return std::find(lines.begin() + static_cast<std::ptrdiff_t>(base),
                     lines.begin() + static_cast<std::ptrdiff_t>(base + 4), index)
           != lines.begin() + static_cast<std::ptrdiff_t>(base + 4);
}

int Game::line_sum(int line) const noexcept
{
    if (line < 0 || line >= line_count) return -1;
    int sum = 0;
    for (std::size_t j = 0; j < 4; ++j) {
        sum += board_[static_cast<std::size_t>(lines[static_cast<std::size_t>(4 * line) + j])];
    }
    return sum;
}

int Game::find_in_line(int value, int line) const noexcept
{
    // Same search order as the original: cells 2, 3, 1, 4 of the line.
    const std::size_t base = static_cast<std::size_t>(4 * line);
    constexpr std::array<std::size_t, 4> order{1, 2, 0, 3};
    for (std::size_t k : order) {
        const int index = lines[base + k];
        if (board_[static_cast<std::size_t>(index)] == value) return index;
    }
    return 0;
}

void Game::mark_line(int line) noexcept
{
    const std::size_t base = static_cast<std::size_t>(4 * line);
    for (std::size_t j = 0; j < 4; ++j) {
        const auto index = static_cast<std::size_t>(lines[base + j]);
        if (board_[index] == empty) {
            board_[index] = mark;
            ++mark_count_;
        }
    }
}

void Game::erase_marks() noexcept
{
    for (std::size_t i = board_.size() - 1; i >= 1; --i) {
        if (board_[i] == mark) board_[i] = empty;
    }
    mark_count_ = 0;
}

void Game::flip_board() noexcept
{
    for (int &v : board_) {
        if (v == player) {
            v = computer;
        } else if (v == computer) {
            v = player;
        }
    }
}

int Game::make_move()
{
    // Every return path below first clears the marks, as the original did.
    auto finish = [this](int move) {
        erase_marks();
        return move;
    };

    // Win the game or block a line of three.
    for (int i = 0; i < line_count; ++i) {
        const int line = line_sum(i);
        if (line == 4 * player) {
            remark_ = tr("Rats.  You win.");
            win_row_ = i + 1;
            return 0;
        }
        if (line == 4 * computer) {
            remark_ = tr("I win!");
            win_row_ = i + 1;
            return 0;
        }
    }

    for (int i = 0; i < line_count; ++i) {
        if (line_sum(i) == 3 * computer) {
            remark_ = tr("I win!");
            win_row_ = i + 1;
            return find_in_line(empty, i);
        }
    }

    for (int i = 0; i < line_count; ++i) {
        if (line_sum(i) == 3 * player) {
            remark_ = tr("I'll block that.");
            return find_in_line(empty, i);
        }
    }

    int move = 0;

    // The computer tries to make crossed triples.
    for (int i = 0; i < line_count; ++i) {
        const int line = line_sum(i);
        if (line == 2 * computer) {
            mark_line(i);
        } else if (line == 2 * computer + mark || line == 2 * computer + 2 * mark) {
            remark_ = tr("Let's see you get out of this...");
            move = find_in_line(mark, i);
            return finish(move);
        }
    }

    // The computer tries to force a crossed triple.
    if (mark_count_ > 0) {
        for (int i = 0; i < line_count; ++i) {
            const int line = line_sum(i);
            if (line == computer + 2 * mark || line == computer + 3 * mark) {
                remark_ = tr("You've had it now...");
                move = find_in_line(mark, i);
                return finish(move);
            }
            if (line == 3 * mark || line == 4 * mark) {
                remark_ = tr("You have to block my triple...");
                move = find_in_line(mark, i);
                return finish(move);
            }
            if (line == 2 * mark) {
                remark_ = tr("Look carefully or you will lose...");
                move = find_in_line(empty, i);
            }
        }
    }

    erase_marks();
    for (int i = 0; i < line_count; ++i) {
        const int line = line_sum(i);
        if (line == 2 * player) {
            mark_line(i);
        } else if (line == 2 * player + mark || line == 2 * player + 2 * mark) {
            remark_ = tr("You'll have to be more clever than that.");
            move = find_in_line(mark, i);
            return finish(move);
        }
    }

    // Block the good players.
    if (mark_count_ > 0) {
        for (int i = 0; i < line_count; ++i) {
            const int line = line_sum(i);
            if (line == player + 2 * mark || line == player + 3 * mark) {
                remark_ = tr("This should mess up your plans.");
                move = find_in_line(mark, i);
                return finish(move);
            }
            if (line == 2 * mark || line == 3 * mark || line == 4 * mark) {
                remark_ = tr("Are you trying something?");
                move = find_in_line(mark, i);
            } else if (move == 0 && line > computer && line < computer + 4 * mark) {
                remark_ = nullptr;
                move = find_in_line(mark, i);
            }
        }
    }
    if (move != 0) return finish(move);

    // A random move on a line that does not hold both kinds of piece.
    // The original starts at line 1 and skips line 0; kept as it was.
    erase_marks();
    for (int i = 1; i < line_count; ++i) {
        const int line = line_sum(i);
        if (!((line & 7 * player) && (line & 7 * computer))) {
            mark_line(i);
        }
    }
    if (mark_count_ > 0) {
        remark_ = nullptr;
        std::uniform_int_distribution<int> pick(1, cell_count);
        do {
            move = pick(rng_);
        } while (board_[static_cast<std::size_t>(move)] != mark);
    } else {
        remark_ = tr("Tie game!");
    }

    return finish(move);
}

void Game::computer_move()
{
    const int move = make_move();
    erase_marks();
    if (move != 0) board_[static_cast<std::size_t>(move)] = computer;
    history_.push_back(move);
}

void Game::flip_sides()
{
    flip_board();
    playerblack_ = !playerblack_;
    if (!history_.empty() && history_.back() == 0) {
        history_.pop_back();
    } else {
        computer_move();
    }
}

void Game::undo()
{
    if (history_.size() < 2) return;
    board_[static_cast<std::size_t>(history_.back())] = empty;
    history_.pop_back();
    board_[static_cast<std::size_t>(history_.back())] = empty;
    history_.pop_back();
    win_row_ = 0;
}

int Game::nearest_empty_cell(double mx, double my, const Projection &p) const
{
    double best = 0.25;
    int found = 0;
    // Same visiting order as the original, so ties resolve the same way.
    for (int a = 0; a < 4; ++a) {
        const double y = -1.5 + a;
        for (int c = 0; c < 4; ++c) {
            const double z = -1.5 + c;
            for (int b = 0; b < 4; ++b) {
                const double x = -1.5 + b;
                const int index = 16 * a + 4 * b + c + 1;
                if (board_[static_cast<std::size_t>(index)] != empty) continue;
                const double d = p.distance(mx, my, x, y, z);
                if (d <= best) {
                    best = d;
                    found = index;
                }
            }
        }
    }
    return found;
}

void Game::clear_preview() noexcept
{
    if (preview_cell_ != 0) {
        board_[static_cast<std::size_t>(preview_cell_)] = empty;
        preview_cell_ = 0;
    }
}

void Game::preview_at(double mx, double my, const Projection &p)
{
    clear_preview();
    if (win_row_ != 0) return;

    const int cell = nearest_empty_cell(mx, my, p);
    if (cell == 0) return;

    board_[static_cast<std::size_t>(cell)] = player;
    preview_cell_ = cell;
}

void Game::play_at(double mx, double my, const Projection &p)
{
    clear_preview();
    if (win_row_ != 0) return;

    const int cell = nearest_empty_cell(mx, my, p);
    if (cell == 0) return;

    board_[static_cast<std::size_t>(cell)] = player;
    history_.push_back(cell);
    computer_move();
}
