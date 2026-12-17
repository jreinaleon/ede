// SPDX-License-Identifier: GPL-2.0-or-later
// The playing field: drawing and mouse input (FLTK 1.4).
// All game drawing uses coordinates inside the field, so the field moves the
// origin to its own corner first.

#include "field.h"
#include "dialogs.h"
#include "objects.h"

#include <FL/Fl.H>
#include <FL/fl_draw.H>

#include <array>

BillDrawing *field = nullptr;

BillDrawing::BillDrawing(int x, int y, int w, int h)
    : Fl_Widget(x, y, w, h)
{
    box(FL_DOWN_BOX);
    color(FL_WHITE);
}

void BillDrawing::pause_game()
{
    timer = 0;
}

void BillDrawing::resume_game()
{
    timer = 1;
}

void BillDrawing::restart_timer()
{
    if (timer == 0) {
        timer = 1;
        Fl::add_timeout(0.250, timer_eh, nullptr);
    }
}

void BillDrawing::update_hsbox(const char *str)
{
    hscore = str;
}

void BillDrawing::update_scorebox(int level, int score)
{
    std::array<char, 80> text{};
    format_into(text.data(), text.size(), _("After Level %d:\nYour score: %d"), level, score);
    message_text(text.data());
}

void BillDrawing::draw()
{
    draw_box();
    fl_push_clip(x(), y(), w(), h());
    fl_push_matrix();
    fl_translate(x(), y());

    switch (game.get_state()) {
    case Game::PLAYING: {
        net.draw();
        bill.draw();
        bucket.draw();
        std::array<char, 96> status{};
        format_into(status.data(), status.size(),
                    _("Bill:%d/%d  System:%d/%d/%d  Level:%d  Score:%d"),
                    bill.on_screen, bill.off_screen, net.base, net.off, net.win,
                    game.level, game.score);
        fl_color(FL_BLUE);
        fl_draw(status.data(), 3, h() - 12);
        break;
    }
    case Game::END:
        net.draw();
        break;
    case Game::BETWEEN:
        break;
    case Game::WAITING:
        game.logo.draw_centred(w() / 2, h() / 2);
        break;
    default:
        break;
    }

    fl_pop_matrix();
    fl_pop_clip();
}

int BillDrawing::handle(int event)
{
    switch (event) {
    case FL_LEAVE:
        if (!Fl::event_inside(x(), y(), w(), h()))
            timer = 0;
        return 0;
    case FL_ENTER:
        if (game.get_state() == Game::PLAYING && timer == 0)
            timer = 1;
        return 1;
    case FL_PUSH:
        game.button_press(Fl::event_x() - x(), Fl::event_y() - y());
        return 1;
    case FL_RELEASE:
        return game.button_release(Fl::event_x() - x(), Fl::event_y() - y());
    case FL_DRAG:
        redraw();
        return 1;
    default:
        return 0;
    }
}
