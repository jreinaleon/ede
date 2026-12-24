// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "TabBar.h"

#include <FL/Fl.H>
#include <FL/fl_draw.H>

#include <algorithm>
#include <cstdlib>

TabBar::TabBar(int X, int Y, int W) : Fl_Widget(X, Y, W, HEIGHT) {}

void TabBar::set(std::vector<std::string> titles, int current) {
	if (titles == titles_ && current == current_) return;
	titles_ = std::move(titles);
	current_ = current;
	redraw();
}

int TabBar::tab_width() const {
	return titles_.empty() ? MAX_TAB : std::clamp((w() - NEW) / int(titles_.size()), 1, int(MAX_TAB));
}

int TabBar::tab_at(int px) const {
	const int i = px < x() ? -1 : (px - x()) / tab_width();
	return i >= 0 && i < int(titles_.size()) ? i : -1;
}

void TabBar::draw() {
	fl_push_clip(x(), y(), w(), h());
	fl_rectf(x(), y(), w(), h(), fl_darker(FL_BACKGROUND_COLOR));
	const int tw = tab_width();
	fl_font(FL_HELVETICA, FL_NORMAL_SIZE);
	for (int i = 0; i < int(titles_.size()); i++) {
		const int left = x() + i * tw;
		const bool here = i == current_;
		draw_box(here ? FL_THIN_UP_BOX : FL_THIN_DOWN_BOX, left, y() + (here ? 1 : 3), tw,
		         h() - (here ? 1 : 3), here ? FL_BACKGROUND_COLOR : fl_darker(FL_BACKGROUND_COLOR));
		const int room = tw - 10 - (tw > 2 * CROSS ? CROSS : 0);
		fl_color(FL_FOREGROUND_COLOR);
		fl_push_clip(left + 6, y(), std::max(room, 0), h());
		fl_draw(titles_[i].c_str(), int(titles_[i].size()), left + 6, y() + (h() + fl_height()) / 2 - fl_descent());
		fl_pop_clip();
		if (tw > 2 * CROSS) {
			const int cx = left + tw - CROSS / 2 - 3, cy = y() + h() / 2 + 1;
			fl_line(cx - 3, cy - 3, cx + 3, cy + 3);
			fl_line(cx - 3, cy + 3, cx + 3, cy - 3);
		}
	}
	const int nx = x() + int(titles_.size()) * tw + NEW / 2, ny = y() + h() / 2;
	fl_color(FL_FOREGROUND_COLOR);
	fl_xyline(nx - 5, ny, nx + 5);
	fl_yxline(nx, ny - 5, ny + 5);
	fl_pop_clip();
}

int TabBar::handle(int event) {
	const int i = tab_at(Fl::event_x()), tw = tab_width();
	switch (event) {
		case FL_PUSH:
			pressed_ = i;
			press_x_ = Fl::event_x();
			dragging_ = false;
			on_cross_ = i >= 0 && tw > 2 * CROSS && Fl::event_x() >= x() + (i + 1) * tw - CROSS - 3;
			if (i < 0) {
				const int plus = x() + int(titles_.size()) * tw;
				if (Fl::event_x() >= plus && Fl::event_x() < plus + NEW && on_new) on_new();
			} else if (!on_cross_ && Fl::event_button() == FL_LEFT_MOUSE && on_choose) {
				on_choose(i);
			}
			return 1;
		case FL_DRAG: {
			if (pressed_ < 0 || on_cross_ || Fl::event_button() != FL_LEFT_MOUSE) return 1;
			if (!dragging_ && std::abs(Fl::event_x() - press_x_) < 8) return 1;
			dragging_ = true;
			const int to = std::clamp((Fl::event_x() - x()) / tw, 0, int(titles_.size()) - 1);
			if (to != pressed_ && on_move) {
				const int from = pressed_;
				pressed_ = to;
				on_move(from, to);
			}
			return 1;
		}
		case FL_RELEASE:
			if (i >= 0 && i == pressed_ && !dragging_ && on_close &&
			    (Fl::event_button() == FL_MIDDLE_MOUSE || (on_cross_ && Fl::event_button() == FL_LEFT_MOUSE)))
				on_close(i);
			pressed_ = -1;
			return 1;
		default:
			return Fl_Widget::handle(event);
	}
}
