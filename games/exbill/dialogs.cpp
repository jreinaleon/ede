// SPDX-License-Identifier: GPL-2.0-or-later
// Menu callbacks, message boxes and the story, rules and about windows.

#include "dialogs.h"
#include "field.h"
#include "objects.h"
#include "Strings.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Image.H>
#include <FL/Fl_Return_Button.H>
#include <FL/Fl_Window.H>
#include <FL/fl_ask.H>

#include <cstdlib>
#include <cstring>

void message_text(const char *text)
{
    fl_message("%s", text);
}

bool ask_text(const char *text)
{
    return fl_choice("%s", _("No"), _("Yes"), nullptr, text) == 1;
}

namespace {

void close_window(Fl_Widget *, void *data)
{
    static_cast<Fl_Window *>(data)->hide();
}

// The story and the rules share one layout: the logo, then the text.
void show_text_window(const char *title, const char *text)
{
    const int width = game.logo.width + 50;
    const int height = game.logo.height + 300;
    Fl_Window wabout(width, height, title);

    Fl_Box logo_box(25, 0, game.logo.width, game.logo.height);
    logo_box.box(FL_FLAT_BOX);
    logo_box.image(game.logo.pix);

    Fl_Box text_box(0, game.logo.height, wabout.w(), 275, text);
    text_box.box(FL_FLAT_BOX);
    text_box.labelsize(12);
    text_box.align(FL_ALIGN_WRAP | FL_ALIGN_LEFT | FL_ALIGN_INSIDE);

    Fl_Return_Button but_ok((wabout.w() - 50) / 2, game.logo.height + 277, 50, 23, _("OK"));
    but_ok.callback(close_window, &wabout);

    wabout.set_modal();
    wabout.show();
    while (wabout.shown())
        Fl::check();
    field->timer = 1;
}

} // namespace

void timer_eh(void *)
{
    if (field->timer)
        game.update();
    Fl::repeat_timeout(0.25, timer_eh);
}

void cb_newgame(Fl_Widget *, void *)
{
    field->timer = 0;
    if (!ask_text(_("Start new game?"))) {
        field->timer = 1;
        return;
    }
    game.start(1);
}

void cb_pause(Fl_Widget *, void *)
{
    if (game.get_state() == Game::PLAYING) {
        field->timer = 0;
        message_text(_("Game paused.  Press Ok to continue."));
    }
    field->timer = 1;
}

void cb_level(Fl_Widget *, void *)
{
    const char *answer = fl_input("%s", "1", _("Warp to level"));
    if (answer == nullptr)
        return;
    const int level = std::atoi(answer);
    if (level > 0) {
        game.setup_level(level);
        game.start(game.level);
    }
}

void cb_highscore(Fl_Widget *, void *)
{
    field->timer = 0;
    message_text(field->hscore.c_str());
    field->timer = 1;
}

void cb_quit(Fl_Widget *, void *)
{
    field->timer = 0;
    if (ask_text(_("Quit?")))
        game.quit();
    field->timer = 1;
}

void cb_story(Fl_Widget *, void *)
{
    field->timer = 0;
    show_text_window(_("Story"), storystr);
}

void cb_rules(Fl_Widget *, void *)
{
    field->timer = 0;
    show_text_window(_("Rules"), rulesstr);
}

void cb_about(Fl_Widget *, void *)
{
    field->timer = 0;
    Fl_Window wabout(200, 180, _("About"));

    Fl_Box title(5, 10, 190, 53, _("The eXBill classic game"));
    title.box(FL_FLAT_BOX);
    title.labelsize(19);
    title.align(FL_ALIGN_WRAP | FL_ALIGN_CENTER);

    Fl_Box credits(5, 70, 190, 75,
                   _("FLTK Port by Yury Fedorchenko 2001, FLTK2&EDE port by Martin Pekar, "
                   "based on classic xbill game Copyright (c) 1994-6 Psychosoft."));
    credits.box(FL_FLAT_BOX);
    credits.labelsize(12);
    credits.align(FL_ALIGN_WRAP | FL_ALIGN_CENTER);

    Fl_Return_Button but_ok(80, 150, 50, 23, _("OK"));
    but_ok.callback(close_window, &wabout);

    wabout.set_modal();
    wabout.show();
    while (wabout.shown())
        Fl::check();
    field->timer = 1;
}
