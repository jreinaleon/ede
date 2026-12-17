// SPDX-License-Identifier: GPL-2.0-or-later
// The playing field: drawing and mouse input (FLTK 1.4).

#ifndef EXBILL_FIELD_H
#define EXBILL_FIELD_H

#include <FL/Fl_Widget.H>

#include <string>

class BillDrawing final : public Fl_Widget {
public:
    std::string hscore;   // high score table, as text
    int timer = 0;
    int playing = 0;

    BillDrawing(int x, int y, int w, int h);

    void restart_timer();
    void pause_game();
    void resume_game();

    void update_scorebox(int level, int score);
    void update_hsbox(const char *str);

protected:
    void draw() override;
    int handle(int event) override;
};

extern BillDrawing *field;

#endif
