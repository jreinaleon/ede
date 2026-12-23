// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Where the pages go: one under another, centred, with the zoom and the rotation chosen.
#pragma once

#include <string>

#include "document.h"

namespace docv {

// A place of the unrotated page (points) on the page turned 'rotation' quarter turns, and back
Point turn(Point p, Size page, int rotation);
Point unturn(Point p, Size page, int rotation);
Rect turn(Rect r, Size page, int rotation);

struct Box {
	int x = 0, y = 0, w = 0, h = 0;
};

class Layout {
public:
	static constexpr int GAP = 8;  // pixels around and between pages

	// 'scale': pixels per point
	void set(const std::vector<Size> &pages, double scale, int rotation, int view_width);
	const Box &box(int page) const { return boxes_[page]; }
	int pages() const { return static_cast<int>(boxes_.size()); }
	int width() const { return width_; }
	int height() const { return height_; }
	// The page at height y (the next one for a gap; the last one below everything)
	int page_at(int y) const;

private:
	std::vector<Box> boxes_;
	int width_ = 0, height_ = 0;
};

// Pixels per point so that the widest page, or one whole page, fits in the view
double fit_width(double page_width, int view_width);
double fit_page(Size page, int view_width, int view_height);

// "1-3,5" and the like: pages of a print job, all inside 1..pages
bool valid_page_ranges(const std::string &text, int pages);

}  // namespace docv
