// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Nls.h"
#include <format>
#include "solitaire_window.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Widget.H>
#include <FL/fl_ask.H>
#include <FL/fl_draw.H>

#include <algorithm>
#include <functional>
#include <random>
#include <vector>

namespace ecasino {

namespace {

using solitaire::Spot;
using solitaire::Where;

constexpr int kColStep = 80;
constexpr int kLeft = 10;
constexpr int kTopRow = 10;
constexpr int kTableauTop = 128;
constexpr int kDownStep = 14;
constexpr int kUpStep = 26;
constexpr int kFan = 16;
constexpr int kBar = 44;
constexpr int kWindowW = 600;
constexpr int kWindowH = 540;

const Fl_Color kFelt = fl_rgb_color(0x10, 0x60, 0x30);
const Fl_Color kSlot = fl_rgb_color(0x30, 0x90, 0x58);

} // namespace

// The table: stock, waste, foundations and the seven columns. It takes the clicks:
// a click picks a card up, another click puts it down.
class SolitaireTable final : public Fl_Widget {
public:
    SolitaireTable(int x, int y, int w, int h, solitaire::Game &game, const Images &images)
        : Fl_Widget(x, y, w, h),
          game_(game),
          images_(images)
    {
        box(FL_DOWN_BOX);
        color(kFelt);
    }

    void on_change(std::function<void()> callback) { changed_ = std::move(callback); }
    void clear_selection()
    {
        has_selection_ = false;
        redraw();
    }

protected:
    void draw() override
    {
        draw_box();
        const int ox = x() + Fl::box_dx(box());
        const int oy = y() + Fl::box_dy(box());
        fl_push_clip(ox, oy, w() - Fl::box_dw(box()), h() - Fl::box_dh(box()));

        const solitaire::State &st = game_.state();

        // Stock.
        if (!st.stock.empty()) {
            images_.deck->draw(ox + kLeft, oy + kTopRow);
        } else {
            draw_slot(ox + kLeft, oy + kTopRow);
            if (!st.waste.empty()) {
                fl_color(kSlot);
                fl_arc(ox + kLeft + 18, oy + kTopRow + 30, 36, 36, 0, 360);
            }
        }

        // Waste: the last three are fanned out when three cards are drawn at a time.
        const std::size_t shown = game_.draw_three() ? std::min<std::size_t>(3, st.waste.size()) : std::min<std::size_t>(1, st.waste.size());
        if (shown == 0)
            draw_slot(ox + kLeft + kColStep, oy + kTopRow);
        for (std::size_t i = 0; i < shown; ++i) {
            const int card = st.waste[st.waste.size() - shown + i];
            draw_card(ox + kLeft + kColStep + static_cast<int>(i) * kFan, oy + kTopRow, card, true);
        }

        // Foundations.
        for (int f = 0; f < solitaire::kSuits; ++f) {
            const auto &pile = st.foundation[static_cast<std::size_t>(f)];
            const int fx = ox + foundation_x(f);
            if (pile.empty()) {
                draw_slot(fx, oy + kTopRow);
                draw_suit(fx + kCardW / 2, oy + kTopRow + kCardH / 2, f);
            } else {
                draw_card(fx, oy + kTopRow, pile.back(), true);
            }
        }

        // Columns.
        for (int c = 0; c < solitaire::kColumns; ++c) {
            const auto &column = st.column[static_cast<std::size_t>(c)];
            const int cx = ox + column_x(c);
            if (column.empty()) {
                draw_slot(cx, oy + kTableauTop);
                continue;
            }
            const std::vector<int> offsets = column_offsets(column);
            for (std::size_t k = 0; k < column.size(); ++k)
                draw_card(cx, oy + kTableauTop + offsets[k], column[k].card, column[k].up);
        }

        if (has_selection_)
            draw_selection(ox, oy);
        fl_pop_clip();
    }

    int handle(int event) override
    {
        switch (event) {
        case FL_FOCUS:
        case FL_UNFOCUS:
            return 1;
        case FL_PUSH:
            Fl::focus(this);
            click();
            return 1;
        case FL_KEYBOARD:
            switch (Fl::event_key()) {
            case ' ':
            case 'd':
                has_selection_ = false;
                game_.draw();
                update();
                return 1;
            case 'u':
                has_selection_ = false;
                game_.undo();
                update();
                return 1;
            default:
                return 0;
            }
        default:
            return 0;
        }
    }

private:
    static int column_x(int c) { return kLeft + c * kColStep; }
    static int foundation_x(int f) { return kLeft + (3 + f) * kColStep; }

    // Where each card of a column starts, from the first card of the column. The cards
    // are closer together when the column would not fit in the window.
    [[nodiscard]] std::vector<int> column_offsets(const std::vector<solitaire::Placed> &column) const
    {
        std::vector<int> offsets;
        int y = 0;
        for (const solitaire::Placed &p : column) {
            offsets.push_back(y);
            y += p.up ? kUpStep : kDownStep;
        }
        const int room = std::max(h() - Fl::box_dh(box()) - kTableauTop - kCardH - 6, 0);
        const int span = offsets.empty() ? 0 : offsets.back();
        if (span > room && span > 0) {
            for (int &o : offsets)
                o = o * room / span;
        }
        return offsets;
    }

    static void draw_slot(int sx, int sy)
    {
        fl_color(kSlot);
        fl_line_style(FL_SOLID, 2);
        fl_rect(sx, sy, kCardW, kCardH);
        fl_line_style(FL_SOLID, 0);
    }

    // A faint suit in an empty foundation, so it is clear which suit goes where.
    static void draw_suit(int cx, int cy, int colour)
    {
        fl_color(kSlot);
        switch (colour) {
        case 0:   // clubs
            fl_pie(cx - 8, cy - 22, 16, 16, 0, 360);
            fl_pie(cx - 19, cy - 6, 16, 16, 0, 360);
            fl_pie(cx + 3, cy - 6, 16, 16, 0, 360);
            fl_polygon(cx - 3, cy + 20, cx + 3, cy + 20, cx, cy);
            fl_rectf(cx - 5, cy - 12, 10, 14);
            break;
        case 1:   // spades
            fl_pie(cx - 17, cy - 3, 17, 17, 0, 360);
            fl_pie(cx, cy - 3, 17, 17, 0, 360);
            fl_polygon(cx - 17, cy + 5, cx + 17, cy + 5, cx, cy - 22);
            fl_polygon(cx - 3, cy + 22, cx + 3, cy + 22, cx, cy + 6);
            break;
        case 2:   // hearts
            fl_pie(cx - 17, cy - 19, 17, 17, 0, 360);
            fl_pie(cx, cy - 19, 17, 17, 0, 360);
            fl_polygon(cx - 17, cy - 10, cx + 17, cy - 10, cx, cy + 20);
            break;
        default:   // diamonds
            fl_polygon(cx, cy - 22, cx + 16, cy, cx, cy + 22, cx - 16, cy);
            break;
        }
    }

    void draw_card(int cx, int cy, int card, bool up) const
    {
        Fl_Image *img = up ? images_.cards[static_cast<std::size_t>(image_index(card))] : images_.deck;
        if (img != nullptr)
            img->draw(cx, cy);
    }

    void draw_selection(int ox, int oy) const
    {
        int sx = 0;
        int sy = 0;
        int sh = kCardH;
        switch (selection_.where) {
        case Where::waste: {
            const std::size_t shown = game_.draw_three() ? std::min<std::size_t>(3, game_.state().waste.size()) : 1;
            sx = ox + kLeft + kColStep + static_cast<int>(shown > 0 ? shown - 1 : 0) * kFan;
            sy = oy + kTopRow;
            break;
        }
        case Where::foundation:
            sx = ox + foundation_x(selection_.index);
            sy = oy + kTopRow;
            break;
        case Where::tableau: {
            const auto &column = game_.state().column[static_cast<std::size_t>(selection_.index)];
            const std::vector<int> offsets = column_offsets(column);
            if (selection_.depth < 0 || static_cast<std::size_t>(selection_.depth) >= column.size())
                return;
            sx = ox + column_x(selection_.index);
            sy = oy + kTableauTop + offsets[static_cast<std::size_t>(selection_.depth)];
            sh = offsets.back() - offsets[static_cast<std::size_t>(selection_.depth)] + kCardH;
            break;
        }
        case Where::stock:
            return;
        }
        fl_color(FL_YELLOW);
        fl_line_style(FL_SOLID, 3);
        fl_rect(sx - 2, sy - 2, kCardW + 4, sh + 4);
        fl_line_style(FL_SOLID, 0);
    }

    static bool inside(int px, int py, int rx, int ry, int rw, int rh)
    {
        return px >= rx && px < rx + rw && py >= ry && py < ry + rh;
    }

    // The place under the pointer; false if there is none.
    bool hit_test(Spot &spot) const
    {
        const int px = Fl::event_x() - x() - Fl::box_dx(box());
        const int py = Fl::event_y() - y() - Fl::box_dy(box());
        const solitaire::State &st = game_.state();

        if (inside(px, py, kLeft, kTopRow, kCardW, kCardH)) {
            spot = {Where::stock, 0, 0};
            return true;
        }
        const std::size_t shown = game_.draw_three() ? std::min<std::size_t>(3, st.waste.size()) : std::min<std::size_t>(1, st.waste.size());
        const int waste_x = kLeft + kColStep + static_cast<int>(shown > 0 ? shown - 1 : 0) * kFan;
        if (inside(px, py, waste_x, kTopRow, kCardW, kCardH)) {
            spot = {Where::waste, 0, 0};
            return true;
        }
        for (int f = 0; f < solitaire::kSuits; ++f) {
            if (inside(px, py, foundation_x(f), kTopRow, kCardW, kCardH)) {
                spot = {Where::foundation, f, 0};
                return true;
            }
        }
        for (int c = 0; c < solitaire::kColumns; ++c) {
            if (px < column_x(c) || px >= column_x(c) + kCardW)
                continue;
            const auto &column = st.column[static_cast<std::size_t>(c)];
            if (column.empty()) {
                if (inside(px, py, column_x(c), kTableauTop, kCardW, kCardH)) {
                    spot = {Where::tableau, c, 0};
                    return true;
                }
                continue;
            }
            const std::vector<int> offsets = column_offsets(column);
            for (std::size_t k = column.size(); k-- > 0;) {
                const int top = kTableauTop + offsets[k];
                const int bottom = k + 1 == column.size() ? top + kCardH : kTableauTop + offsets[k + 1];
                if (py >= top && py < bottom) {
                    spot = {Where::tableau, c, static_cast<int>(k)};
                    return true;
                }
            }
        }
        return false;
    }

    void click()
    {
        Spot spot;
        if (!hit_test(spot)) {
            has_selection_ = false;
            redraw();
            return;
        }
        // Double click or right button: straight to the foundation.
        if ((Fl::event_clicks() > 0 || Fl::event_button() == FL_RIGHT_MOUSE) && spot.where != Where::stock) {
            has_selection_ = false;
            (void)game_.to_foundation(spot);
            update();
            return;
        }
        if (spot.where == Where::stock) {
            has_selection_ = false;
            (void)game_.draw();
            update();
            return;
        }
        if (has_selection_) {
            const bool same = selection_.where == spot.where && selection_.index == spot.index
                              && (spot.where != Where::tableau || selection_.depth == spot.depth);
            if (same) {
                has_selection_ = false;
            } else if (game_.move(selection_, spot)) {
                has_selection_ = false;
            } else if (game_.can_lift(spot)) {
                selection_ = spot;
            } else {
                has_selection_ = false;
            }
        } else if (game_.can_lift(spot)) {
            selection_ = spot;
            has_selection_ = true;
        }
        update();
    }

    void update()
    {
        redraw();
        if (changed_)
            changed_();
    }

    solitaire::Game &game_;
    const Images &images_;
    std::function<void()> changed_;
    Spot selection_;
    bool has_selection_ = false;
};

SolitaireWindow::SolitaireWindow(const Images &images)
    : Fl_Double_Window(kWindowW, kWindowH, _("ecasino - solitaire")),
      game_(std::random_device{}())
{
    size_range(kWindowW, 420);
    begin();

    auto *new_button = new Fl_Button(5, 5, 100, 35, _("New game"));
    undo_button_ = new Fl_Button(105, 5, 70, 35, _("Undo"));
    draw_choice_ = new Fl_Choice(180, 5, 90, 35);
    auto *casino_button = new Fl_Button(275, 5, 100, 35, _("Casino"));
    auto *exit_button = new Fl_Button(375, 5, 70, 35, _("Exit"));
    for (Fl_Button *b : {new_button, undo_button_, casino_button, exit_button}) {
        b->box(FL_UP_BOX);
        b->labelsize(18);
    }
    new_button->tooltip(_("Start a new game"));
    undo_button_->tooltip(_("Take back the last move"));
    casino_button->tooltip(_("Play the casino card game instead"));
    exit_button->tooltip(_("Exit"));
    draw_choice_->add(_("Draw 1"));
    draw_choice_->add(_("Draw 3"));
    draw_choice_->value(0);
    draw_choice_->tooltip(_("Cards turned from the stock each time; a change starts a new game"));
    new_button->callback([](Fl_Widget *, void *d) { static_cast<SolitaireWindow *>(d)->new_game(); }, this);
    undo_button_->callback([](Fl_Widget *, void *d) {
        auto *self = static_cast<SolitaireWindow *>(d);
        self->game_.undo();
        self->table_->clear_selection();
        self->sync();
    }, this);
    draw_choice_->callback([](Fl_Widget *, void *d) { static_cast<SolitaireWindow *>(d)->new_game(); }, this);
    casino_button->callback([](Fl_Widget *, void *d) { static_cast<SolitaireWindow *>(d)->leave(Next::casino); }, this);
    exit_button->callback([](Fl_Widget *, void *d) { static_cast<SolitaireWindow *>(d)->leave(Next::quit); }, this);

    status_ = new Fl_Box(455, 5, 140, 35);
    status_->box(FL_THIN_DOWN_BOX);
    status_->color(FL_WHITE);
    status_->labelcolor(FL_BLACK);
    status_->labelfont(FL_HELVETICA_BOLD);

    table_ = new SolitaireTable(1, kBar, kWindowW - 2, kWindowH - kBar - 1, game_, images);
    table_->on_change([this] { sync(); });
    end();
    resizable(table_);

    sync();
    Fl::focus(table_);
}

void SolitaireWindow::new_game()
{
    game_.new_game(draw_choice_->value() == 1);
    won_shown_ = false;
    table_->clear_selection();
    sync();
    Fl::focus(table_);
}

void SolitaireWindow::leave(Next next)
{
    next_ = next;
    hide();
}

void SolitaireWindow::sync()
{
    status_text_ = game_.won() ? std::string(_("You won!"))
                              : std::string(_("Moves ")) + std::to_string(game_.moves());
    status_->label(status_text_.c_str());
    status_->labelcolor(game_.won() ? fl_rgb_color(0, 0x70, 0) : FL_BLACK);
    status_->redraw();
    if (game_.can_undo())
        undo_button_->activate();
    else
        undo_button_->deactivate();
    table_->redraw();
    if (game_.won() && !won_shown_) {
        won_shown_ = true;
        const int moves = game_.moves();
        const std::string text = std::vformat(_("You won in {} moves!"), std::make_format_args(moves));
        fl_message("%s", text.c_str());
    }
}

} // namespace ecasino
