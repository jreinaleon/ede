// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "view.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include <FL/Fl.H>
#include <FL/Fl_Window.H>
#include <FL/fl_draw.H>
#include <FL/platform.H>

using docv::Layout;
using docv::Point;
using docv::Rect;

namespace {
constexpr double PIXELS_PER_POINT = 96.0 / 72.0;  // 100 %
constexpr double MIN_ZOOM = 0.1, MAX_ZOOM = 8;
constexpr double STEP = 1.2;
constexpr int LINE = 48;

struct Tint {
	unsigned r, g, b;
};
constexpr Tint SELECTED{150, 190, 255}, FOUND{255, 245, 110}, CURRENT{255, 170, 60};

// Multiply the pixels of a rectangle by a colour, like a highlighter: black text stays black
void tint(std::vector<unsigned char> &rgb, int w, int h, Rect r, Tint t) {
	const int x1 = std::clamp(static_cast<int>(r.x1), 0, w), x2 = std::clamp(static_cast<int>(std::ceil(r.x2)), 0, w);
	const int y1 = std::clamp(static_cast<int>(r.y1), 0, h), y2 = std::clamp(static_cast<int>(std::ceil(r.y2)), 0, h);
	for (int y = y1; y < y2; y++) {
		unsigned char *p = rgb.data() + (static_cast<size_t>(y) * w + x1) * 3;
		for (int x = x1; x < x2; x++, p += 3) {
			p[0] = static_cast<unsigned char>(p[0] * t.r / 255);
			p[1] = static_cast<unsigned char>(p[1] * t.g / 255);
			p[2] = static_cast<unsigned char>(p[2] * t.b / 255);
		}
	}
}
}  // namespace

DocView::DocView(int x, int y, int w, int h) : Fl_Group(x, y, w, h) {
	const int size = Fl::scrollbar_size();
	vbar_ = new Fl_Scrollbar(x + w - size, y, size, h);
	hbar_ = new Fl_Scrollbar(x, y + h - size, w - size, size);
	hbar_->type(FL_HORIZONTAL);
	vbar_->linesize(LINE);
	hbar_->linesize(LINE);
	vbar_->callback([](Fl_Widget *, void *self) {
		auto *v = static_cast<DocView *>(self);
		v->oy_ = v->vbar_->value();
		v->changed();
	}, this);
	hbar_->callback([](Fl_Widget *, void *self) {
		auto *v = static_cast<DocView *>(self);
		v->ox_ = v->hbar_->value();
		v->changed();
	}, this);
	end();
	resizable(nullptr);
	box(FL_FLAT_BOX);
	color(fl_gray_ramp(8));
	update_bars();
}

int DocView::view_w() const { return std::max(1, w() - Fl::scrollbar_size()); }

int DocView::view_h() const {
	return std::max(1, h() - (layout_.width() > view_w() ? Fl::scrollbar_size() : 0));
}

double DocView::points_scale() const {
	if (!doc_) return PIXELS_PER_POINT;
	if (mode_ == Zoom::FIXED) return factor_ * PIXELS_PER_POINT;
	double widest = 1;
	docv::Size first = doc_->size(0);
	for (int i = 0; i < doc_->pages(); i++) {
		const docv::Size s = doc_->size(i);
		widest = std::max(widest, (rotation_ & 1) ? s.h : s.w);
	}
	if (mode_ == Zoom::WIDTH) return docv::fit_width(widest, view_w());
	if (rotation_ & 1) std::swap(first.w, first.h);
	return docv::fit_page(first, view_w(), std::max(1, h()));
}

double DocView::zoom() const { return points_scale() / PIXELS_PER_POINT; }

void DocView::relayout(bool keep_place) {
	// the place being read: a page and how far down in it
	int page = 0;
	double part = 0;
	if (keep_place && layout_.pages() > 0) {
		page = layout_.page_at(oy_ + Layout::GAP);
		const docv::Box &b = layout_.box(page);
		part = static_cast<double>(oy_ + Layout::GAP - b.y) / b.h;
	}
	std::vector<docv::Size> sizes;
	if (doc_)
		for (int i = 0; i < doc_->pages(); i++) sizes.push_back(doc_->size(i));
	const int old_width = layout_.width();
	const double middle = old_width > 0 ? (ox_ + view_w() / 2.0) / old_width : 0.5;
	layout_.set(sizes, points_scale(), rotation_, view_w());
	if (keep_place && layout_.pages() > 0) {
		const docv::Box &b = layout_.box(std::min(page, layout_.pages() - 1));
		oy_ = b.y - Layout::GAP + static_cast<int>(std::lround(part * b.h));
		ox_ = static_cast<int>(std::lround(middle * layout_.width() - view_w() / 2.0));
	}
	update_bars();
}

void DocView::clamp() {
	ox_ = std::clamp(ox_, 0, std::max(0, layout_.width() - view_w()));
	oy_ = std::clamp(oy_, 0, std::max(0, layout_.height() - view_h()));
}

void DocView::update_bars() {
	const int size = Fl::scrollbar_size();
	const bool across = layout_.width() > view_w();
	clamp();
	vbar_->resize(x() + w() - size, y(), size, h() - (across ? size : 0));
	hbar_->resize(x(), y() + h() - size, w() - size, size);
	vbar_->value(oy_, view_h(), 0, std::max(layout_.height(), view_h()));
	hbar_->value(ox_, view_w(), 0, std::max(layout_.width(), view_w()));
	if (doc_) vbar_->show();
	else vbar_->hide();
	if (across) hbar_->show();
	else hbar_->hide();
}

void DocView::changed() {
	update_bars();
	redraw();
	if (on_change) on_change();
}

void DocView::set_document(const docv::Document *doc) {
	doc_ = doc;
	cache_.clear();
	links_.clear();
	matches_.clear();
	query_.clear();
	current_page_ = current_ = -1;
	selected_.clear();
	selecting_done_ = false;
	rotation_ = 0;
	ox_ = oy_ = 0;
	jumped_page_ = -1;
	relayout(false);
	changed();
}

void DocView::set_message(const std::string &text) {
	message_ = text;
	redraw();
}

int DocView::page() const {
	if (layout_.pages() == 0) return 0;
	if (jumped_page_ >= 0 && jumped_oy_ == oy_) return jumped_page_;
	return layout_.page_at(oy_ + view_h() / 3);
}

void DocView::go_to(int page, double top) {
	if (layout_.pages() == 0) return;
	page = std::clamp(page, 0, layout_.pages() - 1);
	const docv::Box &b = layout_.box(page);
	int down = 0;
	if (top > 0 && rotation_ == 0) down = static_cast<int>(top * points_scale());
	oy_ = b.y - Layout::GAP + down;
	clamp();
	jumped_page_ = page;
	jumped_oy_ = oy_;
	changed();
}

void DocView::set_offset(double y) {
	oy_ = static_cast<int>(y);
	changed();
}

void DocView::set_zoom(Zoom mode, double factor) {
	mode_ = mode;
	factor_ = std::clamp(factor, MIN_ZOOM, MAX_ZOOM);
	jumped_page_ = -1;
	relayout(true);
	changed();
}

void DocView::zoom_step(int direction) {
	if (!doc_) return;
	set_zoom(Zoom::FIXED, direction > 0 ? zoom() * STEP : zoom() / STEP);
}

void DocView::rotate(int quarters) {
	if (!doc_) return;
	const int here = page();
	rotation_ = (rotation_ + quarters) & 3;
	relayout(false);
	go_to(here);
}

void DocView::scroll_by(int dx, int dy) {
	ox_ += dx;
	oy_ += dy;
	changed();
}

void DocView::scroll_screen(int direction) { scroll_by(0, direction * std::max(LINE, view_h() - LINE)); }

// ---- marks ----

void DocView::marks_changed() {
	for (auto &entry : cache_) entry.second.stale = true;
	redraw();
}

void DocView::set_query(const std::string &query) {
	query_ = query;
	matches_.clear();
	current_page_ = current_ = -1;
	marks_changed();
}

const std::vector<Rect> &DocView::matches(int page) {
	auto it = matches_.find(page);
	if (it == matches_.end())
		it = matches_.emplace(page, doc_ ? doc_->search(page, query_) : std::vector<Rect>()).first;
	return it->second;
}

void DocView::set_current(int on, int current) {
	current_page_ = on;
	current_ = current;
	marks_changed();
}

void DocView::reveal(int page, const Rect &area) {
	if (page < 0 || page >= layout_.pages()) return;
	const docv::Box &b = layout_.box(page);
	const Rect r = docv::turn(area, doc_->size(page), rotation_);
	const double s = points_scale();
	const int x1 = b.x + static_cast<int>(r.x1 * s), y1 = b.y + static_cast<int>(r.y1 * s);
	const int x2 = b.x + static_cast<int>(r.x2 * s), y2 = b.y + static_cast<int>(r.y2 * s);
	if (y1 < oy_ || y2 > oy_ + view_h()) oy_ = y1 - view_h() / 3;
	if (x1 < ox_ || x2 > ox_ + view_w()) ox_ = x1 - view_w() / 3;
	changed();
}

// ---- selection ----

bool DocView::ordered(Place &first, Place &last) const {
	first = anchor_;
	last = head_;
	if (last.page < first.page) std::swap(first, last);
	return doc_ != nullptr;
}

// The part of the selection in one page
void DocView::span(int page, Point &from, Point &to) const {
	Place first, last;
	ordered(first, last);
	const docv::Size s = doc_->size(page);
	from = page == first.page ? first.point : Point{0, 0};
	to = page == last.page ? last.point : Point{s.w, s.h};
}

void DocView::select_all() {
	if (!doc_) return;
	anchor_ = {0, {0, 0}};
	const docv::Size s = doc_->size(doc_->pages() - 1);
	head_ = {doc_->pages() - 1, {s.w, s.h}};
	selecting_done_ = true;
	selected_.clear();
	marks_changed();
}

void DocView::clear_selection() {
	if (!selecting_done_ && selected_.empty()) return;
	selecting_done_ = false;
	selected_.clear();
	marks_changed();
}

std::string DocView::selected_text() const {
	std::string ret;
	Place first, last;
	if (!selecting_done_ || !ordered(first, last)) return ret;
	constexpr size_t MOST = 4 * 1024 * 1024;  // a safeguard for the clipboard
	for (int p = first.page; p <= last.page && ret.size() < MOST; p++) {
		Point from, to;
		span(p, from, to);
		if (!ret.empty()) ret += '\n';
		ret += doc_->text(p, from, to);
	}
	return ret;
}

// ---- drawing ----

void DocView::paint_marks(int page, Cached &c) {
	const docv::Size s = doc_->size(page);
	const double k = c.picture.scale;
	auto to_pixels = [&](const Rect &r) {
		const Rect t = docv::turn(r, s, rotation_);
		return Rect{t.x1 * k, t.y1 * k, t.x2 * k, t.y2 * k};
	};
	c.marked.clear();
	std::vector<std::pair<Rect, Tint>> marks;
	Place first, last;
	if (selecting_done_ && ordered(first, last) && page >= first.page && page <= last.page) {
		auto it = selected_.find(page);
		if (it == selected_.end()) {
			Point from, to;
			span(page, from, to);
			it = selected_.emplace(page, doc_->selection(page, from, to)).first;
		}
		for (const Rect &r : it->second) marks.emplace_back(to_pixels(r), SELECTED);
	}
	if (!query_.empty()) {
		const auto &found = matches(page);
		for (size_t i = 0; i < found.size(); i++)
			marks.emplace_back(to_pixels(found[i]),
			                   page == current_page_ && static_cast<int>(i) == current_ ? CURRENT : FOUND);
	}
	if (!marks.empty()) {
		c.marked = c.picture.rgb;
		for (const auto &m : marks) tint(c.marked, c.picture.w, c.picture.h, m.first, m.second);
	}
}

void DocView::draw_page(int page, int X, int Y) {
	const docv::Box &b = layout_.box(page);
	// pixels of the screen for each logical one
	double device = 1;
	if (window() && window()->shown())
		device = Fl::screen_scale(window()->screen_num()) * std::max(1, fl_wl_buffer_scale(window()));
	const double scale = points_scale() * device;
	Cached &c = cache_[page];
	if (c.rotation != rotation_ || c.scale != scale) {
		c.image.reset();
		c.picture = doc_->render(page, scale, rotation_);
		c.scale = scale;
		c.rotation = rotation_;
		c.stale = true;
	}
	if (c.picture.rgb.empty()) {
		fl_color(FL_WHITE);
		fl_rectf(X, Y, b.w, b.h);
		return;
	}
	if (c.stale || !c.image) {
		c.image.reset();  // it points into the pixels that are about to change
		paint_marks(page, c);
		const unsigned char *data = c.marked.empty() ? c.picture.rgb.data() : c.marked.data();
		c.image = std::make_unique<Fl_RGB_Image>(data, c.picture.w, c.picture.h, 3);
		c.image->scale(b.w, b.h, 0, 1);
		c.stale = false;
	}
	c.image->draw(X, Y);
}

void DocView::draw() {
	fl_push_clip(x(), y(), w(), h());
	fl_color(color());
	fl_rectf(x(), y(), w(), h());
	if (!doc_) {
		fl_color(FL_WHITE);
		fl_font(FL_HELVETICA, FL_NORMAL_SIZE);
		fl_draw(message_.c_str(), x() + 16, y() + 16, w() - 32, h() - 32,
		        static_cast<Fl_Align>(FL_ALIGN_CENTER | FL_ALIGN_WRAP), nullptr, 0);
		fl_pop_clip();
		return;
	}
	fl_push_clip(x(), y(), view_w(), view_h());
	const int first = layout_.page_at(oy_);
	int last = first;
	for (int p = first; p < layout_.pages(); p++) {
		const docv::Box &b = layout_.box(p);
		if (b.y >= oy_ + view_h()) break;
		draw_page(p, x() + b.x - ox_, y() + b.y - oy_);
		last = p;
	}
	fl_pop_clip();
	// keep only the pages around the ones in sight
	std::erase_if(cache_, [&](const auto &e) { return e.first < first - 1 || e.first > last + 1; });

	draw_child(*vbar_);
	draw_child(*hbar_);
	if (hbar_->visible()) {
		fl_color(FL_BACKGROUND_COLOR);
		fl_rectf(x() + w() - Fl::scrollbar_size(), y() + h() - Fl::scrollbar_size(), Fl::scrollbar_size(),
		         Fl::scrollbar_size());
	}
	fl_pop_clip();
}

void DocView::resize(int X, int Y, int W, int H) {
	const bool same = W == w() && H == h();
	Fl_Widget::resize(X, Y, W, H);
	jumped_page_ = same ? jumped_page_ : -1;
	relayout(true);
	redraw();
	if (!same && on_change) on_change();
}

// ---- events ----

DocView::Place DocView::place_at(int mx, int my) const {
	Place place;
	const int cx = mx - x() + ox_, cy = my - y() + oy_;
	place.page = layout_.page_at(cy);
	const docv::Box &b = layout_.box(place.page);
	const docv::Size s = doc_->size(place.page);
	const double k = points_scale();
	const Point turned{std::clamp<double>(cx - b.x, 0, b.w) / k, std::clamp<double>(cy - b.y, 0, b.h) / k};
	place.point = docv::unturn(turned, s, rotation_);
	return place;
}

const docv::Link *DocView::link_at(int mx, int my) {
	if (!doc_ || mx >= x() + view_w() || my >= y() + view_h()) return nullptr;
	const Place place = place_at(mx, my);
	const docv::Box &b = layout_.box(place.page);
	const int cx = mx - x() + ox_, cy = my - y() + oy_;
	if (cx < b.x || cx >= b.x + b.w || cy < b.y || cy >= b.y + b.h) return nullptr;
	auto it = links_.find(place.page);
	if (it == links_.end()) it = links_.emplace(place.page, doc_->links(place.page)).first;
	for (const docv::Link &l : it->second)
		if (l.area.contains(place.point)) return &l;
	return nullptr;
}

int DocView::handle(int event) {
	const bool on_bar = (vbar_->visible() && Fl::event_inside(vbar_)) || (hbar_->visible() && Fl::event_inside(hbar_));
	switch (event) {
	case FL_FOCUS:
	case FL_UNFOCUS:
		return 1;
	case FL_ENTER:
		return 1;
	case FL_LEAVE:
		if (window()) window()->cursor(FL_CURSOR_DEFAULT);
		return 1;
	case FL_MOVE:
		if (window()) window()->cursor(on_bar || !doc_ ? FL_CURSOR_DEFAULT
		                               : link_at(Fl::event_x(), Fl::event_y()) ? FL_CURSOR_HAND
		                                                                        : FL_CURSOR_INSERT);
		return 1;
	case FL_MOUSEWHEEL:
		if (!doc_) return 0;
		if (Fl::event_state(FL_CTRL)) zoom_step(Fl::event_dy() < 0 ? 1 : -1);
		else if (Fl::event_state(FL_SHIFT)) scroll_by(Fl::event_dy() * LINE, 0);
		else scroll_by(Fl::event_dx() * LINE, Fl::event_dy() * LINE);
		return 1;
	case FL_PUSH: {
		if (on_bar) return Fl_Group::handle(event);
		take_focus();
		if (!doc_) return 1;
		push_x_ = Fl::event_x();
		push_y_ = Fl::event_y();
		moved_ = false;
		panning_ = Fl::event_button() == FL_MIDDLE_MOUSE;
		dragging_ = Fl::event_button() == FL_LEFT_MOUSE;
		const docv::Link *link = dragging_ ? link_at(push_x_, push_y_) : nullptr;
		on_pushed_link_ = link != nullptr;
		if (link) pushed_link_ = *link;
		if (dragging_) {
			clear_selection();
			anchor_ = head_ = place_at(push_x_, push_y_);
		}
		return 1;
	}
	case FL_DRAG: {
		if (!doc_ || (!dragging_ && !panning_)) return Fl_Group::handle(event);
		if (!moved_ && std::abs(Fl::event_x() - push_x_) < 4 && std::abs(Fl::event_y() - push_y_) < 4) return 1;
		moved_ = true;
		if (panning_) {
			scroll_by(push_x_ - Fl::event_x(), push_y_ - Fl::event_y());
			push_x_ = Fl::event_x();
			push_y_ = Fl::event_y();
			return 1;
		}
		if (Fl::event_y() < y()) scroll_by(0, -LINE / 2);
		if (Fl::event_y() > y() + view_h()) scroll_by(0, LINE / 2);
		head_ = place_at(Fl::event_x(), Fl::event_y());
		selecting_done_ = true;
		selected_.clear();
		marks_changed();
		return 1;
	}
	case FL_RELEASE:
		if (dragging_ && !moved_ && on_pushed_link_ && on_link) on_link(pushed_link_);
		else if (dragging_ && moved_ && selecting_done_ && on_selected) on_selected();
		dragging_ = panning_ = false;
		return Fl_Group::handle(event);
	case FL_KEYBOARD: {
		if (!doc_) return 0;
		if (Fl::event_state(FL_CTRL | FL_ALT | FL_META)) return 0;
		const bool across = layout_.width() > view_w();
		switch (Fl::event_key()) {
		case FL_Up: scroll_by(0, -LINE); return 1;
		case FL_Down: scroll_by(0, LINE); return 1;
		case FL_Left:
			if (across) scroll_by(-LINE, 0);
			else go_to(page() - 1);
			return 1;
		case FL_Right:
			if (across) scroll_by(LINE, 0);
			else go_to(page() + 1);
			return 1;
		case FL_Page_Up: scroll_screen(-1); return 1;
		case FL_Page_Down: scroll_screen(1); return 1;
		case ' ': scroll_screen(Fl::event_state(FL_SHIFT) ? -1 : 1); return 1;
		case FL_Home: set_offset(0); return 1;
		case FL_End: set_offset(layout_.height()); return 1;
		default: return 0;
		}
	}
	default:
		return Fl_Group::handle(event);
	}
}
