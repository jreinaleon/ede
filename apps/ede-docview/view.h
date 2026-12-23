// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// The widget that shows the pages: scrolling, zoom, rotation, text selection, links and the
// marks of a search.
#pragma once

#include <map>
#include <memory>
#include <string>
#include <vector>

#include <FL/Fl_Group.H>
#include <FL/Fl_RGB_Image.H>
#include <FL/Fl_Scrollbar.H>

#include "document.h"
#include "layout.h"

enum class Zoom { WIDTH, PAGE, FIXED };

class DocView : public Fl_Group {
public:
	DocView(int x, int y, int w, int h);

	void set_document(const docv::Document *doc);  // null: nothing open
	void set_message(const std::string &text);     // shown when nothing is open

	int page() const;                        // the one being read, from 0
	void go_to(int page, double top = 0);    // 'top' in points of the unrotated page
	double offset() const { return oy_; }
	void set_offset(double y);

	Zoom zoom_mode() const { return mode_; }
	double zoom() const;                     // 1 is 100 %
	void set_zoom(Zoom mode, double factor = 1);
	void zoom_step(int direction);           // about the middle of the view
	void rotate(int quarters);

	void scroll_by(int dx, int dy);
	void scroll_screen(int direction);       // almost one view height

	// Search: every match of 'query' is marked, and 'current' of page 'on' stands out
	void set_query(const std::string &query);
	const std::vector<docv::Rect> &matches(int page);
	void set_current(int on, int current);
	void reveal(int page, const docv::Rect &area);

	bool has_selection() const { return selecting_done_; }
	void select_all();
	void clear_selection();
	std::string selected_text() const;

	// called when the page or the zoom changes, and when a link is followed
	void (*on_change)() = nullptr;
	void (*on_link)(const docv::Link &link) = nullptr;
	void (*on_selected)() = nullptr;

	void draw() override;
	void resize(int x, int y, int w, int h) override;
	int handle(int event) override;

private:
	struct Cached {
		double scale = 0;
		int rotation = -1;
		bool stale = true;  // the marks changed
		docv::Picture picture;
		std::vector<unsigned char> marked;
		std::unique_ptr<Fl_RGB_Image> image;
	};
	struct Place {
		int page = 0;
		docv::Point point;
	};

	int view_w() const;
	int view_h() const;
	double points_scale() const;  // logical pixels per point
	void relayout(bool keep_place);
	void update_bars();
	void clamp();
	void changed();
	void marks_changed();
	void paint_marks(int page, Cached &c);
	void draw_page(int page, int X, int Y);
	Place place_at(int mx, int my) const;
	const docv::Link *link_at(int mx, int my);
	void span(int page, docv::Point &from, docv::Point &to) const;
	bool ordered(Place &first, Place &last) const;

	const docv::Document *doc_ = nullptr;
	docv::Layout layout_;
	std::string message_;
	Fl_Scrollbar *vbar_, *hbar_;
	Zoom mode_ = Zoom::WIDTH;
	double factor_ = 1;
	int rotation_ = 0;
	int ox_ = 0, oy_ = 0;
	int jumped_page_ = -1, jumped_oy_ = 0;  // the page asked for, while nothing moves

	std::map<int, Cached> cache_;
	std::map<int, std::vector<docv::Link>> links_;
	std::map<int, std::vector<docv::Rect>> matches_;
	std::string query_;
	int current_page_ = -1, current_ = -1;

	Place anchor_, head_;
	bool selecting_done_ = false, dragging_ = false, panning_ = false, moved_ = false;
	std::map<int, std::vector<docv::Rect>> selected_;
	int push_x_ = 0, push_y_ = 0;
	docv::Link pushed_link_;
	bool on_pushed_link_ = false;
};
