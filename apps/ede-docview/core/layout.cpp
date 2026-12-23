// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "layout.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace docv {

Point turn(Point p, Size s, int rotation) {
	switch (rotation & 3) {
	case 1: return {s.h - p.y, p.x};
	case 2: return {s.w - p.x, s.h - p.y};
	case 3: return {p.y, s.w - p.x};
	default: return p;
	}
}

Point unturn(Point p, Size s, int rotation) {
	switch (rotation & 3) {
	case 1: return {p.y, s.h - p.x};
	case 2: return {s.w - p.x, s.h - p.y};
	case 3: return {s.w - p.y, p.x};
	default: return p;
	}
}

Rect turn(Rect r, Size s, int rotation) {
	const Point a = turn(Point{r.x1, r.y1}, s, rotation), b = turn(Point{r.x2, r.y2}, s, rotation);
	return {std::min(a.x, b.x), std::min(a.y, b.y), std::max(a.x, b.x), std::max(a.y, b.y)};
}

void Layout::set(const std::vector<Size> &pages, double scale, int rotation, int view_width) {
	boxes_.clear();
	boxes_.reserve(pages.size());
	width_ = view_width;
	for (const Size &s : pages) {
		Box b;
		b.w = std::max(1, static_cast<int>(std::lround(((rotation & 1) ? s.h : s.w) * scale)));
		b.h = std::max(1, static_cast<int>(std::lround(((rotation & 1) ? s.w : s.h) * scale)));
		width_ = std::max(width_, b.w + 2 * GAP);
		boxes_.push_back(b);
	}
	int y = GAP;
	for (Box &b : boxes_) {
		b.x = (width_ - b.w) / 2;
		b.y = y;
		y += b.h + GAP;
	}
	height_ = y;
}

int Layout::page_at(int y) const {
	const auto it = std::partition_point(boxes_.begin(), boxes_.end(), [y](const Box &b) { return b.y + b.h <= y; });
	if (it == boxes_.end()) return std::max(0, pages() - 1);
	return static_cast<int>(it - boxes_.begin());
}

double fit_width(double page_width, int view_width) {
	return std::max(1, view_width - 2 * Layout::GAP) / std::max(1.0, page_width);
}

double fit_page(Size page, int view_width, int view_height) {
	return std::min(fit_width(page.w, view_width), fit_width(page.h, view_height));
}

bool valid_page_ranges(const std::string &text, int pages) {
	size_t i = 0;
	auto number = [&](long &n) {
		const size_t start = i;
		n = 0;
		while (i < text.size() && std::isdigit(static_cast<unsigned char>(text[i])) && i - start < 9)
			n = n * 10 + (text[i++] - '0');
		return i > start && n >= 1 && n <= pages;
	};
	for (;;) {
		long first = 0, last = 0;
		if (!number(first)) return false;
		if (i < text.size() && text[i] == '-') {
			i++;
			if (!number(last) || last < first) return false;
		}
		if (i == text.size()) return true;
		if (text[i++] != ',') return false;
	}
}

}  // namespace docv
