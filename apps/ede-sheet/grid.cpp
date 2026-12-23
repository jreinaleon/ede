// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "grid.h"

#include <edelib/Nls.h>

#include <FL/Fl.H>
#include <FL/fl_draw.H>

#include <algorithm>
#include <string>
#include <vector>

namespace {
constexpr int ROW_H = 22, COL_W = 90, MIN_W = 40, MAX_AUTO_W = 300, HEADER_W = 60;
constexpr int MIN_ROWS = 100, MIN_COLS = 26;
}

Grid::Grid(int X, int Y, int W, int H, const sheetapp::Model &model) : Fl_Table(X, Y, W, H), model_(model) {
	row_header(1);
	row_header_width(HEADER_W);
	col_header(1);
	col_header_height(ROW_H);
	col_resize(1);
	col_resize_min(MIN_W);
	end();
	reset();
}

sheetapp::Area Grid::area() const {
	return {std::min(row_, anchor_row_), std::min(col_, anchor_col_), std::max(row_, anchor_row_),
	        std::max(col_, anchor_col_)};
}

void Grid::set_size(int nrows, int ncols) {
	nrows = std::min(nrows, sheetapp::MAX_ROWS);
	ncols = std::min(ncols, sheetapp::MAX_COLS);
	if (nrows > rows()) {
		rows(nrows);
		row_height_all(ROW_H);
	}
	if (ncols > cols()) {
		const int old = cols();
		cols(ncols);
		for (int c = old; c < ncols; c++) col_width(c, COL_W);
	}
}

void Grid::refresh() {
	set_size(std::max({MIN_ROWS, model_.used_rows() + 50, std::max(row_, anchor_row_) + 20}),
	         std::max({MIN_COLS, model_.used_cols() + 5, std::max(col_, anchor_col_) + 3}));
	redraw();
}

void Grid::reset() {
	row_ = col_ = anchor_row_ = anchor_col_ = 0;
	rows(0);
	cols(0);
	refresh();
	fl_font(FL_HELVETICA, FL_NORMAL_SIZE);
	const int measured = std::min(model_.used_rows(), 500);
	for (int c = 0; c < model_.used_cols(); c++) {
		double wide = 0;
		for (int r = 0; r < measured; r++) {
			const std::string &v = model_.value(r, c);
			if (!v.empty()) wide = std::max(wide, fl_width(v.c_str(), static_cast<int>(std::min<std::size_t>(v.size(), 100))));
		}
		col_width(c, std::clamp(static_cast<int>(wide) + 12, COL_W, MAX_AUTO_W));
	}
	row_position(0);
	col_position(0);
}

void Grid::columns_inserted(int at, int count) {
	std::vector<int> widths;
	for (int c = 0; c < cols(); c++) widths.push_back(col_width(c));
	if (at < static_cast<int>(widths.size())) widths.insert(widths.begin() + at, count, COL_W);
	for (int c = 0; c < cols() && c < static_cast<int>(widths.size()); c++) col_width(c, widths[c]);
}

void Grid::columns_removed(int at, int count) {
	std::vector<int> widths;
	for (int c = 0; c < cols(); c++) widths.push_back(col_width(c));
	if (at < static_cast<int>(widths.size()))
		widths.erase(widths.begin() + at, widths.begin() + std::min<int>(at + count, widths.size()));
	widths.resize(cols(), COL_W);
	for (int c = 0; c < cols(); c++) col_width(c, widths[c]);
}

void Grid::show_cursor() {
	const int seen = std::max(1, tih / ROW_H);
	if (row_ < row_position()) row_position(row_);
	else if (row_ >= row_position() + seen) row_position(row_ - seen + 1);
	if (col_ < col_position()) {
		col_position(col_);
		return;
	}
	int left = col_position(), used = 0;
	for (int c = left; c <= col_; c++) used += col_width(c);
	while (used > tiw && left < col_) used -= col_width(left++);
	if (left != col_position()) col_position(left);
}

void Grid::go(int row, int col, bool extend) {
	if (leaving) leaving();
	row_ = std::clamp(row, 0, sheetapp::MAX_ROWS - 1);
	col_ = std::clamp(col, 0, sheetapp::MAX_COLS - 1);
	if (!extend) {
		anchor_row_ = row_;
		anchor_col_ = col_;
	}
	refresh();
	show_cursor();
	if (selected) selected();
}

void Grid::select(const sheetapp::Area &a) {
	go(a.bottom, a.right);
	anchor_row_ = row_;
	anchor_col_ = col_;
	row_ = a.top;
	col_ = a.left;
	refresh();
	show_cursor();
	if (selected) selected();
}

void Grid::select_all() {
	select({0, 0, std::max(model_.used_rows(), 1) - 1, std::max(model_.used_cols(), 1) - 1});
}

// Ctrl+arrow: to the end of the run of filled cells, or to the next one
void Grid::jump(int drow, int dcol, bool extend) {
	const int last_row = std::max(model_.used_rows() - 1, 0), last_col = std::max(model_.used_cols() - 1, 0);
	int r = row_, c = col_;
	auto inside = [&](int y, int x) { return y >= 0 && x >= 0 && y <= last_row && x <= last_col; };
	auto filled = [&](int y, int x) { return !model_.text(y, x).empty(); };
	if (inside(r + drow, c + dcol)) {
		const bool run = filled(r, c) && filled(r + drow, c + dcol);
		while (inside(r + drow, c + dcol)) {
			if (run && !filled(r + drow, c + dcol)) break;
			r += drow;
			c += dcol;
			if (!run && filled(r, c)) break;
		}
	}
	go(r, c, extend);
}

int Grid::key() {
	const int k = Fl::event_key();
	const bool shift = Fl::event_state(FL_SHIFT) != 0, ctrl = Fl::event_state(FL_CTRL) != 0;
	if (Fl::event_state(FL_ALT | FL_META)) return 0;
	const int page = std::max(1, tih / ROW_H - 1);
	switch (k) {
		case FL_Up: ctrl ? jump(-1, 0, shift) : go(row_ - 1, col_, shift); return 1;
		case FL_Down: ctrl ? jump(1, 0, shift) : go(row_ + 1, col_, shift); return 1;
		case FL_Left: ctrl ? jump(0, -1, shift) : go(row_, col_ - 1, shift); return 1;
		case FL_Right: ctrl ? jump(0, 1, shift) : go(row_, col_ + 1, shift); return 1;
		case FL_Page_Up: go(row_ - page, col_, shift); return 1;
		case FL_Page_Down: go(row_ + page, col_, shift); return 1;
		case FL_Home: ctrl ? go(0, 0, shift) : go(row_, 0, shift); return 1;
		case FL_End:
			if (ctrl) go(std::max(model_.used_rows(), 1) - 1, std::max(model_.used_cols(), 1) - 1, shift);
			else go(row_, std::max(model_.used_cols(), 1) - 1, shift);
			return 1;
		case FL_Tab: go(row_, col_ + (shift ? -1 : 1)); return 1;
		case FL_Enter:
		case FL_KP_Enter: go(row_ + (shift ? -1 : 1), col_); return 1;
		case FL_F + 2:
			if (edit) edit(true);
			return 1;
		case FL_Delete:
		case FL_BackSpace:
			if (ctrl) return 0;
			if (clear) clear();
			return 1;
		case FL_Escape: return 0;
		default: break;
	}
	if (ctrl) return 0;  // the menu has these
	// a character, or a dead key that starts one, begins to write in the cell
	const bool dead = k >= 0xfe50 && k <= 0xfe8f;
	const unsigned char first = Fl::event_length() > 0 ? static_cast<unsigned char>(Fl::event_text()[0]) : 0;
	if (dead || (first >= 32 && first != 127)) {
		if (edit) edit(false);
		return 1;
	}
	return 0;
}

int Grid::handle(int event) {
	switch (event) {
		case FL_FOCUS:
		case FL_UNFOCUS:
			redraw();
			return 1;
		case FL_KEYBOARD:
			return key();
		case FL_PASTE:
			if (pasted) pasted(Fl::event_text());
			return 1;
		case FL_PUSH: {
			int R = 0, C = 0;
			ResizeFlag resize;
			const TableContext where = cursor2rowcol(R, C, resize);
			dragging_ = pressed_ = false;
			if (resize != RESIZE_NONE) break;
			const bool right = Fl::event_button() == FL_RIGHT_MOUSE;
			const bool extend = Fl::event_state(FL_SHIFT) != 0;
			if (where == CONTEXT_CELL) {
				// FLTK's table must not see the rest of this press: it selects by itself
				pressed_ = true;
				take_focus();
				const sheetapp::Area a = area();
				const bool inside = R >= a.top && R <= a.bottom && C >= a.left && C <= a.right;
				if (!right || !inside) go(R, C, extend);
				if (right) {
					if (context_menu) context_menu();
				} else if (Fl::event_clicks() > 0 && !extend) {
					Fl::event_clicks(0);
					if (edit) edit(true);
				} else {
					dragging_ = true;
				}
				return 1;
			}
			// a whole row or column, from its header
			if (where == CONTEXT_COL_HEADER || where == CONTEXT_ROW_HEADER) {
				pressed_ = true;
				take_focus();
				if (leaving) leaving();
				const bool column = where == CONTEXT_COL_HEADER;
				const sheetapp::Area a = area();
				// the right button keeps a selection that has the header already
				const bool inside = column ? a.top == 0 && a.bottom == rows() - 1 && C >= a.left && C <= a.right
				                           : a.left == 0 && a.right == cols() - 1 && R >= a.top && R <= a.bottom;
				if (!right || !inside) {
					const bool more = extend && !right;
					const int from_row = more ? anchor_row_ : R, from_col = more ? anchor_col_ : C;
					row_ = column ? 0 : R;
					col_ = column ? C : 0;
					anchor_row_ = column ? rows() - 1 : from_row;
					anchor_col_ = column ? from_col : cols() - 1;
					redraw();
					if (selected) selected();
				}
				if (right && context_menu) context_menu();
				return 1;
			}
			break;
		}
		case FL_DRAG:
			if (dragging_) {
				int r = row_, c = col_, R = 0, C = 0;
				ResizeFlag resize;
				if (cursor2rowcol(R, C, resize) == CONTEXT_CELL) r = R, c = C;
				else {
					// past an edge: one more towards it
					if (Fl::event_y() < tiy) r--;
					if (Fl::event_y() > tiy + tih) r++;
					if (Fl::event_x() < tix) c--;
					if (Fl::event_x() > tix + tiw) c++;
				}
				if (r != row_ || c != col_) go(r, c, true);
				return 1;
			}
			if (pressed_) return 1;
			break;
		case FL_RELEASE:
			if (pressed_) {
				dragging_ = pressed_ = false;
				return 1;
			}
			break;
		default: break;
	}
	return Fl_Table::handle(event);
}

void Grid::draw_cell(TableContext context, int R, int C, int X, int Y, int W, int H) {
	const sheetapp::Area a = area();
	switch (context) {
		case CONTEXT_STARTPAGE:
			fl_font(FL_HELVETICA, FL_NORMAL_SIZE);
			return;
		case CONTEXT_COL_HEADER:
		case CONTEXT_ROW_HEADER: {
			const bool column = context == CONTEXT_COL_HEADER;
			const bool marked = column ? C >= a.left && C <= a.right : R >= a.top && R <= a.bottom;
			const std::string name = column ? ede::column_name(C) : std::to_string(R + 1);
			fl_push_clip(X, Y, W, H);
			fl_draw_box(FL_THIN_UP_BOX, X, Y, W, H, marked ? fl_color_average(FL_SELECTION_COLOR, FL_BACKGROUND_COLOR, 0.35f) : FL_BACKGROUND_COLOR);
			fl_color(FL_FOREGROUND_COLOR);
			fl_font(marked ? FL_HELVETICA_BOLD : FL_HELVETICA, FL_NORMAL_SIZE);
			fl_draw(name.c_str(), X, Y, W, H, FL_ALIGN_CENTER, nullptr, 0);
			fl_pop_clip();
			return;
		}
		case CONTEXT_CELL: {
			const bool current = R == row_ && C == col_;
			const bool marked = R >= a.top && R <= a.bottom && C >= a.left && C <= a.right;
			const char *live = current && typing ? typing() : nullptr;
			std::string text = live ? std::string(live) : model_.value(R, C);
			for (char &ch : text)
				if (static_cast<unsigned char>(ch) < 32) ch = ' ';
			Fl_Color back = FL_BACKGROUND2_COLOR;
			if (marked && !current) back = fl_color_average(FL_SELECTION_COLOR, FL_BACKGROUND2_COLOR, 0.25f);
			fl_push_clip(X, Y, W, H);
			fl_color(back);
			fl_rectf(X, Y, W, H);
			fl_color(fl_color_average(FL_FOREGROUND_COLOR, FL_BACKGROUND2_COLOR, 0.18f));
			fl_line(X + W - 1, Y, X + W - 1, Y + H - 1);
			fl_line(X, Y + H - 1, X + W - 1, Y + H - 1);
			double number;
			const bool numeric = !live && ede::parse_number(text, number);
			const bool error = !live && !text.empty() && text[0] == '#' && !model_.text(R, C).empty() &&
			                   model_.text(R, C)[0] == '=';
			fl_font(FL_HELVETICA, FL_NORMAL_SIZE);
			fl_color(error ? fl_color_average(FL_RED, FL_FOREGROUND_COLOR, 0.8f) : FL_FOREGROUND_COLOR);
			// what is being typed stays in view when it is longer than the cell
			const bool cut = fl_width(text.c_str()) > W - 8;
			const Fl_Align align = (numeric && !cut) || (live && cut) ? FL_ALIGN_RIGHT : FL_ALIGN_LEFT;
			// no symbols: '@' is a character like any other
			fl_draw(text.c_str(), X + 4, Y, W - 8, H, static_cast<Fl_Align>(align | FL_ALIGN_CLIP), nullptr, 0);
			if (current) {
				fl_color(FL_SELECTION_COLOR);
				fl_rect(X, Y, W, H);
				fl_rect(X + 1, Y + 1, W - 2, H - 2);
			}
			fl_pop_clip();
			return;
		}
		default:
			return;
	}
}
