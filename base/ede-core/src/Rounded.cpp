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
#include <FL/platform.H>
#include <cairo.h>
#include <wayland-client.h>
#include <edelib/Db.h>
#include <edelib/Rounded.h>

namespace edelib {
namespace {

constexpr int MAX_RADIUS = 6;
constexpr int WINDOW_RADIUS = 8;

RoundedOptions options;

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

/* does the setting for this kind of window round its corners? */
bool window_corners(const Fl_Window *win) {
	if(win->tooltip_window()) return options.popups;
	if(dynamic_cast<const RoundedPanel*>(win)) return options.panel;
	if(dynamic_cast<const RoundedPopup*>(win)) return options.popups;
	return win->menu_window() && options.menus;
}

/*
 * Draws the box of a window whose outer corners are round: its color, clear outside the
 * curve (so that what is under the window shows) and a thin border all around. The
 * scheme's box is not used, its straight edges would not meet the curves. False if it
 * cannot be done.
 */
bool draw_window_box(const Fl_Window *win, int w, int h, Fl_Color c) {
	const double r = std::min(WINDOW_RADIUS, std::min(w, h) / 3);
	cairo_t *cr = fl_wl_gc();
	struct wld_window *xid = fl_wl_xid(win);
	if(!cr || !xid || r < 2) return false;

	/* FLTK declares its windows opaque; one with clear corners is not */
	wl_surface_set_opaque_region(fl_wl_surface(xid), nullptr);

	const Fl_Color fill = Fl::box_color(c);
	uchar red, green, blue;
	Fl::get_color(fl_color_average(FL_BLACK, fill, 0.3f), red, green, blue);

	fl_color(fill);
	fl_rectf(0, 0, w, h);

	cairo_save(cr);
	for(int corner = 0; corner < 4; corner++) {
		const bool right = corner == 1 || corner == 2, bottom = corner >= 2;
		const double x = right ? w : 0, y = bottom ? h : 0;
		const double cx = right ? w - r : r, cy = bottom ? h - r : r;
		const double start = M_PI + corner * M_PI / 2;   /* top left, then clockwise */

		cairo_new_path(cr);
		cairo_move_to(cr, x, y);
		cairo_arc(cr, cx, cy, r, start, start + M_PI / 2);
		cairo_close_path(cr);
		cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
		cairo_fill(cr);
	}

	/* the border, half a pixel in: the four arcs, joined by the straight sides */
	cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
	cairo_new_path(cr);
	cairo_arc(cr, r, r, r - 0.5, M_PI, 1.5 * M_PI);
	cairo_arc(cr, w - r, r, r - 0.5, 1.5 * M_PI, 2 * M_PI);
	cairo_arc(cr, w - r, h - r, r - 0.5, 0, 0.5 * M_PI);
	cairo_arc(cr, r, h - r, r - 0.5, 0.5 * M_PI, M_PI);
	cairo_close_path(cr);
	cairo_set_source_rgb(cr, red / 255.0, green / 255.0, blue / 255.0);
	cairo_set_line_width(cr, 1.0);
	cairo_stroke(cr);
	cairo_restore(cr);
	return true;
}

void draw_rounded(int i, int x, int y, int w, int h, Fl_Color c) {
	const Fl_Window *win = Fl_Window::current();
	const bool whole_window = win && x == 0 && y == 0 && w >= win->w() && h >= win->h();
	const int r = std::min(MAX_RADIUS, std::min(w, h) / 4);

	if(whole_window) {
		if(!window_corners(win) || !draw_window_box(win, w, h, c))
			originals[i].draw(x, y, w, h, c);
		return;
	}
	if(!options.controls || r < 2) {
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

RoundedPopup::~RoundedPopup() = default;
RoundedPanel::~RoundedPanel() = default;

void rounded_apply(const RoundedOptions &o) {
	options = o;
	const bool on = o.controls || o.menus || o.popups || o.panel;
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

void rounded_from_db(const Db &db) {
	auto on = [&db](const char *key) { return db.get(key, "") == "1"; };
	rounded_apply({ on("theme.rounded"), on("theme.rounded_menus"),
	                on("theme.rounded_popups"), on("theme.rounded_panel") });
}

void rounded_corners_from_settings() {
	Db db;
	if(db.open_default())
		rounded_from_db(db);
}

}
