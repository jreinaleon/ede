// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include <FL/Fl.H>
#include <FL/platform.H>
#include <FL/fl_accessibility.H>
#include <edelib/Nls.h>

#include "DropDown.h"
#include "Applet.h"
#include "Panel.h"

#define DROP_PADDING  5
#define DROP_MIN_W    35
#define DROP_BUTTON_W 18
/* closes when the pointer has been away this long */
#define CLOSE_TICK    0.25
#define CLOSE_TICKS   8

DropDown::DropDown(Panel *p) : Fl_Double_Window(DROP_MIN_W, DROP_MIN_W, "ede-panel-dropdown"),
	panel(p), idle_ticks(0) {
	box(FL_UP_BOX);
	fl_accessible_name(this, _("More applets"));
	end();
}

DropDown::~DropDown() {
	Fl::remove_timeout(close_cb, this);
}

void DropDown::arrange(const std::vector<Fl_Widget*> &applets) {
	int width = DROP_MIN_W, height = DROP_PADDING;
	for(Fl_Widget *o : applets) {
		if(o->w() + 2 * DROP_PADDING > width)
			width = o->w() + 2 * DROP_PADDING;
		height += o->h() + DROP_PADDING;
	}

	/* the applets keep their own size: no scaling with the window */
	resizable(NULL);
	size(width, height);

	int y = DROP_PADDING;
	for(Fl_Widget *o : applets) {
		o->position((width - o->w()) / 2, y);
		y += o->h() + DROP_PADDING;
	}
	redraw();
}

void DropDown::place(bool top, int edge, int right) {
	fl_wl_layer_set_margin(this, top ? edge : 0, right, top ? 0 : edge, 0);
}

void DropDown::open(bool top, int edge, int right) {
	const int anchor = (top ? FL_WL_ANCHOR_TOP : FL_WL_ANCHOR_BOTTOM) | FL_WL_ANCHOR_RIGHT;
	/* -1: the margins count from the screen edges, whatever space the panel reserves */
	fl_wl_layer_window(this, FL_WL_LAYER_TOP, anchor, -1, FL_WL_KEYBOARD_ON_DEMAND,
	                   "ede-panel-dropdown");
	place(top, edge, right);
	show();

	idle_ticks = 0;
	Fl::remove_timeout(close_cb, this);
	Fl::add_timeout(CLOSE_TICK, close_cb, this);
}

void DropDown::close(void) {
	Fl::remove_timeout(close_cb, this);
	if(shown())
		hide();
}

/* stays while the pointer is on it or on the panel, or one of the applets has a popup open */
void DropDown::close_cb(void *data) {
	DropDown *d = (DropDown*)data;
	if(!d->shown())
		return;

	Fl_Widget *below = Fl::belowmouse();
	bool used = Fl::grab() || Fl::pushed() ||
	            (below && (below == d || below->window() == d ||
	                       below == d->panel || below->window() == d->panel));
	for(Fl_Window *win = Fl::first_window(); win && !used; win = Fl::next_window(win))
		used = (win != d && win != d->panel);

	if(used)
		d->idle_ticks = 0;
	else if(++d->idle_ticks >= CLOSE_TICKS) {
		d->close();
		return;
	}
	Fl::repeat_timeout(CLOSE_TICK, close_cb, data);
}

int DropDown::handle(int e) {
	if(e == EDE_PANEL_EVENT_RELAYOUT) {
		/* an applet changed: the panel decides again what goes where */
		panel->handle(e);
		return 1;
	}

	if((e == FL_KEYBOARD || e == FL_SHORTCUT) && Fl::event_key() == FL_Escape) {
		close();
		return 1;
	}

	return Fl_Double_Window::handle(e);
}

DropButton::DropButton() : Fl_Button(0, 0, DROP_BUTTON_W, DROP_BUTTON_W) {
	box(FL_FLAT_BOX);
	down_box(FL_DOWN_BOX);
	tooltip(_("More applets"));
	fl_accessible_name(this, _("More applets"));
}

void DropButton::direction(bool top) {
	label(top ? "@-22>" : "@-28>");
}
