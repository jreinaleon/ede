// SPDX-License-Identifier: GPL-2.0-or-later
// The 3D board view: drawing and mouse input (FLTK 1.4).
//
// The drawing follows the original Qubix, which projected each segment and
// blob to the screen with PostScript-like calls. The only branch that ever
// ran in the original is the one used here: the board is drawn from its
// "xangle >= 45" side, since that angle never changed.

#include "view.h"

#include <FL/Enumerations.H>
#include <FL/Fl.H>
#include <FL/fl_draw.H>

#include <cmath>
#include <optional>

namespace {

constexpr double kRadius = 0.25;        // radius of a piece
constexpr double kWinRadius = 0.15;     // radius of the dots of the winning line
constexpr double kStep = 0.25;          // spacing of a cell in board units
constexpr double kHalf = 1.5;           // half of the board in board units

struct Vec3 {
    double x;
    double y;
    double z;
};

// Projects a point to the screen. The vertical axis is flipped, as the
// original did when it stored each point.
Point2 to_screen(const Projection &p, const Vec3 &v)
{
    Point2 q = p.project(v.x, v.y, v.z);
    q.y = 0.25 - q.y;
    return q;
}

void line_between(const Point2 &a, const Point2 &b)
{
    fl_begin_line();
    fl_vertex(a.x, a.y);
    fl_vertex(b.x, b.y);
    fl_end_line();
}

void fill_disc(const Point2 &c, double r)
{
    fl_begin_polygon();
    fl_arc(c.x, c.y, r, 0.0, 360.0);
    fl_end_polygon();
}

void outline_disc(const Point2 &c, double r)
{
    fl_begin_loop();
    fl_arc(c.x, c.y, r, 0.0, 360.0);
    fl_end_loop();
}

// A piece: a coloured disc with a black outline.
void draw_piece(const Point2 &c, Fl_Color colour)
{
    fl_color(colour);
    fill_disc(c, kRadius);
    fl_color(FL_BLACK);
    outline_disc(c, kRadius);
}

// A thick line of yellow dots, used for the winning row.
void draw_winning_segment(const Point2 &a, const Point2 &b)
{
    const double dx = b.x - a.x;
    const double dy = b.y - a.y;
    // Same step count as the original, which truncated the length first.
    const int steps = static_cast<int>(std::sqrt(dx * dx + dy * dy)) * 15;
    if (steps <= 0) return;

    const double sx = dx / steps;
    const double sy = dy / steps;
    fl_color(FL_YELLOW);
    double x = a.x;
    double y = a.y;
    for (int i = 0; i < steps; ++i) {
        fill_disc(Point2{x, y}, kWinRadius);
        x += sx;
        y += sy;
    }
    fl_color(FL_BLACK);
}

} // namespace

BoardView::BoardView(int x, int y, int w, int h, Game &game)
    : Fl_Widget(x, y, w, h),
      game_(game),
      projection_(Projection::from_angles(75.0, 75.0))
{
    box(FL_DOWN_BOX);
}

void BoardView::set_angles(double xangle_deg, double yangle_deg)
{
    projection_ = Projection::from_angles(xangle_deg, yangle_deg);
    redraw();
}

void BoardView::draw()
{
    // FLTK draws children in window coordinates, so every position is offset
    // by the widget's own origin.
    draw_box();

    const int inner_x = x() + Fl::box_dx(box());
    const int inner_y = y() + Fl::box_dy(box());
    const int inner_w = w() - Fl::box_dw(box());
    const int inner_h = h() - Fl::box_dh(box());

    fl_push_clip(inner_x, inner_y, inner_w, inner_h);
    fl_color(FL_WHITE);
    fl_rectf(inner_x, inner_y, inner_w, inner_h);

    fl_push_matrix();
    draw_board(inner_w, inner_h);
    fl_pop_matrix();

    if (const char *remark = game_.remark(); remark != nullptr) {
        fl_color(FL_BLACK);
        fl_font(FL_HELVETICA, 12);
        fl_draw(remark, inner_x + 3, inner_y + inner_h - 13);
    }
    fl_pop_clip();
}

void BoardView::draw_board(int inner_w, int inner_h) const
{
    // Board units: the cube spans -1.5..1.5 on each axis. The origin is the
    // widget's own, as in the original, not the inside of its frame.
    fl_translate(x(), y());
    fl_scale(inner_w / 6.0, inner_h / 6.0);
    fl_translate(3.0, 2.9);
    fl_color(FL_BLACK);

    const bool black = game_.player_is_black();
    auto piece_colour = [black](int value) {
        const bool player_piece = value == Game::player;
        // The player plays black when playerblack is set (in the original, the
        // dark side was red and the light side blue).
        return (player_piece == black) ? FL_RED : FL_BLUE;
    };

    std::optional<Vec3> previous_win;

    for (int a = 0; a < 4; ++a) {
        const double y = -kHalf + a;
        for (int c = 0; c < 4; ++c) {
            const double z = -kHalf + c;
            double l1 = -kHalf;   // end of the last piece on this row
            for (int b = 0; b < 4; ++b) {
                const double x = -kHalf + b;
                const int index = 16 * a + 4 * b + c + 1;
                const int value = game_.cell(index);
                if (value == Game::empty) continue;

                if (game_.is_winning_cell(index)) {
                    const Vec3 here{x, y, z};
                    if (previous_win) {
                        const Vec3 &p = *previous_win;
                        const int differing = (x != p.x) + (y != p.y) + (z != p.z);
                        double d = 0.0;
                        switch (differing) {
                        case 1: d = kStep; break;
                        case 2: d = kStep * 0.70710678; break;
                        case 3: d = kStep * 0.57735027; break;
                        default: break;
                        }
                        const Point2 from = to_screen(projection_, Vec3{
                            p.x + d * (x - p.x),
                            p.y + d * (y - p.y),
                            p.z + d * (z - p.z)});
                        const Point2 to = to_screen(projection_, here);
                        draw_winning_segment(from, to);
                    }
                    previous_win = here;
                }

                if (b > 0) {
                    line_between(to_screen(projection_, Vec3{l1, y, z}),
                                 to_screen(projection_, Vec3{x, y, z}));
                }
                draw_piece(to_screen(projection_, Vec3{x, y, z}), piece_colour(value));
                l1 = x + kStep;
            }

            if (l1 < kHalf) {
                line_between(to_screen(projection_, Vec3{l1, y, z}),
                             to_screen(projection_, Vec3{kHalf, y, z}));
            }

            if (c < 3) {
                for (int b = 0; b < 4; ++b) {
                    const double x = -kHalf + b;
                    const int index = 16 * a + 4 * b + c + 1;
                    const double zs = z + (game_.cell(index) != Game::empty ? kStep : 0.0);
                    line_between(to_screen(projection_, Vec3{x, y, zs}),
                                 to_screen(projection_, Vec3{x, y, z + 1.0}));
                }
            }
        }
    }
}

int BoardView::handle(int event)
{
    switch (event) {
    case FL_PUSH:
    case FL_RELEASE:
    case FL_DRAG: {
        // Inverse of the drawing transform (scale by the inside size, then
        // translate by (3.0, 2.9) in board units, with the vertical flip used
        // for the points). The point is then in the plane the cells project to.
        const double width = w() - Fl::box_dw(box());
        const double height = h() - Fl::box_dh(box());
        const double dx = Fl::event_x() - x();
        const double dy = Fl::event_y() - y();
        const double mx = dx * 6.0 / width - 3.0;
        const double my = 3.15 - dy * 6.0 / height;

        if (event == FL_RELEASE) {
            game_.play_at(mx, my, projection_);
        } else {
            game_.preview_at(mx, my, projection_);
        }
        redraw();
        return 1;
    }
    default:
        return 0;
    }
}
