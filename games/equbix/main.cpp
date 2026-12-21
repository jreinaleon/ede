// SPDX-License-Identifier: GPL-2.0-or-later
// eQubix: main window, menus, sliders and the about box (FLTK 1.4).

#include "game.h"
#include "view.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Menu_Bar.H>
#include <FL/Fl_Slider.H>
#include <FL/Fl_Window.H>
#include <FL/fl_ask.H>

#include <libintl.h>
#include <clocale>
#include <cstdlib>
#include <memory>
#include <string>
#include "Version.h"

#ifndef EQUBIX_LOCALEDIR
#define EQUBIX_LOCALEDIR "/usr/local/share/locale"
#endif

namespace {

constexpr int kWindowWidth = 403;
constexpr int kWindowHeight = 426;
constexpr int kMenuHeight = 23;
constexpr int kSliderThickness = 20;

const char *tr(const char *text)
{
    return gettext(text);
}

std::unique_ptr<Fl_Window> make_about_window()
{
    auto win = std::make_unique<Fl_Window>(364, 299, "eQubix");

    auto title = std::make_unique<Fl_Box>(20, 0, 325, 95, "eQubix");
    title->labelsize(19);
    auto subtitle = std::make_unique<Fl_Box>(30, 105, 305, 40, tr("A game of 4-in-a-row in 3D"));
    subtitle->labelsize(14);
    auto author = std::make_unique<Fl_Box>(20, 150, 335, 35,
                                           tr("Qubix written by Frank Siegert <frank@this.net>"));
    author->labelsize(12);
    auto base = std::make_unique<Fl_Box>(15, 190, 340, 35, tr("Based on Qubix by Bill Spitzak"));
    base->labelsize(12);
    auto origin = std::make_unique<Fl_Box>(85, 215, 195, 25, "(c) 1991 on NeXTSTEP");
    origin->labelsize(12);
    auto licence = std::make_unique<Fl_Box>(25, 260, 320, 25,
                                            tr("This program is distributed under GNU GPL"));
    licence->labelsize(12);
    auto port = std::make_unique<Fl_Box>(10, 75, 320, 20, tr("EDE port by Martin Pekar"));
    port->labelsize(12);

    // The window owns its children once they are added.
    win->add(title.release());
    win->add(subtitle.release());
    win->add(author.release());
    win->add(base.release());
    win->add(origin.release());
    win->add(licence.release());
    win->add(port.release());
    win->end();
    return win;
}

// menu texts are translated in add_menu_item()
#define N_(text) (text)

class MainWindow final : public Fl_Double_Window {
public:
    MainWindow()
        : Fl_Double_Window(kWindowWidth, kWindowHeight, "eQubix"),
          view_(new BoardView(0, kMenuHeight, 0, 0, game_))
    {
        menu_ = new Fl_Menu_Bar(0, 0, kWindowWidth, kMenuHeight);
        add_menu_item(N_("System"), N_("Quit"), on_quit);
        add_menu_item(N_("Game"), N_("New Game"), on_new_game);
        add_menu_item(N_("Game"), N_("Flip Sides"), on_flip);
        add_menu_item(N_("Game"), N_("Undo Last Move"), on_undo);
        add_menu_item(N_("Info"), N_("About"), on_about);

        y_slider_ = new Fl_Slider(0, 0, kSliderThickness, 0);
        y_slider_->range(0.0, 180.0);
        y_slider_->value(75.0);
        y_slider_->callback(on_slider, this);

        x_slider_ = new Fl_Slider(0, 0, 0, kSliderThickness);
        x_slider_->type(FL_HORIZONTAL);
        x_slider_->range(0.0, 180.0);
        x_slider_->value(75.0);
        x_slider_->callback(on_slider, this);

        add(menu_);
        add(view_);
        add(y_slider_);
        add(x_slider_);
        resizable(view_);

        view_->set_angles(x_slider_->value(), y_slider_->value());
        about_ = make_about_window();
        size_range(240, 150);
        layout_children();
    }

    void resize(int x, int y, int w, int h) override
    {
        Fl_Double_Window::resize(x, y, w, h);
        layout_children();
    }

private:
    void layout_children()
    {
        // The board fills the window; the sliders stay on its right and bottom.
        const int board_w = w() - kSliderThickness - 3;
        const int board_h = h() - kMenuHeight - kSliderThickness - 3;
        view_->resize(0, kMenuHeight, board_w, board_h);
        y_slider_->resize(board_w, kMenuHeight, kSliderThickness, board_h);
        x_slider_->resize(0, kMenuHeight + board_h, board_w, kSliderThickness);
        menu_->resize(0, 0, w(), kMenuHeight);
    }

    void add_menu_item(const char *submenu, const char *item, Fl_Callback *cb)
    {
        const std::string path = std::string(tr(submenu)) + "/" + tr(item);
        menu_->add(path.c_str(), 0, cb, this);
    }

    static MainWindow *self(void *data)
    {
        return static_cast<MainWindow *>(data);
    }

    static void on_slider(Fl_Widget *, void *data)
    {
        MainWindow *win = self(data);
        win->view_->set_angles(win->x_slider_->value(), win->y_slider_->value());
    }

    static void on_new_game(Fl_Widget *, void *data)
    {
        MainWindow *win = self(data);
        win->game_.new_game();
        win->view_->redraw();
    }

    static void on_flip(Fl_Widget *, void *data)
    {
        MainWindow *win = self(data);
        win->game_.flip_sides();
        win->view_->redraw();
    }

    static void on_undo(Fl_Widget *, void *data)
    {
        MainWindow *win = self(data);
        win->game_.undo();
        win->view_->redraw();
    }

    static void on_about(Fl_Widget *, void *data)
    {
        self(data)->about_->show();
    }

    static void on_quit(Fl_Widget *, void *data)
    {
        fl_alert("%s", tr("Thanks for playing eQubix... Have a nice day!"));
        self(data)->hide();
    }

    Game game_;
    BoardView *view_ = nullptr;
    Fl_Menu_Bar *menu_ = nullptr;
    Fl_Slider *y_slider_ = nullptr;
    Fl_Slider *x_slider_ = nullptr;
    std::unique_ptr<Fl_Window> about_;
};

} // namespace

int main(int argc, char *argv[])
{
    if (ede_games_version(argc, argv, "equbix"))
        return 0;

    std::setlocale(LC_ALL, "");
    bindtextdomain("equbix", EQUBIX_LOCALEDIR);
    bind_textdomain_codeset("equbix", "UTF-8");
    textdomain("equbix");

    MainWindow window;
    window.show();
    return Fl::run();
}
