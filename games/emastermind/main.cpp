// SPDX-License-Identifier: GPL-2.0-or-later
// eMaster Mind: the board, the palette and the score pegs (FLTK 1.4).

#include "mastermind.h"
#include "bitmaps/blue.xpm"
#include "bitmaps/blueb.xpm"
#include "bitmaps/cyan.xpm"
#include "bitmaps/cyanb.xpm"
#include "bitmaps/green.xpm"
#include "bitmaps/greenb.xpm"
#include "bitmaps/magenta.xpm"
#include "bitmaps/magentab.xpm"
#include "bitmaps/ques.xpm"
#include "bitmaps/red.xpm"
#include "bitmaps/redb.xpm"
#include "bitmaps/tiny.xpm"
#include "bitmaps/yellow.xpm"
#include "bitmaps/yellowb.xpm"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Menu_Button.H>
#include <FL/Fl_Pixmap.H>
#include <FL/Fl_Round_Button.H>
#include <FL/Fl_Widget.H>
#include <FL/Fl_Window.H>
#include <FL/fl_ask.H>

#include <libintl.h>
#include <array>
#include <clocale>
#include <cstddef>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include "Version.h"

#ifndef EMASTERMIND_LOCALEDIR
#define EMASTERMIND_LOCALEDIR "/usr/local/share/locale"
#endif

namespace {

using mm::kCols;
using mm::kColours;
using mm::kRows;

const char *tr(const char *text)
{
    return gettext(text);
}

// Messages whose text comes from the translation catalogue (not a literal).
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-nonliteral"
#pragma GCC diagnostic ignored "-Wformat-security"
void format_moves(char *buf, std::size_t size, const char *format, int moves)
{
    std::snprintf(buf, size, format, moves);
}
#pragma GCC diagnostic pop

// The pictures of the board, made once from the XPM files.
struct Pictures {
    Fl_Pixmap red{image_red};
    Fl_Pixmap redb{image_redb};
    Fl_Pixmap green{image_green};
    Fl_Pixmap greenb{image_greenb};
    Fl_Pixmap blue{image_blue};
    Fl_Pixmap blueb{image_blueb};
    Fl_Pixmap yellow{image_yellow};
    Fl_Pixmap yellowb{image_yellowb};
    Fl_Pixmap cyan{image_cyan};
    Fl_Pixmap cyanb{image_cyanb};
    Fl_Pixmap magenta{image_magenta};
    Fl_Pixmap magentab{image_magentab};
    Fl_Pixmap ques{image_ques};
    Fl_Pixmap tiny{image_tiny};

    // The colour's picture; bright selects the highlighted version of the palette.
    Fl_Image *colour(int c, bool bright)
    {
        switch (c) {
        case mm::kRed:     return bright ? static_cast<Fl_Image *>(&redb) : &red;
        case mm::kGreen:   return bright ? static_cast<Fl_Image *>(&greenb) : &green;
        case mm::kBlue:    return bright ? static_cast<Fl_Image *>(&blueb) : &blue;
        case mm::kYellow:  return bright ? static_cast<Fl_Image *>(&yellowb) : &yellow;
        case mm::kCyan:    return bright ? static_cast<Fl_Image *>(&cyanb) : &cyan;
        case mm::kMagenta: return bright ? static_cast<Fl_Image *>(&magentab) : &magenta;
        default:           return &tiny;
        }
    }
};

constexpr int kPegCols = 4;

// The index a widget was given with user_data.
int index_of(const Fl_Widget *w)
{
    return static_cast<int>(reinterpret_cast<std::intptr_t>(w->user_data()));
}

class MainWindow final : public Fl_Double_Window {
public:
    explicit MainWindow(Pictures &pictures)
        : Fl_Double_Window(228, 417, tr("eMaster Mind")),
          pictures_(pictures)
    {
        color(FL_GRAY);
        begin();

        auto *title = new Fl_Box(5, 5, 220, 30, tr("eMaster Mind"));
        title->box(FL_UP_BOX);
        title->color(fl_rgb_color(0x79, 0xa4, 0xff));
        title->labelcolor(FL_WHITE);
        title->labelsize(18);

        new Fl_Box(5, 40, 220, 35);   // palette frame
        static const char *const palette_labels[] = {"r", "g", "b", "y", "c", "m"};
        static const int palette_x[] = {5, 40, 75, 110, 145, 185};
        static const int palette_w[] = {35, 35, 35, 35, 40, 40};
        for (int c = 0; c < kColours; ++c) {
            auto *b = new Fl_Button(palette_x[c], 45, palette_w[c], 25, palette_labels[c]);
            b->box(FL_NO_BOX);
            b->image(pictures_.colour(c, c == mm::kRed));
            // The index is kept in user_data; the window is found from the widget.
            b->user_data(reinterpret_cast<void *>(static_cast<std::intptr_t>(c)));
            b->callback([](Fl_Widget *w, void *) {
                static_cast<MainWindow *>(w->window())->pick(index_of(w));
            });
            palette_[static_cast<std::size_t>(c)] = b;
        }

        for (int i = 0; i < kCols; ++i) {
            auto *h = new Fl_Button(20 + 30 * i, 80, 25, 25, tr("??"));
            h->box(FL_NO_BOX);
            h->deactivate();
            hidden_[static_cast<std::size_t>(i)] = h;
        }

        // Board: ten rows of four guesses, each with four score pegs.
        auto *board = new Fl_Group(15, 110, 125, 305);
        board->box(FL_BORDER_FRAME);
        board->color(fl_rgb_color(0xc8, 0xc8, 0xc8));
        board->end();
        auto *pegs = new Fl_Group(140, 110, 85, 305);
        pegs->box(FL_BORDER_FRAME);
        pegs->color(fl_rgb_color(0xc8, 0xc8, 0xc8));
        pegs->end();

        for (int r = 0; r < kRows; ++r) {
            for (int c = 0; c < kCols; ++c) {
                const auto idx = static_cast<std::size_t>(r * kCols + c);
                auto *g = new Fl_Button(20 + 30 * c, 115 + 30 * r, 25, 25);
                g->box(FL_ROUND_DOWN_BOX);
                g->color(FL_YELLOW);
                g->image(pictures_.tiny);
                g->user_data(reinterpret_cast<void *>(static_cast<std::intptr_t>(idx)));
                g->callback([](Fl_Widget *w, void *) {
                    const int i = index_of(w);
                    static_cast<MainWindow *>(w->window())->guess(i / kCols, i % kCols);
                });
                guesses_[idx] = g;

                auto *p = new Fl_Round_Button(141 + 20 * c, 115 + 30 * r, 19, 25);
                p->labeltype(FL_NO_LABEL);
                p->box(FL_NO_BOX);
                p->selection_color(FL_GRAY);
                pegs_[idx] = p;
            }
            auto *a = new Fl_Box(0, 120 + 30 * r, 15, 15, "@->");
            a->labeltype(FL_SYMBOL_LABEL);
            a->labelcolor(FL_RED);
            a->hide();
            arrows_[static_cast<std::size_t>(r)] = a;
        }

        // The menu is shown with the right mouse button anywhere in the window.
        menu_ = new Fl_Menu_Button(0, 0, 228, 417);
        menu_->box(FL_NO_BOX);
        menu_->type(Fl_Menu_Button::POPUP3);
        menu_->add(tr("About"), 0, [](Fl_Widget *, void *d) { static_cast<MainWindow *>(d)->about(); }, this);
        menu_->add(tr("Rules"), 0, [](Fl_Widget *, void *d) { static_cast<MainWindow *>(d)->rules(); }, this);
        menu_->add(tr("Reset"), 0, [](Fl_Widget *, void *d) { static_cast<MainWindow *>(d)->reset(); }, this);
        menu_->add(tr("Quit"), 0, [](Fl_Widget *, void *) { std::exit(0); }, this);

        end();
        callback([](Fl_Widget *, void *) { std::exit(0); });
        reset();
    }

private:
    void pick(int colour)
    {
        if (colour == selected_)
            return;
        palette_[static_cast<std::size_t>(selected_)]->image(pictures_.colour(selected_, false));
        selected_ = colour;
        palette_[static_cast<std::size_t>(selected_)]->image(pictures_.colour(selected_, true));
        redraw();
    }

    void guess(int row, int col)
    {
        if (game_.over() || row != game_.row())
            return;
        const mm::Outcome outcome = game_.place(col, selected_);
        guesses_[static_cast<std::size_t>(row * kCols + col)]->image(pictures_.colour(selected_, false));
        if (outcome == mm::Outcome::placed)
            return;

        arrows_[static_cast<std::size_t>(row)]->hide();
        show_score(row, game_.last_score());
        if (game_.row() < kRows)
            arrows_[static_cast<std::size_t>(game_.row())]->show();

        if (outcome == mm::Outcome::won)
            finish(true);
        else if (outcome == mm::Outcome::lost)
            finish(false);
        redraw();
    }

    void show_score(int row, const mm::Score &s)
    {
        int slot = row * kPegCols;
        for (int i = 0; i < s.right_place; ++i, ++slot) {
            auto *p = pegs_[static_cast<std::size_t>(slot)];
            p->color(FL_BLACK);
            p->selection_color(FL_BLACK);
            p->value(1);
            p->labelcolor(FL_BLACK);
        }
        for (int i = 0; i < s.wrong_place; ++i, ++slot) {
            auto *p = pegs_[static_cast<std::size_t>(slot)];
            p->color(FL_RED);
            p->selection_color(FL_RED);
            p->value(1);
            p->labelcolor(FL_RED);
        }
    }

    void reveal()
    {
        for (int i = 0; i < kCols; ++i) {
            auto *h = hidden_[static_cast<std::size_t>(i)];
            h->image(pictures_.colour(game_.code()[static_cast<std::size_t>(i)], false));
            h->activate();
        }
    }

    void finish(bool won)
    {
        reveal();
        fl_beep();
        char text[256];
        if (won) {
            format_moves(text, sizeof text,
                         tr("Congratulations!\nYou found the code in %d moves\nPlay again?"),
                         game_.row());
        } else {
            std::snprintf(text, sizeof text, "%s", tr("Sorry You could not solve the puzzle!\nTry again?"));
        }
        // Yes is the second button, as in fl_ask.
        if (fl_choice("%s", tr("No"), tr("Yes"), nullptr, text) == 1)
            reset();
        else
            std::exit(0);
    }

    void reset()
    {
        pick(mm::kRed);
        game_.new_game();
        for (auto *h : hidden_)
            h->image(pictures_.ques);
        for (std::size_t i = 0; i < guesses_.size(); ++i) {
            guesses_[i]->image(pictures_.tiny);
            pegs_[i]->color(FL_GRAY);
            pegs_[i]->selection_color(FL_GRAY);
            pegs_[i]->labelcolor(FL_GRAY);
            pegs_[i]->value(0);
        }
        for (auto *a : arrows_)
            a->hide();
        arrows_[0]->show();
        redraw();
    }

    void about()
    {
        if (!about_) {
            about_ = std::make_unique<Fl_Window>(300, 100, tr("About eMaster Mind"));
            auto *o = new Fl_Box(2, 2, 296, 96, tr("eMaster Mind\nported version for EDE\nfrom original fltkmm game\nby\nMuhammad A Muquit.\nReleased under GNU GPL licence.\n"));
            o->box(FL_THIN_DOWN_BOX);
            o->color(FL_WHITE);
            o->labelsize(12);
            o->align(FL_ALIGN_TOP | FL_ALIGN_INSIDE);
            about_->end();
        }
        about_->position(x() + w() + 10, y());
        about_->show();
    }

    void rules()
    {
        if (!rules_) {
            rules_ = std::make_unique<Fl_Window>(366, 269, tr("eMaster Mind rules"));
            auto *frame = new Fl_Group(0, 0, 365, 235);
            frame->box(FL_THIN_DOWN_BOX);
            frame->color(FL_WHITE);
            auto *head = new Fl_Box(5, 5, 360, 25, tr("Rules"));
            head->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
            head->labelfont(FL_HELVETICA_BOLD);
            auto *text = new Fl_Box(5, 30, 360, 95, tr("The computer makes a secret code with four colors picked from six colors at the top of the window. Note, the same color can repeat.\nYour goal is to find the secret code. You start by guessing four colors. The computer will give score for your guess with black and white pegs at the right side of the window\n\n."));
            text->align(FL_ALIGN_WRAP | FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
            auto *black = new Fl_Box(5, 125, 360, 25, tr("black peg -  right color and right position"));
            black->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
            black->labelfont(FL_HELVETICA_BOLD);
            auto *red = new Fl_Box(5, 150, 355, 25, tr("red peg -  right color  but wrong position"));
            red->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
            red->labelfont(FL_HELVETICA_BOLD);
            frame->end();
            auto *note = new Fl_Box(5, 185, 355, 40, tr("Note: the scoring pegs do not idicate the order your guessed colors."));
            note->box(FL_FLAT_BOX);
            note->color(fl_rgb_color(0xf0, 0xc0, 0x80));
            note->align(FL_ALIGN_WRAP | FL_ALIGN_INSIDE);
            auto *close = new Fl_Button(285, 240, 80, 25, tr("&Close"));
            close->callback([](Fl_Widget *w, void *) { w->window()->hide(); });
            rules_->end();
        }
        rules_->position(x() + w() + 10, y());
        rules_->show();
    }

    Pictures &pictures_;
    mm::Game game_;
    int selected_ = mm::kRed;
    std::array<Fl_Button *, kColours> palette_{};
    std::array<Fl_Button *, kCols> hidden_{};
    std::array<Fl_Button *, kRows * kCols> guesses_{};
    std::array<Fl_Round_Button *, kRows * kCols> pegs_{};
    std::array<Fl_Box *, kRows> arrows_{};
    Fl_Menu_Button *menu_ = nullptr;
    std::unique_ptr<Fl_Window> about_;
    std::unique_ptr<Fl_Window> rules_;
};

} // namespace

int main(int argc, char *argv[])
{
    if (ede_games_version(argc, argv, "emastermind"))
        return 0;

    setlocale(LC_ALL, "");
    bindtextdomain("emastermind", EMASTERMIND_LOCALEDIR);
    bind_textdomain_codeset("emastermind", "UTF-8");
    textdomain("emastermind");

    Pictures pictures;
    MainWindow window(pictures);
    window.show(argc, argv);
    return Fl::run();
}
