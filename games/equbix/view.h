// SPDX-License-Identifier: GPL-2.0-or-later
// The 3D board view: drawing and mouse input (FLTK 1.4).

#ifndef EQUBIX_VIEW_H
#define EQUBIX_VIEW_H

#include "game.h"
#include "projection.h"

#include <FL/Fl_Widget.H>

class BoardView final : public Fl_Widget {
public:
    BoardView(int x, int y, int w, int h, Game &game);

    // Turns the board; angles are in degrees, as the sliders give them.
    void set_angles(double xangle_deg, double yangle_deg);

protected:
    void draw() override;
    int handle(int event) override;

private:
    void draw_board(int inner_w, int inner_h) const;

    Game &game_;
    Projection projection_;
};

#endif // EQUBIX_VIEW_H
