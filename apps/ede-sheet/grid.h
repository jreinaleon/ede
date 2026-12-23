// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The grid of cells: drawing, the selection, and moving with the mouse and the keys.
#ifndef EDE_SHEET_GRID_H
#define EDE_SHEET_GRID_H

#include <FL/Fl_Table.H>

#include <functional>
#include <string>

#include "model.h"

class Grid : public Fl_Table {
public:
	Grid(int X, int Y, int W, int H, const sheetapp::Model &model);

	// what the window does
	std::function<void()> leaving;   // the selection is about to move
	std::function<void()> selected;  // it moved
	std::function<void(bool)> edit;  // edit the cell, keeping its text or not
	std::function<void()> clear;
	std::function<void(const char *)> pasted;
	std::function<void()> context_menu;
	// the text being typed in the cell of the cursor, or nullptr
	std::function<const char *()> typing;

	int row() const { return row_; }
	int col() const { return col_; }
	sheetapp::Area area() const;
	// moves the cursor; with extend the other corner of the selection stays
	void go(int row, int col, bool extend = false);
	void select(const sheetapp::Area &area);
	void select_all();

	// after the sheet changed: enough rows and columns to work in
	void refresh();
	// another sheet: the cursor back to A1 and columns as wide as their text
	void reset();
	void columns_inserted(int at, int count);
	void columns_removed(int at, int count);

	int handle(int event) override;

private:
	const sheetapp::Model &model_;
	int row_ = 0, col_ = 0, anchor_row_ = 0, anchor_col_ = 0;
	bool dragging_ = false;
	bool pressed_ = false;  // the button went down on a cell or header

	void draw_cell(TableContext context, int R, int C, int X, int Y, int W, int H) override;
	void set_size(int rows, int cols);
	void show_cursor();
	int key();
	void jump(int drow, int dcol, bool extend);
};

#endif
