// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * ede-paint: a small paint program in the style of the one in Windows 98.
 * A toolbox on the left, the picture in the middle, the colour palette and a status line below.
 * Left button draws with the foreground colour, right button with the background colour.
 */

#ifdef HAVE_CONFIG_H
#include <edelib/Handle.h>
#include <config.h>
#endif

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Menu_Bar.H>
#include <FL/Fl_Native_File_Chooser.H>
#include <FL/Fl_PNG_Image.H>
#include <FL/Fl_RGB_Image.H>
#include <FL/Fl_Scroll.H>
#include <FL/Fl_Shared_Image.H>
#include <FL/Fl_Tooltip.H>
#include <FL/filename.H>
#include <FL/fl_ask.H>
#include <FL/fl_draw.H>
#include <FL/platform.H>

#include <edelib/ToolBar.h>
#include <edelib/Window.h>
#include <edelib/Ede.h>
#include <edelib/ImageOps.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {

// ---- Limits: safeguards only ----
constexpr int kMaxSide = 8192;        // largest picture side, in pixels
constexpr std::size_t kMaxUndo = 30;  // steps that can be undone

struct Rgb {
	uchar r, g, b;
	bool operator==(const Rgb &o) const { return r == o.r && g == o.g && b == o.b; }
};

// The 28 colours of the palette of the original program, two rows of 14
constexpr Rgb kPalette[28] = {
	{0, 0, 0},       {128, 128, 128}, {128, 0, 0},   {128, 128, 0},   {0, 128, 0},     {0, 128, 128},  {0, 0, 128},
	{128, 0, 128},   {128, 128, 64},  {0, 64, 64},   {0, 128, 255},   {0, 64, 128},    {64, 0, 255},   {128, 64, 0},
	{255, 255, 255}, {192, 192, 192}, {255, 0, 0},   {255, 255, 0},   {0, 255, 0},     {0, 255, 255},  {0, 0, 255},
	{255, 0, 255},   {255, 255, 128}, {0, 255, 128}, {128, 255, 255}, {128, 128, 255}, {255, 0, 128},  {255, 128, 64},
};

enum Tool { T_SELECT, T_ERASER, T_FILL, T_PICK, T_ZOOM, T_PENCIL, T_BRUSH, T_AIR, T_LINE, T_RECT, T_ELLIPSE, T_ROUND, T_COUNT };
enum FillStyle { F_OUTLINE, F_BOTH, F_FILLED };

Rgb fg_color{0, 0, 0}, bg_color{255, 255, 255};
Tool tool = T_PENCIL;
int size_option = 0;  // 0..4: thickness of lines, size of the brush, the eraser and the airbrush
FillStyle fill_style = F_OUTLINE;
int zoom = 1;
bool modified = false;
std::string filename;  // empty for a picture that was never saved

class Canvas;
Canvas *canvas;
Fl_Scroll *scroll;
Fl_Double_Window *win;
Fl_Box *status_pos, *status_size;
Fl_Group *size_group, *fill_group;

void update_title();
void update_status(int x, int y);
void update_options();

// ---- The picture and its history ----

struct Snapshot {
	int w, h;
	std::vector<uchar> px;
};

class Canvas : public Fl_Widget {
public:
	int iw = 0, ih = 0;
	std::vector<uchar> px;  // iw * ih * 3, RGB
	std::vector<Snapshot> undo_stack, redo_stack;
	bool has_sel = false;
	int sel_x0 = 0, sel_y0 = 0, sel_x1 = 0, sel_y1 = 0;  // corners of the selection, in pixels

	Canvas(int X, int Y, int W, int H) : Fl_Widget(X, Y, W, H) { new_picture(640, 480); }

	// ---- pixels ----
	bool inside(int x, int y) const { return x >= 0 && y >= 0 && x < iw && y < ih; }
	Rgb get(int x, int y) const {
		const uchar *p = &px[(std::size_t(y) * iw + x) * 3];
		return {p[0], p[1], p[2]};
	}
	void plot(int x, int y, Rgb c) {
		if (!inside(x, y)) return;
		uchar *p = &px[(std::size_t(y) * iw + x) * 3];
		p[0] = c.r; p[1] = c.g; p[2] = c.b;
	}
	// A round dab of diameter d centred on x, y
	void dab(int x, int y, int d, Rgb c) {
		if (d <= 1) { plot(x, y, c); return; }
		const double r = d / 2.0;
		const int lo = -(d / 2), hi = d - d / 2 - 1;
		for (int dy = lo; dy <= hi; dy++)
			for (int dx = lo; dx <= hi; dx++)
				if ((dx + 0.5 - (d % 2 ? 0.5 : 0.0)) * (dx + 0.5 - (d % 2 ? 0.5 : 0.0)) +
				        (dy + 0.5 - (d % 2 ? 0.5 : 0.0)) * (dy + 0.5 - (d % 2 ? 0.5 : 0.0)) <=
				    r * r + 0.25)
					plot(x + dx, y + dy, c);
	}
	void square(int x, int y, int side, Rgb c) {
		for (int dy = 0; dy < side; dy++)
			for (int dx = 0; dx < side; dx++) plot(x - side / 2 + dx, y - side / 2 + dy, c);
	}
	// Bresenham line, every point stamped with a dab (or a square for the eraser)
	void line(int x0, int y0, int x1, int y1, int d, Rgb c, bool sq = false) {
		const int dx = std::abs(x1 - x0), dy = -std::abs(y1 - y0);
		const int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
		int err = dx + dy;
		for (;;) {
			if (sq) square(x0, y0, d, c); else dab(x0, y0, d, c);
			if (x0 == x1 && y0 == y1) break;
			const int e2 = 2 * err;
			if (e2 >= dy) { err += dy; x0 += sx; }
			if (e2 <= dx) { err += dx; y0 += sy; }
		}
	}
	void fill_rect(int x0, int y0, int x1, int y1, Rgb c) {
		for (int y = std::max(0, y0); y <= std::min(ih - 1, y1); y++)
			for (int x = std::max(0, x0); x <= std::min(iw - 1, x1); x++) plot(x, y, c);
	}
	// Flood fill of the area of the colour under x, y (4-connected)
	void flood(int x, int y, Rgb c) {
		if (!inside(x, y)) return;
		const Rgb target = get(x, y);
		if (target == c) return;
		std::vector<std::pair<int, int>> stack{{x, y}};
		while (!stack.empty()) {
			auto [cx, cy] = stack.back();
			stack.pop_back();
			if (!inside(cx, cy) || !(get(cx, cy) == target)) continue;
			int l = cx, r = cx;
			while (l > 0 && get(l - 1, cy) == target) l--;
			while (r < iw - 1 && get(r + 1, cy) == target) r++;
			for (int i = l; i <= r; i++) plot(i, cy, c);
			for (int i = l; i <= r; i++) {
				if (cy > 0 && get(i, cy - 1) == target) stack.push_back({i, cy - 1});
				if (cy < ih - 1 && get(i, cy + 1) == target) stack.push_back({i, cy + 1});
			}
		}
	}

	// ---- shapes: a polygon (outline or fill) built from the corner points of a box ----
	typedef std::vector<std::pair<double, double>> Poly;

	// Outline: the pixel centres of the border of the box l..r, t..b; fill: the area it covers.
	static Poly shape_points(Tool kind, int l, int t, int r, int b, bool outline) {
		const double off = outline ? 0.0 : 1.0;
		const double L = l, T = t, R = r + off, B = b + off;
		Poly pts;
		if (kind == T_RECT) {
			pts = {{L, T}, {R, T}, {R, B}, {L, B}};
		} else if (kind == T_ELLIPSE) {
			const double cx = (L + R) / 2, cy = (T + B) / 2, rx = (R - L) / 2, ry = (B - T) / 2;
			const int n = std::max(24, int(2 * M_PI * std::max(rx, ry)));
			for (int i = 0; i < n; i++) {
				const double a = 2 * M_PI * i / n;
				pts.push_back({cx + rx * std::cos(a), cy + ry * std::sin(a)});
			}
		} else {  // rounded rectangle
			const double rr = std::max(1.0, std::min({(R - L) / 4, (B - T) / 4, 12.0}));
			// the corners clockwise from the top right, each an arc of 90 degrees
			const double cxs[4] = {R - rr, R - rr, L + rr, L + rr}, cys[4] = {T + rr, B - rr, B - rr, T + rr};
			for (int k = 0; k < 4; k++)
				for (int i = 0; i <= 8; i++) {
					const double a = (k * 90 + i * 90.0 / 8 - 90) * M_PI / 180;
					pts.push_back({cxs[k] + rr * std::cos(a), cys[k] + rr * std::sin(a)});
				}
		}
		return pts;
	}
	// Even-odd fill of a polygon, sampled at the centre of each pixel
	void fill_poly(const Poly &p, Rgb c) {
		if (p.size() < 3) return;
		double ymin = p[0].second, ymax = p[0].second;
		for (auto &q : p) { ymin = std::min(ymin, q.second); ymax = std::max(ymax, q.second); }
		for (int y = std::max(0, int(std::floor(ymin))); y <= std::min(ih - 1, int(std::ceil(ymax))); y++) {
			const double ys = y + 0.5;
			std::vector<double> xs;
			for (std::size_t i = 0; i < p.size(); i++) {
				const auto &a = p[i], &b = p[(i + 1) % p.size()];
				if ((a.second <= ys && ys < b.second) || (b.second <= ys && ys < a.second))
					xs.push_back(a.first + (ys - a.second) * (b.first - a.first) / (b.second - a.second));
			}
			std::sort(xs.begin(), xs.end());
			for (std::size_t i = 0; i + 1 < xs.size(); i += 2)
				for (int x = int(std::ceil(xs[i] - 0.5)); x <= int(std::ceil(xs[i + 1] - 0.5)) - 1; x++) plot(x, y, c);
		}
	}
	void outline_poly(const Poly &p, int d, Rgb c) {
		for (std::size_t i = 0; i < p.size(); i++) {
			const auto &a = p[i], &b = p[(i + 1) % p.size()];
			line(int(std::lround(a.first)), int(std::lround(a.second)), int(std::lround(b.first)),
			     int(std::lround(b.second)), d, c);
		}
	}
	// A rectangle, ellipse or rounded rectangle between two corners
	void draw_shape(Tool kind, int x0, int y0, int x1, int y1, Rgb outline_c, Rgb fill_c, bool shift) {
		if (shift) {  // square or circle
			const int s = std::max(std::abs(x1 - x0), std::abs(y1 - y0));
			x1 = x0 + (x1 < x0 ? -s : s);
			y1 = y0 + (y1 < y0 ? -s : s);
		}
		const int l = std::min(x0, x1), r = std::max(x0, x1), t = std::min(y0, y1), b = std::max(y0, y1);
		const int d = size_option + 1;
		if (fill_style != F_OUTLINE) fill_poly(shape_points(kind, l, t, r, b, false), fill_style == F_FILLED ? outline_c : fill_c);
		if (fill_style != F_FILLED) outline_poly(shape_points(kind, l, t, r, b, true), d, outline_c);
	}

	// ---- history ----
	Snapshot snapshot() const { return {iw, ih, px}; }
	void restore(Snapshot &&s) {
		iw = s.w; ih = s.h; px = std::move(s.px);
		has_sel = false;
		apply_size();
	}
	void push_undo() {
		undo_stack.push_back(snapshot());
		if (undo_stack.size() > kMaxUndo) undo_stack.erase(undo_stack.begin());
		redo_stack.clear();
		modified = true;
		update_title();
	}
	void undo() {
		if (undo_stack.empty()) return;
		redo_stack.push_back(snapshot());
		Snapshot s = std::move(undo_stack.back());
		undo_stack.pop_back();
		restore(std::move(s));
		modified = true;
		update_title();
	}
	void redo() {
		if (redo_stack.empty()) return;
		undo_stack.push_back(snapshot());
		Snapshot s = std::move(redo_stack.back());
		redo_stack.pop_back();
		restore(std::move(s));
		modified = true;
		update_title();
	}

	// ---- the picture as a whole ----
	void apply_size() {
		size(iw * zoom, ih * zoom);
		if (scroll) scroll->redraw();
		redraw();
		update_status(-1, -1);
	}
	void new_picture(int w, int h) {
		iw = std::clamp(w, 1, kMaxSide);
		ih = std::clamp(h, 1, kMaxSide);
		px.assign(std::size_t(iw) * ih * 3, 255);
		undo_stack.clear();
		redo_stack.clear();
		has_sel = false;
		apply_size();
	}
	// Replace the picture by an RGB image (alpha is composed on white); consumes nothing
	bool set_from(const Fl_RGB_Image *img) {
		if (!img || !img->array || img->data_w() < 1 || img->data_h() < 1 || img->data_w() > kMaxSide ||
		    img->data_h() > kMaxSide || img->d() < 1 || img->d() > 4)
			return false;
		iw = img->data_w();
		ih = img->data_h();
		px.assign(std::size_t(iw) * ih * 3, 255);
		const std::size_t ld = img->ld() ? std::size_t(img->ld()) : std::size_t(iw) * img->d();
		const int d = img->d();
		for (int y = 0; y < ih; y++)
			for (int x = 0; x < iw; x++) {
				const uchar *s = img->array + y * ld + std::size_t(x) * d;
				const int a = (d == 2) ? s[1] : (d == 4) ? s[3] : 255;
				uchar *o = &px[(std::size_t(y) * iw + x) * 3];
				for (int k = 0; k < 3; k++) {
					const int v = (d < 3) ? s[0] : s[k];
					o[k] = uchar((v * a + 255 * (255 - a)) / 255);
				}
			}
		undo_stack.clear();
		redo_stack.clear();
		has_sel = false;
		apply_size();
		return true;
	}
	// Run an edelib image operation on the whole picture (or the selection for a crop)
	template <typename Op>
	void transform(Op op) {
		std::unique_ptr<Fl_RGB_Image> src(new Fl_RGB_Image(px.data(), iw, ih, 3));
		std::unique_ptr<Fl_RGB_Image> out(op(src.get()));
		if (!out) return;
		push_undo();
		iw = out->data_w();
		ih = out->data_h();
		px.assign(out->array, out->array + std::size_t(iw) * ih * 3);
		has_sel = false;
		apply_size();
	}
	void invert() {
		push_undo();
		for (auto &v : px) v = uchar(255 - v);
		redraw();
	}
	void clear_all() {
		push_undo();
		for (std::size_t i = 0; i < px.size(); i += 3) { px[i] = bg_color.r; px[i + 1] = bg_color.g; px[i + 2] = bg_color.b; }
		redraw();
	}
	bool selection(int &x, int &y, int &w, int &h) const {
		if (!has_sel) return false;
		x = std::max(0, std::min(sel_x0, sel_x1));
		y = std::max(0, std::min(sel_y0, sel_y1));
		w = std::min(iw - 1, std::max(sel_x0, sel_x1)) - x + 1;
		h = std::min(ih - 1, std::max(sel_y0, sel_y1)) - y + 1;
		return w > 0 && h > 0;
	}
	void set_zoom(int z) {
		zoom = std::clamp(z, 1, 8);
		apply_size();
	}

	// ---- drawing on the screen ----
	void draw() override {
		fl_push_clip(x(), y(), w(), h());
		int cx, cy, cw, ch;
		fl_clip_box(x(), y(), w(), h(), cx, cy, cw, ch);
		if (cw > 0 && ch > 0) {
			// the part of the picture that is visible, in picture pixels
			const int px0 = (cx - x()) / zoom, py0 = (cy - y()) / zoom;
			const int px1 = std::min(iw, (cx + cw - x() + zoom - 1) / zoom), py1 = std::min(ih, (cy + ch - y() + zoom - 1) / zoom);
			const int vw = px1 - px0, vh = py1 - py0;
			if (vw > 0 && vh > 0) {
				const uchar *start = &px[(std::size_t(py0) * iw + px0) * 3];
				if (zoom == 1) {
					fl_draw_image(start, x() + px0, y() + py0, vw, vh, 3, iw * 3);
				} else {
					Fl_RGB_Image sub(start, vw, vh, 3, iw * 3);
					sub.scale(vw * zoom, vh * zoom, 0, 1);
					sub.draw(x() + px0 * zoom, y() + py0 * zoom);
				}
			}
		}
		int sx, sy, sw, sh;
		if (selection(sx, sy, sw, sh)) {
			fl_color(FL_BLACK);
			fl_line_style(FL_DOT, 1);
			fl_rect(x() + sx * zoom, y() + sy * zoom, sw * zoom, sh * zoom);
			fl_color(FL_WHITE);
			fl_line_style(FL_DASH, 1);
			fl_rect(x() + sx * zoom, y() + sy * zoom, sw * zoom, sh * zoom);
			fl_line_style(0);
		}
		fl_pop_clip();
	}

	// ---- the mouse ----
	int to_px(int ex) const { return int(std::floor(double(ex - x()) / zoom)); }
	int to_py(int ey) const { return int(std::floor(double(ey - y()) / zoom)); }

	int brush_size() const { return 2 * (size_option + 1); }
	int eraser_side() const { return 4 * (size_option + 1); }

	// Airbrush: random dots around the pointer, repeated while the button is down
	static void air_cb(void *data) {
		Canvas *c = static_cast<Canvas *>(data);
		const int radius = 3 * (c->size_option_now + 1) + 3;
		for (int i = 0; i < 6 + radius; i++) {
			const double a = 2 * M_PI * (std::rand() / double(RAND_MAX));
			const double r = radius * std::sqrt(std::rand() / double(RAND_MAX));
			c->plot(c->last_x + int(std::lround(r * std::cos(a))), c->last_y + int(std::lround(r * std::sin(a))), c->stroke);
		}
		c->redraw();
		Fl::repeat_timeout(0.03, air_cb, data);
	}

	int handle(int event) override {
		switch (event) {
		case FL_ENTER:
		case FL_LEAVE:
			if (event == FL_LEAVE) update_status(-1, -1);
			return 1;
		case FL_MOVE:
			update_status(to_px(Fl::event_x()), to_py(Fl::event_y()));
			return 1;
		case FL_PUSH: {
			const int button = Fl::event_button();
			if (button != 1 && button != 3) return 0;
			pressed = button;
			stroke = button == 3 ? bg_color : fg_color;
			other = button == 3 ? fg_color : bg_color;
			size_option_now = size_option;
			const int ix = to_px(Fl::event_x()), iy = to_py(Fl::event_y());
			start_x = last_x = ix;
			start_y = last_y = iy;
			update_status(ix, iy);
			switch (tool) {
			case T_SELECT:
				has_sel = false;
				sel_x0 = sel_x1 = std::clamp(ix, 0, iw - 1);
				sel_y0 = sel_y1 = std::clamp(iy, 0, ih - 1);
				redraw();
				break;
			case T_PICK:
				if (inside(ix, iy)) (button == 3 ? bg_color : fg_color) = get(ix, iy);
				if (scroll && scroll->parent()) scroll->parent()->redraw();
				break;
			case T_ZOOM:
				set_zoom(button == 1 ? (zoom < 2 ? 2 : zoom * 2) : zoom / 2);
				break;
			case T_FILL:
				push_undo();
				flood(ix, iy, stroke);
				redraw();
				break;
			case T_PENCIL:
				push_undo();
				plot(ix, iy, stroke);
				redraw();
				break;
			case T_BRUSH:
				push_undo();
				dab(ix, iy, brush_size(), stroke);
				redraw();
				break;
			case T_ERASER:
				push_undo();
				square(ix, iy, eraser_side(), bg_color);
				redraw();
				break;
			case T_AIR:
				push_undo();
				air_cb(this);
				break;
			default:  // line and shapes: keep the picture to draw the preview over it
				push_undo();
				base = px;
				break;
			}
			return 1;
		}
		case FL_DRAG: {
			if (!pressed) return 0;
			const int ix = to_px(Fl::event_x()), iy = to_py(Fl::event_y());
			update_status(ix, iy);
			switch (tool) {
			case T_SELECT:
				sel_x1 = std::clamp(ix, 0, iw - 1);
				sel_y1 = std::clamp(iy, 0, ih - 1);
				has_sel = sel_x0 != sel_x1 || sel_y0 != sel_y1;
				break;
			case T_PENCIL: line(last_x, last_y, ix, iy, 1, stroke); break;
			case T_BRUSH: line(last_x, last_y, ix, iy, brush_size(), stroke); break;
			case T_ERASER: line(last_x, last_y, ix, iy, eraser_side(), bg_color, true); break;
			case T_AIR: break;  // the timer sprays at the last position
			case T_LINE:
			case T_RECT:
			case T_ELLIPSE:
			case T_ROUND: {
				px = base;
				const bool shift = (Fl::event_state() & FL_SHIFT) != 0;
				if (tool == T_LINE) {
					int ex = ix, ey = iy;
					if (shift) {  // multiples of 45 degrees
						const int dx = ix - start_x, dy = iy - start_y;
						if (std::abs(dx) > 2 * std::abs(dy)) ey = start_y;
						else if (std::abs(dy) > 2 * std::abs(dx)) ex = start_x;
						else { const int s = std::max(std::abs(dx), std::abs(dy)); ex = start_x + (dx < 0 ? -s : s); ey = start_y + (dy < 0 ? -s : s); }
					}
					line(start_x, start_y, ex, ey, size_option + 1, stroke);
				} else {
					draw_shape(tool, start_x, start_y, ix, iy, stroke, other, shift);
				}
				break;
			}
			default: break;
			}
			last_x = ix;
			last_y = iy;
			redraw();
			return 1;
		}
		case FL_RELEASE:
			if (!pressed) return 0;
			pressed = 0;
			Fl::remove_timeout(air_cb, this);
			return 1;
		}
		return Fl_Widget::handle(event);
	}

private:
	int pressed = 0, start_x = 0, start_y = 0, last_x = 0, last_y = 0, size_option_now = 0;
	Rgb stroke{0, 0, 0}, other{255, 255, 255};
	std::vector<uchar> base;
};

// ---- the toolbox ----

// A 16 x 16 glyph for each tool, drawn with the primitives of FLTK
void draw_glyph(Tool t, int x, int y, int w, int h, Fl_Color c) {
	const int cx = x + w / 2 - 8, cy = y + h / 2 - 8;  // top left of the 16 x 16 square
	fl_color(c);
	fl_line_style(FL_SOLID, 1);
	switch (t) {
	case T_SELECT:
		fl_line_style(FL_DASH, 1);
		fl_rect(cx + 1, cy + 2, 14, 12);
		break;
	case T_ERASER:
		fl_polygon(cx + 3, cy + 13, cx + 9, cy + 5, cx + 14, cy + 9, cx + 8, cy + 13);
		fl_color(FL_WHITE);
		fl_polygon(cx + 3, cy + 13, cx + 5, cy + 10, cx + 10, cy + 13);
		break;
	case T_FILL:
		fl_polygon(cx + 3, cy + 8, cx + 8, cy + 3, cx + 13, cy + 8, cx + 8, cy + 13);
		fl_line(cx + 8, cy + 3, cx + 6, cy + 1);
		fl_rectf(cx + 13, cy + 11, 2, 3);
		break;
	case T_PICK:
		fl_line(cx + 3, cy + 13, cx + 10, cy + 6);
		fl_line(cx + 4, cy + 13, cx + 11, cy + 6);
		fl_rectf(cx + 10, cy + 2, 4, 4);
		break;
	case T_ZOOM:
		fl_arc(cx + 2, cy + 2, 9, 9, 0, 360);
		fl_line(cx + 10, cy + 10, cx + 14, cy + 14);
		fl_line(cx + 11, cy + 10, cx + 15, cy + 14);
		break;
	case T_PENCIL:
		fl_line(cx + 3, cy + 12, cx + 11, cy + 4);
		fl_line(cx + 4, cy + 13, cx + 12, cy + 5);
		fl_polygon(cx + 2, cy + 14, cx + 3, cy + 11, cx + 5, cy + 13);
		fl_rectf(cx + 11, cy + 2, 3, 3);
		break;
	case T_BRUSH:
		fl_line(cx + 7, cy + 9, cx + 13, cy + 3);
		fl_line(cx + 8, cy + 10, cx + 14, cy + 4);
		fl_pie(cx + 1, cy + 8, 7, 7, 0, 360);
		break;
	case T_AIR:
		fl_rectf(cx + 9, cy + 7, 5, 7);
		for (int i = 0; i < 6; i++) fl_point(cx + 2 + (i * 5) % 7, cy + 2 + (i * 3) % 7);
		break;
	case T_LINE:
		fl_line(cx + 2, cy + 13, cx + 13, cy + 2);
		break;
	case T_RECT:
		fl_rect(cx + 1, cy + 3, 14, 10);
		break;
	case T_ELLIPSE:
		fl_arc(cx + 1, cy + 3, 14, 10, 0, 360);
		break;
	case T_ROUND:
		fl_rect(cx + 1, cy + 3, 14, 10);
		fl_color(FL_GRAY);
		fl_rectf(cx + 1, cy + 3, 2, 2);
		fl_rectf(cx + 13, cy + 3, 2, 2);
		fl_rectf(cx + 1, cy + 11, 2, 2);
		fl_rectf(cx + 13, cy + 11, 2, 2);
		fl_color(c);
		fl_point(cx + 2, cy + 4); fl_point(cx + 13, cy + 4); fl_point(cx + 2, cy + 11); fl_point(cx + 13, cy + 11);
		break;
	default: break;
	}
}

class ToolButton : public Fl_Button {
public:
	Tool kind;
	ToolButton(int X, int Y, int W, int H, Tool t, const char *tip) : Fl_Button(X, Y, W, H), kind(t) {
		type(FL_RADIO_BUTTON);
		box(FL_UP_BOX);
		down_box(FL_DOWN_BOX);
		tooltip(tip);
	}
	void draw() override {
		draw_box(value() ? FL_DOWN_BOX : FL_UP_BOX, value() ? fl_color_average(FL_BACKGROUND_COLOR, FL_WHITE, 0.6f) : FL_BACKGROUND_COLOR);
		draw_glyph(kind, x() + (value() ? 1 : 0), y() + (value() ? 1 : 0), w(), h(), FL_FOREGROUND_COLOR);
		if (Fl::focus() == this) draw_focus();
	}
};

// An option of the box under the tools: a line thickness or a fill style
class OptionButton : public Fl_Button {
public:
	bool is_fill;
	int index;
	OptionButton(int X, int Y, int W, int H, bool fill, int i, const char *tip) : Fl_Button(X, Y, W, H), is_fill(fill), index(i) {
		type(FL_RADIO_BUTTON);
		tooltip(tip);
	}
	void draw() override {
		draw_box(value() ? FL_DOWN_BOX : FL_FLAT_BOX, value() ? FL_SELECTION_COLOR : FL_BACKGROUND_COLOR);
		const Fl_Color c = value() ? fl_contrast(FL_FOREGROUND_COLOR, FL_SELECTION_COLOR) : FL_FOREGROUND_COLOR;
		fl_color(active_r() ? c : fl_inactive(c));
		if (!is_fill) {
			fl_rectf(x() + 4, y() + h() / 2 - index / 2 - 1, w() - 8, index + 1);
		} else {
			const int X = x() + 5, Y = y() + 3, W = w() - 10, H = h() - 6;
			if (index != F_OUTLINE) { fl_color(index == F_BOTH ? fl_color_average(c, FL_GRAY, 0.4f) : c); fl_rectf(X, Y, W, H); }
			fl_color(active_r() ? c : fl_inactive(c));
			if (index != F_FILLED) fl_rect(X, Y, W, H);
		}
	}
};

// The colours in use and the palette; left click sets the foreground, right click the background
class PaletteBar : public Fl_Widget {
	static constexpr int kCell = 16, kCols = 14;

public:
	PaletteBar(int X, int Y, int W, int H) : Fl_Widget(X, Y, W, H) {}
	void draw() override {
		fl_color(FL_BACKGROUND_COLOR);
		fl_rectf(x(), y(), w(), h());
		// current colours: background behind, foreground in front
		draw_box(FL_THIN_DOWN_BOX, x() + 2, y() + 2, 34, 34, FL_WHITE);
		fl_color(bg_color.r, bg_color.g, bg_color.b);
		fl_rectf(x() + 15, y() + 15, 16, 16);
		fl_color(FL_BLACK);
		fl_rect(x() + 15, y() + 15, 16, 16);
		fl_color(fg_color.r, fg_color.g, fg_color.b);
		fl_rectf(x() + 7, y() + 7, 16, 16);
		fl_color(FL_BLACK);
		fl_rect(x() + 7, y() + 7, 16, 16);
		for (int i = 0; i < 28; i++) {
			const int cx = x() + 42 + (i % kCols) * kCell, cy = y() + 2 + (i / kCols) * kCell;
			draw_box(FL_THIN_DOWN_BOX, cx, cy, kCell, kCell, fl_rgb_color(kPalette[i].r, kPalette[i].g, kPalette[i].b));
		}
	}
	int handle(int event) override {
		if (event == FL_PUSH) {
			const int col = (Fl::event_x() - x() - 42) / kCell, row = (Fl::event_y() - y() - 2) / kCell;
			if (Fl::event_x() >= x() + 42 && col >= 0 && col < kCols && row >= 0 && row < 2) {
				(Fl::event_button() == 3 ? bg_color : fg_color) = kPalette[row * kCols + col];
				redraw();
				return 1;
			}
		}
		return Fl_Widget::handle(event);
	}
};

PaletteBar *palette;

// ---- window furniture ----

void update_title() {
	std::string t = modified ? "*" : "";
	t += filename.empty() ? _("untitled") : fl_filename_name(filename.c_str());
	t += " - ";
	t += _("Paint");
	win->copy_label(t.c_str());
}

void update_status(int x, int y) {
	if (!status_pos || !canvas) return;  // the canvas calls this while it is being built
	static char pos[48], sz[96];
	if (x < 0 || y < 0 || x >= canvas->iw || y >= canvas->ih) pos[0] = 0;
	else snprintf(pos, sizeof pos, "%d, %d", x, y);
	int sx, sy, sw, sh;
	if (canvas->selection(sx, sy, sw, sh)) snprintf(sz, sizeof sz, "%dx%d  (%dx%d)", canvas->iw, canvas->ih, sw, sh);
	else snprintf(sz, sizeof sz, "%dx%d", canvas->iw, canvas->ih);
	status_pos->label(pos);
	status_size->label(sz);
	status_pos->redraw();
	status_size->redraw();
}

void update_options() {
	const bool sizes = tool == T_BRUSH || tool == T_ERASER || tool == T_AIR || tool == T_LINE || tool == T_RECT || tool == T_ELLIPSE || tool == T_ROUND;
	const bool shapes = tool == T_RECT || tool == T_ELLIPSE || tool == T_ROUND;
	if (sizes) size_group->activate(); else size_group->deactivate();
	if (shapes) fill_group->activate(); else fill_group->deactivate();
	size_group->redraw();
	fill_group->redraw();
}

// ---- files ----

bool write_bmp(const char *path, const Canvas &c) {
	edelib::FileHandle file(fopen(path, "wb"));
	FILE *f = file.get();
	if (!f) return false;
	const std::size_t row = (std::size_t(c.iw) * 3 + 3) & ~std::size_t(3);
	const std::size_t data = row * c.ih;
	std::vector<uchar> head(54, 0);
	auto put32 = [&](int off, std::size_t v) { for (int i = 0; i < 4; i++) head[off + i] = uchar((v >> (8 * i)) & 0xff); };
	head[0] = 'B'; head[1] = 'M';
	put32(2, 54 + data); put32(10, 54); put32(14, 40); put32(18, std::size_t(c.iw)); put32(22, std::size_t(c.ih));
	head[26] = 1; head[28] = 24; put32(34, data);
	bool ok = fwrite(head.data(), 1, head.size(), f) == head.size();
	std::vector<uchar> line(row, 0);
	for (int y = c.ih - 1; y >= 0 && ok; y--) {
		for (int x = 0; x < c.iw; x++) {
			const uchar *p = &c.px[(std::size_t(y) * c.iw + x) * 3];
			line[std::size_t(x) * 3] = p[2]; line[std::size_t(x) * 3 + 1] = p[1]; line[std::size_t(x) * 3 + 2] = p[0];
		}
		ok = fwrite(line.data(), 1, row, f) == row;
	}
	return fclose(file.release()) == 0 && ok;
}

bool has_ext(const std::string &name, const char *ext) {
	const std::size_t n = strlen(ext);
	return name.size() > n && strcasecmp(name.c_str() + name.size() - n, ext) == 0;
}

bool write_file(const std::string &path) {
	bool ok;
	if (has_ext(path, ".bmp")) {
		ok = write_bmp(path.c_str(), *canvas);
	} else {
		Fl_RGB_Image img(canvas->px.data(), canvas->iw, canvas->ih, 3);
		ok = fl_write_png(path.c_str(), &img) == 0;
	}
	if (!ok) fl_alert(_("Can't save the image %s"), path.c_str());
	return ok;
}

bool save_as() {
	Fl_Native_File_Chooser fc;
	fc.title(_("Save image"));
	fc.type(Fl_Native_File_Chooser::BROWSE_SAVE_FILE);
	fc.options(Fl_Native_File_Chooser::SAVEAS_CONFIRM);
	fc.filter("PNG\t*.png\nBMP\t*.bmp\n");
	if (!filename.empty()) {
		std::string dir = filename;
		const std::size_t slash = dir.rfind('/');
		if (slash != std::string::npos) { dir.erase(slash); fc.directory(dir.c_str()); }
	}
	if (fc.show() != 0) return false;
	std::string path = fc.filename();
	if (!has_ext(path, ".png") && !has_ext(path, ".bmp")) path += fc.filter_value() == 1 ? ".bmp" : ".png";
	if (!write_file(path)) return false;
	filename = path;
	modified = false;
	update_title();
	return true;
}

bool save() {
	if (filename.empty() || !(has_ext(filename, ".png") || has_ext(filename, ".bmp"))) return save_as();
	if (!write_file(filename)) return false;
	modified = false;
	update_title();
	return true;
}

// Before the picture is lost: ask. false = the user cancelled.
bool discard_changes() {
	if (!modified) return true;
	switch (fl_choice("%s", _("Cancel"), _("Save"), _("Discard"), _("The picture has unsaved changes."))) {
	case 1: return save();
	case 2: return true;
	default: return false;
	}
}

bool open_path(const char *path) {
	Fl_Shared_Image *sh = Fl_Shared_Image::get(path);
	std::unique_ptr<Fl_RGB_Image> rgb(sh ? edelib::image_to_rgb(sh) : nullptr);
	if (sh) sh->release();
	if (!rgb || !canvas->set_from(rgb.get())) {
		fl_alert(_("Can't load image %s"), path);
		return false;
	}
	filename = path;
	modified = false;
	update_title();
	return true;
}

// ---- menu callbacks ----

void new_cb(Fl_Widget *, void *) {
	if (!discard_changes()) return;
	canvas->new_picture(640, 480);
	filename.clear();
	modified = false;
	update_title();
}
void open_cb(Fl_Widget *, void *) {
	if (!discard_changes()) return;
	Fl_Native_File_Chooser fc;
	fc.title(_("Open image"));
	fc.type(Fl_Native_File_Chooser::BROWSE_FILE);
	fc.filter("Images\t*.{png,bmp,jpg,jpeg,gif,xpm,xbm,pbm,pgm,ppm}\n");
	if (fc.show() == 0) open_path(fc.filename());
}
void save_cb(Fl_Widget *, void *) { save(); }
void save_as_cb(Fl_Widget *, void *) { save_as(); }
void exit_cb(Fl_Widget *, void *) { if (discard_changes()) win->hide(); }
void undo_cb(Fl_Widget *, void *) { canvas->undo(); }
void redo_cb(Fl_Widget *, void *) { canvas->redo(); }
void select_all_cb(Fl_Widget *, void *) {
	canvas->has_sel = true;
	canvas->sel_x0 = canvas->sel_y0 = 0;
	canvas->sel_x1 = canvas->iw - 1;
	canvas->sel_y1 = canvas->ih - 1;
	canvas->redraw();
	update_status(-1, -1);
}
void clear_sel_cb(Fl_Widget *, void *) {
	int x, y, w, h;
	if (!canvas->selection(x, y, w, h)) return;
	canvas->push_undo();
	canvas->fill_rect(x, y, x + w - 1, y + h - 1, bg_color);
	canvas->redraw();
}
void crop_cb(Fl_Widget *, void *) {
	int x, y, w, h;
	if (!canvas->selection(x, y, w, h)) {
		fl_message("%s", _("Select an area with the selection tool first."));
		return;
	}
	canvas->transform([=](Fl_RGB_Image *i) { return edelib::image_crop(i, x, y, w, h); });
}
void rotate_cb(Fl_Widget *, void *data) {
	switch (long(data)) {
	case 0: canvas->transform([](Fl_RGB_Image *i) { return edelib::image_rotate90(i, true); }); break;
	case 1: canvas->transform([](Fl_RGB_Image *i) { return edelib::image_rotate90(i, false); }); break;
	default: canvas->transform([](Fl_RGB_Image *i) { return edelib::image_rotate180(i); }); break;
	}
}
void flip_cb(Fl_Widget *, void *data) {
	const bool h = long(data) == 0;
	canvas->transform([=](Fl_RGB_Image *i) { return edelib::image_flip(i, h); });
}
void invert_cb(Fl_Widget *, void *) { canvas->invert(); }
void clear_all_cb(Fl_Widget *, void *) { canvas->clear_all(); }
void size_cb(Fl_Widget *, void *) {
	char def[32];
	snprintf(def, sizeof def, "%d", canvas->iw);
	const char *ws = fl_input("%s", def, _("Width in pixels:"));
	if (!ws) return;
	const int w = atoi(ws);
	snprintf(def, sizeof def, "%d", canvas->ih);
	const char *hs = fl_input("%s", def, _("Height in pixels:"));
	if (!hs) return;
	const int h = atoi(hs);
	if (w < 1 || h < 1 || w > kMaxSide || h > kMaxSide) { fl_alert(_("The size must be between 1 and %d."), kMaxSide); return; }
	// resizing the canvas keeps what fits; the new area is the background colour
	canvas->push_undo();
	std::vector<uchar> np(std::size_t(w) * h * 3);
	for (std::size_t i = 0; i < np.size(); i += 3) { np[i] = bg_color.r; np[i + 1] = bg_color.g; np[i + 2] = bg_color.b; }
	for (int y = 0; y < std::min(h, canvas->ih); y++)
		std::copy_n(&canvas->px[std::size_t(y) * canvas->iw * 3], std::size_t(std::min(w, canvas->iw)) * 3, &np[std::size_t(y) * w * 3]);
	canvas->px.swap(np);
	canvas->iw = w;
	canvas->ih = h;
	canvas->has_sel = false;
	canvas->apply_size();
}
void zoom_cb(Fl_Widget *, void *data) { canvas->set_zoom(int(long(data))); }

void tool_cb(Fl_Widget *w, void *) {
	tool = static_cast<ToolButton *>(w)->kind;
	update_options();
}
void size_option_cb(Fl_Widget *w, void *) { size_option = static_cast<OptionButton *>(w)->index - 1; }
void fill_option_cb(Fl_Widget *w, void *) { fill_style = FillStyle(static_cast<OptionButton *>(w)->index); }

const Fl_Menu_Item kMenu[] = {
    {N_("&File"), 0, 0, 0, FL_SUBMENU},
    {N_("&New"), FL_CTRL + 'n', new_cb},
    {N_("&Open..."), FL_CTRL + 'o', open_cb},
    {N_("&Save"), FL_CTRL + 's', save_cb},
    {N_("Save &as..."), FL_CTRL + FL_SHIFT + 's', save_as_cb, 0, FL_MENU_DIVIDER},
    {N_("E&xit"), FL_CTRL + 'q', exit_cb},
    {0},
    {N_("&Edit"), 0, 0, 0, FL_SUBMENU},
    {N_("&Undo"), FL_CTRL + 'z', undo_cb},
    {N_("&Redo"), FL_CTRL + 'y', redo_cb, 0, FL_MENU_DIVIDER},
    {N_("Select &all"), FL_CTRL + 'a', select_all_cb},
    {N_("C&lear selection"), FL_Delete, clear_sel_cb},
    {N_("&Crop to selection"), 0, crop_cb},
    {0},
    {N_("&View"), 0, 0, 0, FL_SUBMENU},
    {N_("Zoom &100%"), 0, zoom_cb, (void *)1L},
    {N_("Zoom &200%"), 0, zoom_cb, (void *)2L},
    {N_("Zoom &400%"), 0, zoom_cb, (void *)4L},
    {N_("Zoom &800%"), 0, zoom_cb, (void *)8L},
    {0},
    {N_("&Image"), 0, 0, 0, FL_SUBMENU},
    {N_("Flip &horizontally"), 0, flip_cb, (void *)0L},
    {N_("Flip &vertically"), 0, flip_cb, (void *)1L, FL_MENU_DIVIDER},
    {N_("Rotate &right"), FL_CTRL + 'r', rotate_cb, (void *)0L},
    {N_("Rotate &left"), FL_CTRL + 'l', rotate_cb, (void *)1L},
    {N_("Rotate 180\302\260"), 0, rotate_cb, (void *)2L, FL_MENU_DIVIDER},
    {N_("&Invert colors"), FL_CTRL + 'i', invert_cb},
    {N_("C&anvas size..."), 0, size_cb},
    {N_("Clear &image"), FL_CTRL + FL_SHIFT + 'n', clear_all_cb},
    {0},
    {0}};

}  // namespace

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-paint");

	int first = 1;
	Fl::args(argc, argv, first);
	if (first < argc && strcmp(argv[first], "--help") == 0) {
		printf(_("Usage: ede-paint [OPTIONS] [IMAGE_FILE]\n\nAvailable options:\n%s\n"), Fl::help);
		return 0;
	}

	fl_open_display();
	fl_register_images();
	Fl_Image::RGB_scaling(FL_RGB_SCALING_NEAREST);  // zoom shows the pixels, not a blur
	Fl_Tooltip::enable();

	const int WW = 760, WH = 592, MB = 24, TB = 56, PB = 40, SB = 22;
	const int Y = MB + edelib::ToolBar::HEIGHT;
	win = new edelib::Window(WW, WH);

	Fl_Menu_Bar *menubar = new Fl_Menu_Bar(0, 0, WW, MB);
	// the menu texts go through gettext once, here
	std::vector<Fl_Menu_Item> items(kMenu, kMenu + sizeof(kMenu) / sizeof(kMenu[0]));
	for (auto &i : items) if (i.text) i.text = _(i.text);
	menubar->copy(items.data());

	auto *bar = new edelib::ToolBar(0, MB, WW);
	bar->add("document-new", _("New (Ctrl+N)"), new_cb, nullptr, _("New"));
	bar->add("document-open", _("Open (Ctrl+O)"), open_cb, nullptr, _("Open"));
	bar->add("document-save", _("Save (Ctrl+S)"), save_cb, nullptr, _("Save"));
	bar->gap();
	bar->add("edit-undo", _("Undo (Ctrl+Z)"), undo_cb, nullptr, _("Undo"));
	bar->add("edit-redo", _("Redo (Ctrl+Y)"), redo_cb, nullptr, _("Redo"));
	bar->finish();

	// toolbox: two columns of tools, then the options
	Fl_Group *toolbox = new Fl_Group(0, Y, TB, WH - Y - PB - SB);
	toolbox->box(FL_FLAT_BOX);
	static const char *tips[T_COUNT];
	tips[T_SELECT] = _("Select");
	tips[T_ERASER] = _("Eraser");
	tips[T_FILL] = _("Fill with color");
	tips[T_PICK] = _("Pick color");
	tips[T_ZOOM] = _("Magnifier");
	tips[T_PENCIL] = _("Pencil");
	tips[T_BRUSH] = _("Brush");
	tips[T_AIR] = _("Airbrush");
	tips[T_LINE] = _("Line");
	tips[T_RECT] = _("Rectangle");
	tips[T_ELLIPSE] = _("Ellipse");
	tips[T_ROUND] = _("Rounded rectangle");
	Fl_Group *tools = new Fl_Group(0, Y + 2, TB, 6 * 26 + 2);
	for (int i = 0; i < T_COUNT; i++) {
		ToolButton *b = new ToolButton(2 + (i % 2) * 26, Y + 4 + (i / 2) * 26, 26, 26, Tool(i), tips[i]);
		b->callback(tool_cb);
		if (Tool(i) == tool) b->value(1);
	}
	tools->end();
	size_group = new Fl_Group(2, Y + 6 * 26 + 12, 52, 5 * 12 + 4);
	size_group->box(FL_THIN_DOWN_BOX);
	for (int i = 1; i <= 5; i++) {
		OptionButton *o = new OptionButton(4, Y + 6 * 26 + 14 + (i - 1) * 12, 48, 12, false, i, _("Size"));
		o->callback(size_option_cb);
		if (i == 1) o->value(1);
	}
	size_group->end();
	fill_group = new Fl_Group(2, Y + 6 * 26 + 12 + 5 * 12 + 8, 52, 3 * 16 + 4);
	fill_group->box(FL_THIN_DOWN_BOX);
	static const char *fill_tips[3];
	fill_tips[0] = _("Outline");
	fill_tips[1] = _("Outline and fill");
	fill_tips[2] = _("Fill");
	for (int i = 0; i < 3; i++) {
		OptionButton *o = new OptionButton(4, Y + 6 * 26 + 12 + 5 * 12 + 10 + i * 16, 48, 16, true, i, fill_tips[i]);
		o->callback(fill_option_cb);
		if (i == 0) o->value(1);
	}
	fill_group->end();
	toolbox->end();

	scroll = new Fl_Scroll(TB, Y, WW - TB, WH - Y - PB - SB);
	scroll->box(FL_DOWN_FRAME);
	scroll->color(fl_color_average(FL_BACKGROUND_COLOR, FL_BLACK, 0.7f));
	canvas = new Canvas(TB + 2, Y + 2, 640, 480);
	scroll->end();
	scroll->resizable(0);

	palette = new PaletteBar(0, WH - PB - SB, WW, PB);
	Fl_Group *status = new Fl_Group(0, WH - SB, WW, SB);
	status_pos = new Fl_Box(0, WH - SB, 120, SB);
	status_pos->box(FL_THIN_DOWN_BOX);
	status_pos->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
	status_size = new Fl_Box(120, WH - SB, 200, SB);
	status_size->box(FL_THIN_DOWN_BOX);
	status_size->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
	Fl_Box *spacer = new Fl_Box(320, WH - SB, WW - 320, SB);
	spacer->box(FL_THIN_DOWN_BOX);
	status->resizable(spacer);
	status->end();

	win->resizable(scroll);
	win->size_range(320, 240);
	win->callback([](Fl_Widget *, void *) { if (discard_changes()) win->hide(); });
	win->end();

	update_options();
	update_status(-1, -1);
	if (first < argc) {
		std::string path = argv[first];
		if (path[0] != '/') { const char *pwd = getenv("PWD"); if (pwd) path = std::string(pwd) + "/" + path; }
		open_path(path.c_str());
	}
	update_title();

	win->show(argc, argv);
	return Fl::run();
}
