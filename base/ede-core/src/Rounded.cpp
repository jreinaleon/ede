/*
 * Rounded corners for the controls of EDE programs.
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <algorithm>
#include <array>
#include <utility>

#include <FL/Fl.H>
#include <FL/Fl_Window.H>
#include <FL/fl_draw.H>
#include <edelib/Rounded.h>

namespace edelib {
namespace {

constexpr int MAX_RADIUS = 6;

enum Look { UP, DOWN, FLAT };

struct Box {
	Fl_Boxtype type;
	Look look;
	bool filled;   /* false: a frame, only the outline */
};

constexpr Box boxes[] = {
	{FL_UP_BOX, UP, true},              {FL_DOWN_BOX, DOWN, true},
	{FL_UP_FRAME, UP, false},           {FL_DOWN_FRAME, DOWN, false},
	{FL_THIN_UP_BOX, UP, true},         {FL_THIN_DOWN_BOX, DOWN, true},
	{FL_THIN_UP_FRAME, UP, false},      {FL_THIN_DOWN_FRAME, DOWN, false},
	{FL_ENGRAVED_BOX, FLAT, true},      {FL_EMBOSSED_BOX, FLAT, true},
	{FL_ENGRAVED_FRAME, FLAT, false},   {FL_EMBOSSED_FRAME, FLAT, false},
	{FL_BORDER_BOX, FLAT, true},        {FL_BORDER_FRAME, FLAT, false},
};
constexpr int NBOXES = sizeof(boxes) / sizeof(boxes[0]);

/* what each box type was before, as the current scheme set it */
struct Original {
	Fl_Box_Draw_F *draw;
	uchar dx, dy, dw, dh;
};
Original originals[NBOXES];
bool enabled = false;

void draw_rounded(int i, int x, int y, int w, int h, Fl_Color c) {
	const Fl_Window *win = Fl_Window::current();
	const bool whole_window = win && x == 0 && y == 0 && w >= win->w() && h >= win->h();
	const int r = std::min(MAX_RADIUS, std::min(w, h) / 4);

	if(whole_window || r < 2) {
		originals[i].draw(x, y, w, h, c);
		return;
	}

	/* frames get the color of what is around them, not their own */
	const Box &b = boxes[i];
	const Fl_Color base = b.filled ? c : FL_BACKGROUND_COLOR;

	if(b.filled) {
		/* a pressed button must look different; text fields keep their color */
		Fl_Color fill = c;
		if(b.look == DOWN && c != FL_BACKGROUND2_COLOR)
			fill = fl_color_average(FL_BLACK, c, 0.12f);
		Fl::set_box_color(fill);
		fl_rounded_rectf(x, y, w, h, r);
	}

	const float dark = b.look == DOWN ? 0.45f : 0.3f;
	Fl::set_box_color(fl_color_average(FL_BLACK, base, dark));
	fl_rounded_rect(x, y, w, h, r);
}

template<int I> void draw_box(int x, int y, int w, int h, Fl_Color c) {
	draw_rounded(I, x, y, w, h, c);
}

template<int... I> constexpr auto make_table(std::integer_sequence<int, I...>) {
	return std::array<Fl_Box_Draw_F*, sizeof...(I)>{ &draw_box<I>... };
}
constexpr auto rounded = make_table(std::make_integer_sequence<int, NBOXES>{});

/*
 * Takes over the box types that are not ours. Also a check of the FLTK loop, because
 * Fl::scheme() (which Fl_Window::show(argc, argv) calls) puts the scheme's boxes back.
 * Checks run before the windows are drawn.
 */
void take_boxes(void *) {
	for(int i = 0; i < NBOXES; i++) {
		const Fl_Boxtype t = boxes[i].type;
		Fl_Box_Draw_F *f = Fl::get_boxtype(t);
		if(f == rounded[i]) continue;

		originals[i] = { f, (uchar)Fl::box_dx(t), (uchar)Fl::box_dy(t),
		                 (uchar)Fl::box_dw(t), (uchar)Fl::box_dh(t) };
		/* the same margins, so that no layout moves */
		Fl::set_boxtype(t, rounded[i], originals[i].dx, originals[i].dy,
		                originals[i].dw, originals[i].dh);
	}
}

void give_boxes_back(void) {
	for(int i = 0; i < NBOXES; i++) {
		const Original &o = originals[i];
		if(Fl::get_boxtype(boxes[i].type) == rounded[i])
			Fl::set_boxtype(boxes[i].type, o.draw, o.dx, o.dy, o.dw, o.dh);
	}
}

}

void rounded_corners(bool on) {
	if(on) {
		take_boxes(nullptr);
		if(!enabled)
			Fl::add_check(take_boxes);
	} else if(enabled) {
		Fl::remove_check(take_boxes);
		give_boxes_back();
	}
	enabled = on;
}

}
