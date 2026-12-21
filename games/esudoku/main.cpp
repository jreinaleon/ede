// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// eSudoku: the window (FLTK 1.4).

#include "Nls.h"
#include "sudoku.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Toggle_Button.H>
#include <FL/Fl_Widget.H>
#include <FL/fl_draw.H>

#include <algorithm>
#include <array>
#include <functional>
#include <random>
#include <string>
#include <utility>
#include "Version.h"

namespace {

constexpr int kCell = 48;
constexpr int kGridSize = 9 * kCell;
constexpr int kMargin = 10;
constexpr int kTopBar = 76;
constexpr int kKeypadHeight = 40;

const Fl_Color kPaper = FL_WHITE;
const Fl_Color kSelected = fl_rgb_color(0xff, 0xf0, 0x9a);
const Fl_Color kSameDigit = fl_rgb_color(0xc8, 0xdc, 0xf5);
const Fl_Color kPeers = fl_rgb_color(0xee, 0xf1, 0xf6);
const Fl_Color kGivenInk = FL_BLACK;
const Fl_Color kPlayerInk = fl_rgb_color(0x10, 0x40, 0xc0);
const Fl_Color kWrongInk = fl_rgb_color(0xd0, 0x10, 0x10);
const Fl_Color kNoteInk = fl_rgb_color(0x50, 0x50, 0x50);

// The 9x9 grid: it takes the mouse and the keys.
class GridWidget final : public Fl_Widget {
public:
    explicit GridWidget(sudoku::Game &game)
        : Fl_Widget(0, 0, kGridSize, kGridSize),
          game_(game)
    {
        box(FL_NO_BOX);
    }

    void on_change(std::function<void()> callback) { changed_ = std::move(callback); }
    void set_notes_mode(bool on) { notes_mode_ = on; }
    [[nodiscard]] std::size_t selected() const noexcept { return selected_; }
    void mark_wrong(bool on)
    {
        show_wrong_ = on;
        redraw();
    }

    // The digit of the keypad or the keyboard (0 erases).
    void enter(int digit)
    {
        if (game_.set(selected_, digit, notes_mode_ && digit != 0)) {
            show_wrong_ = false;
            update();
        }
    }

    void give_hint()
    {
        if (game_.hint(selected_)) {
            show_wrong_ = false;
            update();
        }
    }

protected:
    void draw() override
    {
        fl_rectf(x(), y(), kGridSize, kGridSize, kPaper);
        const int sel_value = game_.value(selected_);
        const std::size_t sel_row = selected_ / 9;
        const std::size_t sel_col = selected_ % 9;

        for (std::size_t i = 0; i < sudoku::kCells; ++i) {
            const int px = x() + static_cast<int>(i % 9) * kCell;
            const int py = y() + static_cast<int>(i / 9) * kCell;
            Fl_Color bg = kPaper;
            if (i == selected_)
                bg = kSelected;
            else if (sel_value != 0 && game_.value(i) == sel_value)
                bg = kSameDigit;
            else if (i / 9 == sel_row || i % 9 == sel_col)
                bg = kPeers;
            fl_rectf(px, py, kCell, kCell, bg);
            draw_digit(px, py, i);
        }

        // Thin lines between the cells, thick ones between the boxes.
        fl_color(fl_rgb_color(0x90, 0x90, 0x90));
        fl_line_style(FL_SOLID, 1);
        for (int k = 0; k <= 9; ++k) {
            if (k % 3 == 0)
                continue;
            fl_line(x() + k * kCell, y(), x() + k * kCell, y() + kGridSize);
            fl_line(x(), y() + k * kCell, x() + kGridSize, y() + k * kCell);
        }
        fl_color(FL_BLACK);
        fl_line_style(FL_SOLID, 3);
        for (int k = 0; k <= 9; k += 3) {
            fl_line(x() + k * kCell, y(), x() + k * kCell, y() + kGridSize);
            fl_line(x(), y() + k * kCell, x() + kGridSize, y() + k * kCell);
        }
        fl_line_style(FL_SOLID, 0);
        if (Fl::focus() == this) {
            fl_color(fl_rgb_color(0x10, 0x40, 0xc0));
            fl_line_style(FL_SOLID, 3);
            fl_rect(x() + static_cast<int>(sel_col) * kCell + 2, y() + static_cast<int>(sel_row) * kCell + 2,
                    kCell - 4, kCell - 4);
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
            if (Fl::event_x() >= x() && Fl::event_y() >= y() && cx >= 0 && cx < 9 && cy >= 0 && cy < 9) {
                selected_ = static_cast<std::size_t>(cy * 9 + cx);
                redraw();
            }
            return 1;
        }
        case FL_KEYBOARD:
            return key(Fl::event_key(), Fl::event_text());
        default:
            return 0;
        }
    }

private:
    int key(int k, const char *text)
    {
        const std::size_t row = selected_ / 9;
        const std::size_t col = selected_ % 9;
        switch (k) {
        case FL_Left: if (col > 0) --selected_; break;
        case FL_Right: if (col < 8) ++selected_; break;
        case FL_Up: if (row > 0) selected_ -= 9; break;
        case FL_Down: if (row < 8) selected_ += 9; break;
        case FL_BackSpace:
        case FL_Delete:
        case '0': enter(0); return 1;
        default:
            if (k >= FL_KP + '1' && k <= FL_KP + '9') {
                enter(k - FL_KP);
                return 1;
            }
            if (text != nullptr && text[0] >= '1' && text[0] <= '9' && text[1] == '\0') {
                enter(text[0] - '0');
                return 1;
            }
            return 0;
        }
        redraw();
        return 1;
    }

    void draw_digit(int px, int py, std::size_t i) const
    {
        const int value = game_.value(i);
        if (value != 0) {
            Fl_Color ink = game_.is_given(i) ? kGivenInk : kPlayerInk;
            if (game_.conflict(i) || (show_wrong_ && game_.wrong(i)))
                ink = kWrongInk;
            fl_color(ink);
            fl_font(game_.is_given(i) ? FL_HELVETICA_BOLD : FL_HELVETICA, 28);
            fl_draw(std::to_string(value).c_str(), px, py, kCell, kCell, FL_ALIGN_CENTER);
            return;
        }
        const unsigned notes = game_.notes(i);
        if (notes == 0)
            return;
        fl_color(kNoteInk);
        fl_font(FL_HELVETICA, 12);
        for (unsigned d = 1; d <= 9; ++d) {
            if ((notes & (1u << d)) == 0)
                continue;
            const int nx = px + static_cast<int>((d - 1) % 3) * (kCell / 3);
            const int ny = py + static_cast<int>((d - 1) / 3) * (kCell / 3);
            fl_draw(std::to_string(d).c_str(), nx, ny, kCell / 3, kCell / 3, FL_ALIGN_CENTER);
        }
    }

    void update()
    {
        redraw();
        if (changed_)
            changed_();
    }

    sudoku::Game &game_;
    std::function<void()> changed_;
    std::size_t selected_ = 40;
    bool notes_mode_ = false;
    bool show_wrong_ = false;
};

class MainWindow final : public Fl_Double_Window {
public:
    MainWindow()
        : Fl_Double_Window(kGridSize + 2 * kMargin, kTopBar + kGridSize + kKeypadHeight + 2 * kMargin, "eSudoku"),
          game_(std::random_device{}())
    {
        constexpr int kWidth = kGridSize + 2 * kMargin;
        size_range(kWidth, h(), kWidth, h());
        begin();

        level_ = new Fl_Choice(kMargin, kMargin, 100, 28);
        level_->add(_("Easy"));
        level_->add(_("Medium"));
        level_->add(_("Hard"));
        level_->value(0);
        level_->tooltip(_("Number of digits given at the start"));

        new_button_ = new Fl_Button(kMargin + 106, kMargin, 96, 28, _("New game"));
        new_button_->callback([](Fl_Widget *, void *d) { static_cast<MainWindow *>(d)->new_game(); }, this);

        notes_button_ = new Fl_Toggle_Button(kMargin + 208, kMargin, 80, 28, _("Notes"));
        notes_button_->tooltip(_("Pencil marks: the digits go in the corners of the cell"));
        notes_button_->callback([](Fl_Widget *, void *d) {
            auto *self = static_cast<MainWindow *>(d);
            self->grid_->set_notes_mode(self->notes_button_->value() != 0);
            Fl::focus(self->grid_);
        }, this);

        hint_button_ = new Fl_Button(kMargin + 294, kMargin, 80, 28, _("Hint"));
        hint_button_->tooltip(_("Fills the selected cell with the right digit"));
        hint_button_->callback([](Fl_Widget *, void *d) {
            auto *self = static_cast<MainWindow *>(d);
            self->grid_->give_hint();
            Fl::focus(self->grid_);
        }, this);

        check_button_ = new Fl_Button(kMargin + 380, kMargin, 52, 28, _("Check"));
        check_button_->tooltip(_("Shows the digits that are wrong"));
        check_button_->callback([](Fl_Widget *, void *d) { static_cast<MainWindow *>(d)->check(); }, this);

        status_ = new Fl_Box(kMargin, 44, kWidth - 2 * kMargin, 26);
        status_->box(FL_THIN_DOWN_BOX);
        status_->color(FL_WHITE);
        status_->labelcolor(FL_BLACK);
        status_->labelfont(FL_HELVETICA_BOLD);

        grid_ = new GridWidget(game_);
        grid_->position(kMargin, kTopBar);
        grid_->on_change([this] { sync(); });

        const int pad_y = kTopBar + kGridSize + kMargin;
        for (int d = 0; d <= 9; ++d) {
            const std::string text = d == 0 ? "X" : std::to_string(d);
            labels_[static_cast<std::size_t>(d)] = text;
            const int w = d == 0 ? 36 : 40;
            const int px = d == 0 ? kMargin : kMargin + 36 + (d - 1) * 40 + (d - 1) * 3 + 3;
            auto *b = new Fl_Button(px, pad_y, w, 32, labels_[static_cast<std::size_t>(d)].c_str());
            b->labelfont(FL_HELVETICA_BOLD);
            b->labelsize(18);
            b->tooltip(d == 0 ? _("Erase the cell") : _("Write this digit in the selected cell"));
            keys_[static_cast<std::size_t>(d)] = {this, d};
            b->callback([](Fl_Widget *, void *data) {
                const auto *key = static_cast<const std::pair<MainWindow *, int> *>(data);
                key->first->grid_->enter(key->second);
            }, &keys_[static_cast<std::size_t>(d)]);
            b->clear_visible_focus();
        }
        end();
        sync();
        Fl::focus(grid_);
    }

private:
    void new_game()
    {
        static constexpr std::array<sudoku::Difficulty, 3> kLevels{
            sudoku::Difficulty::easy, sudoku::Difficulty::medium, sudoku::Difficulty::hard};
        game_.new_game(kLevels[static_cast<std::size_t>(std::clamp(level_->value(), 0, 2))]);
        grid_->mark_wrong(false);
        sync();
        Fl::focus(grid_);
    }

    void check()
    {
        grid_->mark_wrong(true);
        message_ = game_.mistakes() == 0 ? _("No mistakes so far") : std::to_string(game_.mistakes()) + _(" wrong digit(s)");
        status_->label(message_.c_str());
        status_->labelcolor(game_.mistakes() == 0 ? fl_rgb_color(0, 0x70, 0) : FL_RED);
        status_->redraw();
        Fl::focus(grid_);
    }

    void sync()
    {
        if (game_.solved()) {
            message_ = _("Solved!");
            status_->labelcolor(fl_rgb_color(0, 0x70, 0));
        } else {
            message_ = std::to_string(game_.empty_cells()) + _(" cells left");
            status_->labelcolor(FL_BLACK);
        }
        status_->label(message_.c_str());
        status_->redraw();
        grid_->redraw();
    }

    sudoku::Game game_;
    Fl_Choice *level_ = nullptr;
    Fl_Button *new_button_ = nullptr;
    Fl_Toggle_Button *notes_button_ = nullptr;
    Fl_Button *hint_button_ = nullptr;
    Fl_Button *check_button_ = nullptr;
    Fl_Box *status_ = nullptr;
    GridWidget *grid_ = nullptr;
    std::array<std::string, 10> labels_;
    std::array<std::pair<MainWindow *, int>, 10> keys_{};
    std::string message_;
};

} // namespace

int main(int argc, char *argv[])
{
    if (ede_games_version(argc, argv, "esudoku"))
        return 0;

    ede_games_nls("esudoku", ESUDOKU_LOCALEDIR);

    MainWindow window;
    window.xclass("esudoku");
    window.show(argc, argv);
    return Fl::run();
}
