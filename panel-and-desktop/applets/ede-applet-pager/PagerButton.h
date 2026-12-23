// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef __PAGERBUTTON_H__
#define __PAGERBUTTON_H__

#include <FL/Fl_Button.H>

class PagerButton : public Fl_Button {
private:
	int   wlabel;
	bool  selected = false;
public:
	PagerButton(int X, int Y, int W, int H, const char *l = 0) : Fl_Button(X, Y, W, H), wlabel(0)
	{ }

	void set_workspace_label(int l);
	int  get_workspace_label(void) { return wlabel; }

	void select_it(int i);
	void draw(void) override;
};

#endif
