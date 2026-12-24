// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// The row of tabs: click to choose, drag to reorder, middle click or the cross to close, and a
// button for a new one.

#pragma once

#include <FL/Fl_Widget.H>

#include <functional>
#include <string>
#include <vector>

class TabBar : public Fl_Widget {
public:
	static constexpr int HEIGHT = 28;

	TabBar(int X, int Y, int W);

	std::function<void(int)> on_choose;
	std::function<void(int from, int to)> on_move;
	std::function<void(int)> on_close;
	std::function<void()> on_new;

	void set(std::vector<std::string> titles, int current);
	int handle(int event) override;

protected:
	void draw() override;

private:
	static constexpr int MAX_TAB = 220, NEW = 30, CROSS = 20;
	int tab_width() const;
	int tab_at(int x) const;  // -1: none

	std::vector<std::string> titles_;
	int current_ = 0, pressed_ = -1, press_x_ = 0;
	bool dragging_ = false, on_cross_ = false;
};
