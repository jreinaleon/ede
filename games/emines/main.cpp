// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// eMines: minesweeper window (FLTK 1.4).

#include "Nls.h"
#include "minefield.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Widget.H>
#include <FL/fl_draw.H>

#include <algorithm>
#include <array>
#include <functional>
#include <random>
#include <string>
#include "Version.h"

namespace {

constexpr int kCell = 26;
constexpr int kMargin = 8;
constexpr int kTopBar = 74;
constexpr int kMinWindowWidth = 330;

struct Level {
    const char *name;
    int width;
    int height;
    int mines;
};

constexpr std::array<Level, 3> kLevels{{
    {N_("Beginner 9x9"), 9, 9, 10},
    {N_("Intermediate 16x16"), 16, 16, 40},
    {N_("Expert 30x16"), 30, 16, 99},
}};

constexpr Fl_Color kHiddenColor = FL_GRAY;
const Fl_Color kOpenColor = fl_rgb_color(0xde, 0xde, 0xde);

Fl_Color number_color(int n)
{
    switch (n) {
    case 1: return fl_rgb_color(0x00, 0x00, 0xff);
    case 2: return fl_rgb_color(0x00, 0x7b, 0x00);
    case 3: return fl_rgb_color(0xff, 0x00, 0x00);
    case 4: return fl_rgb_color(0x00, 0x00, 0x7b);
    case 5: return fl_rgb_color(0x7b, 0x00, 0x00);
    case 6: return fl_rgb_color(0x00, 0x7b, 0x7b);
    case 7: return FL_BLACK;
    default: return fl_rgb_color(0x55, 0x55, 0x55);
    }
}

void draw_mine(int x, int y)
{
    const int cx = x + kCell / 2;
    const int cy = y + kCell / 2;
    fl_color(FL_BLACK);
    fl_line_style(FL_SOLID, 2);
    fl_line(cx - 8, cy, cx + 8, cy);
    fl_line(cx, cy - 8, cx, cy + 8);
    fl_line(cx - 6, cy - 6, cx + 6, cy + 6);
    fl_line(cx - 6, cy + 6, cx + 6, cy - 6);
    fl_line_style(FL_SOLID, 0);
    fl_pie(cx - 6, cy - 6, 13, 13, 0, 360);
    fl_color(FL_WHITE);
    fl_rectf(cx - 3, cy - 3, 3, 3);
}

void draw_flag(int x, int y)
{
    fl_color(FL_BLACK);
    fl_rectf(x + 6, y + kCell - 8, 14, 3);
    fl_rectf(x + 12, y + 5, 2, kCell - 11);
    fl_color(FL_RED);
    fl_polygon(x + 13, y + 5, x + 13, y + 14, x + 6, y + 9);
}

// The field on the screen: it takes the mouse and the keys.
class Board final : public Fl_Widget {
public:
    explicit Board(mines::Field &field)
        : Fl_Widget(0, 0, 10, 10),
          field_(field)
    {
        box(FL_NO_BOX);
    }

    void on_change(std::function<void()> callback) { changed_ = std::move(callback); }

    void fit()
    {
        size(field_.width() * kCell, field_.height() * kCell);
        cursor_x_ = std::min(cursor_x_, field_.width() - 1);
        cursor_y_ = std::min(cursor_y_, field_.height() - 1);
    }

protected:
    void draw() override
    {
        for (int cy = 0; cy < field_.height(); ++cy) {
            for (int cx = 0; cx < field_.width(); ++cx)
                draw_cell(x() + cx * kCell, y() + cy * kCell, cx, cy);
        }
        if (Fl::focus() == this && field_.phase() != mines::Phase::won && field_.phase() != mines::Phase::lost) {
            fl_color(FL_BLACK);
            fl_line_style(FL_DASH, 2);
            fl_rect(x() + cursor_x_ * kCell + 2, y() + cursor_y_ * kCell + 2, kCell - 4, kCell - 4);
            fl_line_style(FL_SOLID, 0);
        }
    }

    int handle(int event) override
    {
        switch (event) {
        case FL_FOCUS:
        case FL_UNFOCUS:
            redraw();
            return 1;
        case FL_PUSH: {
            Fl::focus(this);
            const int cx = (Fl::event_x() - x()) / kCell;
            const int cy = (Fl::event_y() - y()) / kCell;
            if (Fl::event_x() < x() || Fl::event_y() < y() || !field_.inside(cx, cy))
                return 1;
            cursor_x_ = cx;
            cursor_y_ = cy;
            switch (Fl::event_button()) {
            case FL_LEFT_MOUSE: act_open(cx, cy); break;
            case FL_MIDDLE_MOUSE: field_.chord(cx, cy); break;
            case FL_RIGHT_MOUSE: field_.toggle_flag(cx, cy); break;
            default: break;
            }
            update();
            return 1;
        }
        case FL_KEYBOARD:
            return key(Fl::event_key());
        default:
            return 0;
        }
    }

private:
    int key(int k)
    {
        switch (k) {
        case FL_Left: cursor_x_ = std::max(cursor_x_ - 1, 0); break;
        case FL_Right: cursor_x_ = std::min(cursor_x_ + 1, field_.width() - 1); break;
        case FL_Up: cursor_y_ = std::max(cursor_y_ - 1, 0); break;
        case FL_Down: cursor_y_ = std::min(cursor_y_ + 1, field_.height() - 1); break;
        case ' ':
        case FL_Enter:
        case FL_KP_Enter: act_open(cursor_x_, cursor_y_); break;
        case 'f': field_.toggle_flag(cursor_x_, cursor_y_); break;
        default: return 0;
        }
        update();
        return 1;
    }

    // A click on a number opens its neighbours, as the middle button does.
    void act_open(int cx, int cy)
    {
        if (field_.mark(cx, cy) == mines::Mark::open)
            field_.chord(cx, cy);
        else
            field_.open(cx, cy);
    }

    void update()
    {
        redraw();
        if (changed_)
            changed_();
    }

    void draw_cell(int px, int py, int cx, int cy) const
    {
        const mines::Mark mark = field_.mark(cx, cy);
        const bool lost = field_.phase() == mines::Phase::lost;
        if (mark == mines::Mark::open) {
            fl_draw_box(FL_THIN_DOWN_BOX, px, py, kCell, kCell, kOpenColor);
            const int n = field_.adjacent(cx, cy);
            if (n > 0) {
                fl_color(number_color(n));
                fl_font(FL_HELVETICA_BOLD, 16);
                fl_draw(std::to_string(n).c_str(), px, py, kCell, kCell, FL_ALIGN_CENTER);
            }
            return;
        }
        if (lost && field_.exploded(cx, cy)) {
            fl_draw_box(FL_THIN_DOWN_BOX, px, py, kCell, kCell, FL_RED);
            draw_mine(px, py);
        } else if (lost && field_.has_mine(cx, cy) && mark != mines::Mark::flagged) {
            fl_draw_box(FL_THIN_DOWN_BOX, px, py, kCell, kCell, kOpenColor);
            draw_mine(px, py);
        } else if (lost && field_.wrong_flag(cx, cy)) {
            fl_draw_box(FL_THIN_DOWN_BOX, px, py, kCell, kCell, kOpenColor);
            draw_mine(px, py);
            fl_color(FL_RED);
            fl_line_style(FL_SOLID, 3);
            fl_line(px + 3, py + 3, px + kCell - 4, py + kCell - 4);
            fl_line(px + 3, py + kCell - 4, px + kCell - 4, py + 3);
            fl_line_style(FL_SOLID, 0);
        } else {
            fl_draw_box(FL_UP_BOX, px, py, kCell, kCell, kHiddenColor);
            if (mark == mines::Mark::flagged)
                draw_flag(px, py);
        }
    }

    mines::Field &field_;
    std::function<void()> changed_;
    int cursor_x_ = 0;
    int cursor_y_ = 0;
};

class MainWindow final : public Fl_Double_Window {
public:
    MainWindow()
        : Fl_Double_Window(kMinWindowWidth, 300, "eMines"),
          field_(kLevels[0].width, kLevels[0].height, kLevels[0].mines, std::random_device{}())
    {
        begin();
        level_ = new Fl_Choice(kMargin, kMargin, 170, 28);
        for (const Level &l : kLevels)
            level_->add(_(l.name));
        level_->value(0);
        level_->tooltip(_("Board size and number of mines"));
        level_->callback([](Fl_Widget *, void *d) { static_cast<MainWindow *>(d)->new_game(true); }, this);

        new_button_ = new Fl_Button(kMargin + 178, kMargin, 100, 28, _("New game"));
        new_button_->callback([](Fl_Widget *, void *d) { static_cast<MainWindow *>(d)->new_game(false); }, this);

        mines_box_ = new Fl_Box(kMargin, 40, 90, 26);
        status_box_ = new Fl_Box(kMargin + 90, 40, 100, 26);
        time_box_ = new Fl_Box(kMargin + 190, 40, 90, 26);
        for (Fl_Box *b : {mines_box_, status_box_, time_box_}) {
            b->box(FL_THIN_DOWN_BOX);
            b->color(FL_WHITE);
            b->labelcolor(FL_BLACK);
            b->labelfont(FL_HELVETICA_BOLD);
        }
        mines_box_->tooltip(_("Mines minus flags"));
        time_box_->tooltip(_("Seconds since the first move"));

        board_ = new Board(field_);
        board_->on_change([this] { sync(); });
        end();

        arrange();
        sync();
        Fl::focus(board_);
    }

    ~MainWindow() override { Fl::remove_timeout(tick, this); }

private:
    static void tick(void *data)
    {
        auto *self = static_cast<MainWindow *>(data);
        ++self->seconds_;
        self->sync();
        if (self->field_.phase() == mines::Phase::playing)
            Fl::repeat_timeout(1.0, tick, self);
    }

    void new_game(bool level_changed)
    {
        Fl::remove_timeout(tick, this);
        seconds_ = 0;
        timing_ = false;
        const Level &l = kLevels[static_cast<std::size_t>(std::max(level_->value(), 0))];
        if (level_changed)
            field_.reset(l.width, l.height, l.mines);
        else
            field_.restart();
        arrange();
        sync();
        Fl::focus(board_);
    }

    // Sizes the window and the board for the level, with the board in the middle.
    void arrange()
    {
        board_->fit();
        const int board_w = board_->w();
        const int win_w = std::max(kMinWindowWidth, board_w + 2 * kMargin);
        const int win_h = kTopBar + board_->h() + kMargin;
        size_range(win_w, win_h, win_w, win_h);
        Fl_Double_Window::resize(x(), y(), win_w, win_h);

        board_->position((win_w - board_w) / 2, kTopBar);
        const int bar_w = win_w - 2 * kMargin;
        mines_box_->resize(kMargin, 40, 90, 26);
        time_box_->resize(kMargin + bar_w - 90, 40, 90, 26);
        status_box_->resize(kMargin + 96, 40, bar_w - 192, 26);
        new_button_->resize(win_w - kMargin - 100, kMargin, 100, 28);
        redraw();
    }

    void sync()
    {
        const mines::Phase phase = field_.phase();
        if (phase == mines::Phase::playing && !timing_) {
            timing_ = true;
            Fl::add_timeout(1.0, tick, this);
        }
        if (phase == mines::Phase::won || phase == mines::Phase::lost)
            Fl::remove_timeout(tick, this);

        mines_text_ = _("Mines ") + std::to_string(field_.flags_left());
        time_text_ = _("Time ") + std::to_string(seconds_);
        mines_box_->label(mines_text_.c_str());
        time_box_->label(time_text_.c_str());
        status_box_->label(phase == mines::Phase::won ? _("You won!") : phase == mines::Phase::lost ? _("Boom!") : "");
        status_box_->labelcolor(phase == mines::Phase::won ? fl_rgb_color(0, 0x70, 0) : FL_RED);
        mines_box_->redraw();
        time_box_->redraw();
        status_box_->redraw();
        board_->redraw();
    }

    mines::Field field_;
    Fl_Choice *level_ = nullptr;
    Fl_Button *new_button_ = nullptr;
    Fl_Box *mines_box_ = nullptr;
    Fl_Box *status_box_ = nullptr;
    Fl_Box *time_box_ = nullptr;
    Board *board_ = nullptr;
    std::string mines_text_;
    std::string time_text_;
    int seconds_ = 0;
    bool timing_ = false;
};

} // namespace

int main(int argc, char *argv[])
{
    if (ede_games_version(argc, argv, "emines"))
        return 0;

    ede_games_nls("emines", EMINES_LOCALEDIR);

    MainWindow window;
    window.xclass("emines");
    window.show(argc, argv);
    return Fl::run();
}
