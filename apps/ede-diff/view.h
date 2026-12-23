// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// The two files side by side: line numbers, colours for what differs, a strip that shows where
// the differences are, scrolling and selection of lines.
#pragma once

#include <string>
#include <vector>

#include <FL/Fl_Group.H>
#include <FL/Fl_Scrollbar.H>

#include "diff.h"

class DiffView : public Fl_Group {
public:
	DiffView(int x, int y, int w, int h);

	// the files must outlive what is shown
	void show_files(const ediff::File &a, const ediff::File &b, std::vector<ediff::Row> rows,
	                std::vector<ediff::Block> blocks);
	void show_message(const std::string &text);  // instead of the files

	int differences() const { return static_cast<int>(blocks_.size()); }
	int current() const { return current_; }  // the difference gone to, -1: none
	void step(int direction);                 // to the next (1) or the previous (-1) one
	void copy_selection(int clipboard);       // 0: the selection, 1: the clipboard

	void (*on_change)() = nullptr;              // the current difference changed
	void (*on_drop)(int side, const std::string &text) = nullptr;  // side 0: left

	void draw() override;
	void resize(int x, int y, int w, int h) override;
	int handle(int event) override;

private:
	int view_w() const;  // both panes
	int view_h() const;
	int visible_rows() const;
	void update_bars();
	void scroll_to(int top, int left);
	void go_to(int block);
	int row_at(int y) const;
	void draw_side(int row, int side, int x, int y, int w);
	void draw_strip(int x, int y, int h);

	const ediff::File *files_[2] = {nullptr, nullptr};
	std::vector<std::string> text_[2];  // the lines, ready to draw
	std::vector<ediff::Row> rows_;
	std::vector<ediff::Block> blocks_;
	std::string message_;
	Fl_Scrollbar *vbar_, *hbar_;
	int top_ = 0;   // first row shown
	int left_ = 0;  // pixels scrolled sideways
	std::size_t widest_ = 0;  // characters
	int gutter_ = 0;          // width of the line numbers
	int current_ = -1;
	int side_ = 0;                // of the selection
	int anchor_ = -1, head_ = -1;  // selected rows
	bool on_strip_ = false;    // the button went down on the strip
	bool selecting_ = false;   // or on a line
};
