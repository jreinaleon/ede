// SPDX-License-Identifier: GPL-2.0-or-later
// eColourKiller board widget (FLTK 1.4).

#include "Nls.h"
#include "Board.h"

#include <FL/Enumerations.H>
#include <FL/Fl.H>
#include <FL/Fl_Shared_Image.H>
#include <FL/fl_ask.H>
#include <FL/fl_draw.H>

#include <format>
#include <string>

namespace {

constexpr std::array<std::pair<int, int>, 4> kNeighbours{{{-1, 0}, {1, 0}, {0, -1}, {0, 1}}};

// Game image shown behind the empty cells, installed next to the game.
constexpr const char *kBackgroundFile = EDE_GAMES_DATA_DIR "/desktop.gif";

// Points awarded for removing a group of n cells.
int group_score(int n) noexcept
{
    return (n - 1) * (n - 2) / 2;
}

// Maps a widget-relative pixel position to a cell index, -1 when outside.
int to_cell(int pos, int cell_size, int cells) noexcept
{
    if (pos < 0 || cell_size <= 0) return -1;
    const int idx = pos / cell_size;
    return idx < cells ? idx : -1;
}

} // namespace

Board::Board(int x, int y, int w, int h)
    : Fl_Widget(x, y, w, h, nullptr),
      colours_{FL_RED, fl_darker(FL_GREEN), FL_BLUE},
      rng_(std::random_device{}())
{
    box(FL_DOWN_BOX);

    if (Fl_Shared_Image *img = Fl_Shared_Image::get(kBackgroundFile);
        img != nullptr && !img->fail()) {
        background_ = img;
    } else if (img != nullptr) {
        img->release();
    }

    new_game();
}

Board::~Board()
{
    if (background_ != nullptr) {
        background_->release();
    }
}

bool Board::in_range(int x, int y) const noexcept
{
    return x >= 0 && x < columns && y >= 0 && y < rows;
}

Board::Cell &Board::cell(int x, int y) noexcept
{
    return cells_[static_cast<std::size_t>(y * columns + x)];
}

const Board::Cell &Board::cell(int x, int y) const noexcept
{
    return cells_[static_cast<std::size_t>(y * columns + x)];
}

bool Board::has_neighbour(int x, int y) const noexcept
{
    if (!in_range(x, y)) return false;
    const Fl_Color colour = cell(x, y).colour;
    if (colour == 0) return false;

    for (const auto &[dx, dy] : kNeighbours) {
        const int nx = x + dx;
        const int ny = y + dy;
        if (in_range(nx, ny) && cell(nx, ny).colour == colour) return true;
    }
    return false;
}

void Board::new_game()
{
    std::uniform_int_distribution<std::size_t> pick(0, colours_.size() - 1);
    for (Cell &c : cells_) {
        c.colour = colours_[pick(rng_)];
        c.selected = false;
    }
    score_ = 0;
    notify_score();
    redraw();
}

std::pair<int, int> Board::board_origin_and_cell(int &cell_w, int &cell_h) const
{
    const int inner_w = w() - Fl::box_dw(box());
    const int inner_h = h() - Fl::box_dh(box());
    cell_w = inner_w / columns;
    cell_h = inner_h / rows;

    const int used_w = cell_w * columns;
    const int used_h = cell_h * rows;
    const int ox = x() + Fl::box_dx(box()) + (inner_w - used_w) / 2;
    const int oy = y() + Fl::box_dy(box()) + (inner_h - used_h) / 2;
    return {ox, oy};
}

void Board::draw()
{
    draw_box();

    int cw = 0;
    int ch = 0;
    const auto [ox, oy] = board_origin_and_cell(cw, ch);
    if (cw <= 0 || ch <= 0) return;

    const int bw = cw * columns;
    const int bh = ch * rows;

    fl_push_clip(ox, oy, bw, bh);

    if (background_ != nullptr && background_->w() > 0 && background_->h() > 0) {
        for (int yy = oy; yy < oy + bh; yy += background_->h()) {
            for (int xx = ox; xx < ox + bw; xx += background_->w()) {
                background_->draw(xx, yy);
            }
        }
    } else {
        fl_rectf(ox, oy, bw, bh, color());
    }

    for (int y = 0; y < rows; ++y) {
        for (int x = 0; x < columns; ++x) {
            const Cell &c = cell(x, y);
            if (c.colour == 0) continue;

            const Fl_Color shown = c.selected
                                       ? fl_color_average(c.colour, FL_WHITE, 0.5f)
                                       : c.colour;
            fl_draw_box(FL_UP_BOX, ox + x * cw, oy + y * ch, cw, ch, shown);
        }
    }

    fl_pop_clip();
}

int Board::flood_select(int x, int y, bool select)
{
    const Fl_Color target = cell(x, y).colour;
    std::vector<std::pair<int, int>> todo{{x, y}};
    cell(x, y).selected = select;

    int count = 0;
    while (!todo.empty()) {
        const auto [cx, cy] = todo.back();
        todo.pop_back();
        ++count;

        for (const auto &[dx, dy] : kNeighbours) {
            const int nx = cx + dx;
            const int ny = cy + dy;
            if (!in_range(nx, ny)) continue;

            Cell &n = cell(nx, ny);
            if (n.colour == target && n.selected != select) {
                n.selected = select;
                todo.emplace_back(nx, ny);
            }
        }
    }
    return count;
}

int Board::flood_delete(int x, int y)
{
    const Fl_Color target = cell(x, y).colour;
    std::vector<std::pair<int, int>> todo{{x, y}};
    cell(x, y) = Cell{};

    int count = 0;
    while (!todo.empty()) {
        const auto [cx, cy] = todo.back();
        todo.pop_back();
        ++count;

        for (const auto &[dx, dy] : kNeighbours) {
            const int nx = cx + dx;
            const int ny = cy + dy;
            if (in_range(nx, ny) && cell(nx, ny).colour == target) {
                cell(nx, ny) = Cell{};
                todo.emplace_back(nx, ny);
            }
        }
    }
    return count;
}

void Board::select_at(int x, int y, bool select)
{
    int count = 0;
    if (in_range(x, y) && has_neighbour(x, y)) {
        count = flood_select(x, y, select);
        redraw();
    }
    notify_selection(count);
}

void Board::delete_at(int x, int y)
{
    if (!in_range(x, y) || !has_neighbour(x, y)) return;

    clear_selection();
    const int removed = flood_delete(x, y);
    pack();

    score_ += group_score(removed);
    notify_score();
    redraw();
    check_end();
}

void Board::clear_selection() noexcept
{
    for (Cell &c : cells_) c.selected = false;
}

void Board::pack()
{
    // Let the cells of every column fall to the bottom.
    std::array<bool, columns> column_used{};
    for (int x = 0; x < columns; ++x) {
        std::vector<Cell> stack;
        for (int y = rows - 1; y >= 0; --y) {
            if (cell(x, y).colour != 0) stack.push_back(cell(x, y));
        }
        column_used[static_cast<std::size_t>(x)] = !stack.empty();

        std::size_t k = 0;
        for (int y = rows - 1; y >= 0; --y) {
            cell(x, y) = k < stack.size() ? stack[k++] : Cell{};
        }
    }

    // Then close the gaps between columns.
    int dst = 0;
    for (int src = 0; src < columns; ++src) {
        if (!column_used[static_cast<std::size_t>(src)]) continue;
        if (dst != src) {
            for (int y = 0; y < rows; ++y) cell(dst, y) = cell(src, y);
        }
        ++dst;
    }
    for (; dst < columns; ++dst) {
        for (int y = 0; y < rows; ++y) cell(dst, y) = Cell{};
    }
}

void Board::check_end()
{
    for (int y = 0; y < rows; ++y) {
        for (int x = 0; x < columns; ++x) {
            if (has_neighbour(x, y)) return;
        }
    }

    fl_alert("%s", std::vformat(_("Game over!\nYour score is {}"), std::make_format_args(score_)).c_str());
    new_game();
}

void Board::notify_score()
{
    if (score_changed_) score_changed_(score_);
}

void Board::notify_selection(int count)
{
    if (selection_changed_) selection_changed_(count);
}

int Board::handle(int event)
{
    int cw = 0;
    int ch = 0;
    const auto [ox, oy] = board_origin_and_cell(cw, ch);
    const int x = to_cell(Fl::event_x() - ox, cw, columns);
    const int y = to_cell(Fl::event_y() - oy, ch, rows);

    switch (event) {
    case FL_PUSH:
        clicked_x_ = x;
        clicked_y_ = y;
        return 1;

    case FL_RELEASE:
        // A group is only removed when press and release are on the same cell.
        if (x != clicked_x_ || y != clicked_y_) return 1;

        if (in_range(x, y)) delete_at(x, y);
        last_x_ = -1;
        last_y_ = -1;
        [[fallthrough]];

    case FL_MOVE:
        // Hovering a cell selects the group under the pointer.
        if (x != last_x_ || y != last_y_) {
            if (in_range(last_x_, last_y_)) select_at(last_x_, last_y_, false);
            last_x_ = x;
            last_y_ = y;
            if (in_range(x, y)) {
                select_at(x, y, true);
            } else {
                notify_selection(0);
            }
        }
        return 1;

    default:
        return Fl_Widget::handle(event);
    }
}
