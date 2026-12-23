// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "view.h"

#include <algorithm>
#include <cmath>

#include <FL/Fl.H>
#include <FL/fl_draw.H>

namespace {

constexpr int ROW = 18, STRIP = 14, PAD = 4, MIDDLE = 2;

int text_size() { return FL_NORMAL_SIZE; }

// a colour of a difference, mixed with the background so that dark themes work
Fl_Color tint(unsigned char r, unsigned char g, unsigned char b, float weight) {
	return fl_color_average(fl_rgb_color(r, g, b), FL_BACKGROUND2_COLOR, weight);
}

// background of a row of that kind, and of the characters that differ in it
Fl_Color back_of(ediff::Kind kind, bool strong) {
	const float w = strong ? 0.55f : 0.22f;
	switch (kind) {
		case ediff::Kind::Changed: return tint(230, 170, 0, w);
		case ediff::Kind::Removed: return tint(220, 40, 40, w);
		case ediff::Kind::Added: return tint(30, 160, 40, w);
		default: return FL_BACKGROUND2_COLOR;
	}
}

}  // namespace

DiffView::DiffView(int X, int Y, int W, int H) : Fl_Group(X, Y, W, H) {
	box(FL_NO_BOX);
	const int sb = Fl::scrollbar_size();
	vbar_ = new Fl_Scrollbar(X + W - sb, Y, sb, H - sb);
	hbar_ = new Fl_Scrollbar(X, Y + H - sb, W - sb, sb);
	hbar_->type(FL_HORIZONTAL);
	vbar_->linesize(3);
	hbar_->linesize(16);
	vbar_->callback([](Fl_Widget *w, void *v) {
		auto *view = static_cast<DiffView *>(v);
		view->scroll_to(static_cast<Fl_Scrollbar *>(w)->value(), view->left_);
	}, this);
	hbar_->callback([](Fl_Widget *w, void *v) {
		auto *view = static_cast<DiffView *>(v);
		view->scroll_to(view->top_, static_cast<Fl_Scrollbar *>(w)->value());
	}, this);
	end();
	update_bars();
}

int DiffView::view_w() const { return w() - Fl::scrollbar_size() - STRIP; }
int DiffView::view_h() const { return h() - Fl::scrollbar_size(); }
int DiffView::visible_rows() const { return std::max(1, view_h() / ROW); }

void DiffView::show_files(const ediff::File &a, const ediff::File &b, std::vector<ediff::Row> rows,
                          std::vector<ediff::Block> blocks) {
	files_[0] = &a;
	files_[1] = &b;
	rows_ = std::move(rows);
	blocks_ = std::move(blocks);
	message_.clear();
	widest_ = 0;
	std::size_t most = 1;
	for (int side = 0; side < 2; side++) {
		text_[side].clear();
		for (const std::string &line : files_[side]->lines) {
			text_[side].push_back(ediff::printable(line));
			widest_ = std::max(widest_, ediff::columns(text_[side].back()));
		}
		most = std::max(most, text_[side].size());
	}
	fl_font(FL_COURIER, text_size());
	gutter_ = static_cast<int>(std::ceil(fl_width(std::to_string(most).c_str()))) + 2 * PAD;
	top_ = left_ = 0;
	current_ = anchor_ = head_ = -1;
	if (!blocks_.empty()) go_to(0);
	update_bars();
	redraw();
}

void DiffView::show_message(const std::string &text) {
	files_[0] = files_[1] = nullptr;
	text_[0].clear();
	text_[1].clear();
	rows_.clear();
	blocks_.clear();
	message_ = text;
	top_ = left_ = 0;
	widest_ = 0;
	current_ = anchor_ = head_ = -1;
	update_bars();
	redraw();
}

void DiffView::update_bars() {
	const int rows = static_cast<int>(rows_.size()), shown = visible_rows();
	top_ = std::clamp(top_, 0, std::max(0, rows - shown));
	fl_font(FL_COURIER, text_size());
	const int pane = std::max(1, (view_w() - MIDDLE) / 2 - gutter_);
	const int wide = static_cast<int>(std::ceil(static_cast<double>(widest_) * fl_width("0"))) + 2 * PAD;
	left_ = std::clamp(left_, 0, std::max(0, wide - pane));
	vbar_->value(top_, shown, 0, std::max(rows, shown));
	hbar_->value(left_, pane, 0, std::max(wide, pane));
}

void DiffView::scroll_to(int top, int left) {
	top_ = top;
	left_ = left;
	update_bars();
	redraw();
}

void DiffView::resize(int X, int Y, int W, int H) {
	Fl_Widget::resize(X, Y, W, H);
	const int sb = Fl::scrollbar_size();
	vbar_->resize(X + W - sb, Y, sb, H - sb);
	hbar_->resize(X, Y + H - sb, W - sb, sb);
	update_bars();
}

void DiffView::go_to(int block) {
	current_ = block;
	const int first = static_cast<int>(blocks_[static_cast<std::size_t>(block)].first);
	// a third from the top, to show what comes before
	scroll_to(first - visible_rows() / 3, left_);
	if (on_change) on_change();
}

void DiffView::step(int direction) {
	const int n = differences();
	if (n == 0) return;
	const auto first = [this](int i) { return static_cast<int>(blocks_[static_cast<std::size_t>(i)].first); };
	const bool seen = current_ >= 0 && first(current_) >= top_ && first(current_) < top_ + visible_rows();
	int to = current_ + direction;
	if (!seen) {  // scrolled away: the one after, or before, what is shown
		if (direction > 0) {
			to = 0;
			while (to < n - 1 && first(to) < top_) to++;
		} else {
			to = n - 1;
			while (to > 0 && first(to) >= top_ + visible_rows()) to--;
		}
	}
	go_to(std::clamp(to, 0, n - 1));
}

void DiffView::copy_selection(int clipboard) {
	if (anchor_ < 0 || !files_[side_]) return;
	std::string out;
	for (int r = std::min(anchor_, head_); r <= std::max(anchor_, head_); r++) {
		const ediff::Row &row = rows_[static_cast<std::size_t>(r)];
		const long line = side_ == 0 ? row.a : row.b;
		if (line < 0) continue;
		const std::string &raw = files_[side_]->lines[static_cast<std::size_t>(line)];
		std::string_view text = raw;
		if (text.ends_with('\r')) text.remove_suffix(1);
		// as written, tabs included, when it is UTF-8
		if (fl_utf8test(text.data(), static_cast<unsigned>(text.size())))
			out.append(text);
		else
			out += text_[side_][static_cast<std::size_t>(line)];
		out += '\n';
	}
	if (!out.empty()) Fl::copy(out.data(), static_cast<int>(out.size()), clipboard);
}

int DiffView::row_at(int Y) const {
	if (rows_.empty()) return -1;
	return std::clamp(top_ + (Y - y()) / ROW, 0, static_cast<int>(rows_.size()) - 1);
}

void DiffView::draw_side(int r, int side, int X, int Y, int W) {
	const ediff::Row &row = rows_[static_cast<std::size_t>(r)];
	const long line = side == 0 ? row.a : row.b;
	const bool selected = anchor_ >= 0 && side == side_ && r >= std::min(anchor_, head_) && r <= std::max(anchor_, head_);

	fl_color(line < 0 ? fl_color_average(FL_BACKGROUND_COLOR, FL_BACKGROUND2_COLOR, 0.7f) : back_of(row.kind, false));
	if (selected) fl_color(FL_SELECTION_COLOR);
	fl_rectf(X, Y, W, ROW);
	if (line < 0) return;

	const std::string &text = text_[side][static_cast<std::size_t>(line)];
	const Fl_Color fore = selected ? fl_contrast(FL_FOREGROUND_COLOR, FL_SELECTION_COLOR) : FL_FOREGROUND_COLOR;
	const int baseline = Y + (ROW + fl_height()) / 2 - fl_descent();

	const std::string number = std::to_string(line + 1);
	fl_color(selected ? fore : fl_color_average(FL_FOREGROUND_COLOR, FL_BACKGROUND2_COLOR, 0.55f));
	fl_draw(number.c_str(), X + gutter_ - PAD - static_cast<int>(std::ceil(fl_width(number.c_str()))), baseline);

	fl_push_clip(X + gutter_, Y, W - gutter_, ROW);
	const int tx = X + gutter_ + PAD - left_;
	if (row.kind == ediff::Kind::Changed && !selected) {
		const std::string &a = text_[0][static_cast<std::size_t>(row.a)], &b = text_[1][static_cast<std::size_t>(row.b)];
		const ediff::Span span = ediff::changed_span(a, b);
		const std::size_t end = side == 0 ? span.a_end : span.b_end;
		if (end > span.begin) {
			const double from = fl_width(text.data(), static_cast<int>(span.begin));
			const double width = fl_width(text.data() + span.begin, static_cast<int>(end - span.begin));
			fl_color(back_of(row.kind, true));
			fl_rectf(tx + static_cast<int>(from), Y, static_cast<int>(std::ceil(width)), ROW);
		}
	}
	fl_color(fore);
	if (!text.empty()) fl_draw(text.data(), static_cast<int>(text.size()), tx, baseline);
	fl_pop_clip();
}

void DiffView::draw_strip(int X, int Y, int H) {
	fl_color(FL_BACKGROUND_COLOR);
	fl_rectf(X, Y, STRIP, H);
	if (rows_.empty()) return;
	const double each = static_cast<double>(H) / std::max<double>(static_cast<double>(rows_.size()), visible_rows());
	for (const ediff::Block &block : blocks_) {
		const int from = static_cast<int>(static_cast<double>(block.first) * each);
		const int to = static_cast<int>(static_cast<double>(block.last + 1) * each);
		fl_color(back_of(rows_[block.first].kind, true));
		fl_rectf(X + 2, Y + from, STRIP - 4, std::max(2, to - from));
	}
	// what is on screen
	fl_color(FL_FOREGROUND_COLOR);
	fl_rect(X, Y + static_cast<int>(top_ * each), STRIP, std::max(4, static_cast<int>(visible_rows() * each)));
}

void DiffView::draw() {
	if (damage() == FL_DAMAGE_CHILD) {
		update_child(*vbar_);
		update_child(*hbar_);
		return;
	}
	const int vw = view_w(), vh = view_h();
	fl_push_clip(x(), y(), vw, vh);
	fl_color(FL_BACKGROUND2_COLOR);
	fl_rectf(x(), y(), vw, vh);
	if (!files_[0]) {
		fl_color(FL_FOREGROUND_COLOR);
		fl_font(FL_HELVETICA, FL_NORMAL_SIZE);
		fl_draw(message_.c_str(), x() + 2 * PAD, y(), vw - 4 * PAD, vh, FL_ALIGN_CENTER | FL_ALIGN_WRAP, nullptr, 0);
	} else {
		fl_font(FL_COURIER, text_size());
		const int pane = (vw - MIDDLE) / 2;
		const int end = std::min(static_cast<int>(rows_.size()), top_ + vh / ROW + 1);
		for (int r = top_; r < end; r++) {
			const int ry = y() + (r - top_) * ROW;
			draw_side(r, 0, x(), ry, pane);
			draw_side(r, 1, x() + pane + MIDDLE, ry, vw - pane - MIDDLE);
		}
		fl_color(FL_DARK2);
		fl_rectf(x() + pane, y(), MIDDLE, vh);
		if (current_ >= 0) {  // a frame around the current difference
			const ediff::Block &block = blocks_[static_cast<std::size_t>(current_)];
			const int from = static_cast<int>(block.first) - top_, to = static_cast<int>(block.last) - top_ + 1;
			fl_color(FL_FOREGROUND_COLOR);
			fl_xyline(x(), y() + from * ROW, x() + vw - 1);
			fl_xyline(x(), y() + to * ROW - 1, x() + vw - 1);
		}
	}
	fl_pop_clip();
	draw_strip(x() + vw, y(), vh);
	fl_color(FL_BACKGROUND_COLOR);
	fl_rectf(x() + w() - Fl::scrollbar_size(), y() + vh, Fl::scrollbar_size(), Fl::scrollbar_size());
	draw_child(*vbar_);
	draw_child(*hbar_);
}

int DiffView::handle(int event) {
	const int strip_x = x() + view_w();
	const bool in_view = Fl::event_x() < strip_x && Fl::event_y() < y() + view_h();
	auto strip_scroll = [this] {
		const double rows = std::max<double>(static_cast<double>(rows_.size()), visible_rows());
		scroll_to(static_cast<int>((Fl::event_y() - y()) * rows / std::max(1, view_h())) - visible_rows() / 2, left_);
	};
	switch (event) {
		case FL_DND_ENTER:
		case FL_DND_DRAG:
		case FL_DND_LEAVE:
		case FL_DND_RELEASE:
			return 1;
		case FL_PASTE:
			if (on_drop)
				on_drop(Fl::event_x() < x() + view_w() / 2 ? 0 : 1,
				        std::string(Fl::event_text(), static_cast<std::size_t>(Fl::event_length())));
			return 1;
		case FL_FOCUS:
		case FL_UNFOCUS:
			return 1;
		case FL_MOUSEWHEEL: {
			const bool sideways = Fl::event_state(FL_SHIFT);
			const int dx = sideways ? Fl::event_dy() : Fl::event_dx();
			const int dy = sideways ? 0 : Fl::event_dy();
			scroll_to(top_ + 3 * dy, left_ + 48 * dx);
			return 1;
		}
		case FL_PUSH:
			selecting_ = false;
			if (Fl::event_x() >= strip_x && Fl::event_x() < strip_x + STRIP && Fl::event_y() < y() + view_h()) {
				on_strip_ = true;
				strip_scroll();
				return 1;
			}
			on_strip_ = false;
			if (in_view && !rows_.empty()) {
				take_focus();
				const int side = Fl::event_x() < x() + view_w() / 2 ? 0 : 1;
				const int row = row_at(Fl::event_y());
				if (!(Fl::event_state(FL_SHIFT) && anchor_ >= 0 && side == side_)) anchor_ = row;
				side_ = side;
				head_ = row;
				selecting_ = true;
				redraw();
				return 1;
			}
			break;
		case FL_DRAG:
			if (on_strip_) {
				strip_scroll();
				return 1;
			}
			if (selecting_ && anchor_ >= 0) {
				if (Fl::event_y() < y()) scroll_to(top_ - 1, left_);
				else if (Fl::event_y() >= y() + view_h()) scroll_to(top_ + 1, left_);
				head_ = row_at(std::clamp(Fl::event_y(), y(), y() + view_h() - 1));
				redraw();
				return 1;
			}
			break;
		case FL_RELEASE:
			if (selecting_ || on_strip_) {
				if (selecting_) copy_selection(0);
				selecting_ = on_strip_ = false;
				return 1;
			}
			break;
		case FL_KEYBOARD: {
			if (Fl::focus() != this || Fl::event_state(FL_ALT)) break;
			if (Fl::event_state(FL_CTRL) && Fl::event_key() == 'c') {
				copy_selection(1);
				return 1;
			}
			const int page = std::max(1, visible_rows() - 1);
			switch (Fl::event_key()) {
				case FL_Up: scroll_to(top_ - 1, left_); return 1;
				case FL_Down: scroll_to(top_ + 1, left_); return 1;
				case FL_Left: scroll_to(top_, left_ - 32); return 1;
				case FL_Right: scroll_to(top_, left_ + 32); return 1;
				case FL_Page_Up: scroll_to(top_ - page, left_); return 1;
				case FL_Page_Down: scroll_to(top_ + page, left_); return 1;
				case FL_Home: scroll_to(0, 0); return 1;
				case FL_End: scroll_to(static_cast<int>(rows_.size()), left_); return 1;
				default: break;
			}
			break;
		}
		default: break;
	}
	return Fl_Group::handle(event);
}
