// SPDX-FileCopyrightText: 2012-2013 Sanel Zukan
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 *
 * Copyright (C) 2012-2013 Sanel Zukan
 * 
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 * 
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 * 
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
 */

#include <edelib/Nls.h>
#include <FL/Fl.H>
#include <FL/Fl_Button.H>
#include <edelib/Debug.h>

#include "TaskButton.h"
#include "Taskbar.h"
#include "WaylandToplevels.h"

#define DEFAULT_CHILD_W 175
#define DEFAULT_SPACING 5

static void button_cb(TaskButton *b, void *t) {
	Taskbar *tt = (Taskbar*)t;

	/* a key leaves the button of the last click behind: only a click is a right click */
	if(Fl::event() == FL_RELEASE && Fl::event_button() == FL_RIGHT_MOUSE)
		b->display_menu(Fl::event_x(), Fl::event_y());
	else 
		tt->activate_window(b);
}

Taskbar::Taskbar() : Fl_Group(0, 0, 40, 25), curr_active(NULL), prev_active(NULL) {
	end();

	//box(FL_FLAT_BOX);
	//color(FL_RED);

	/*
	 * Buttons have a maximum width (DEFAULT_CHILD_W) and shrink only when they do not fit,
	 * as on other desktops; stretched buttons made one window fill the whole taskbar.
	 */
	fixed_layout = true;

	/* without wlr-foreign-toplevel-management in the compositor the taskbar stays empty */
	if(!wl_toplevels_start(this))
		E_WARNING(_("%s: the compositor does not list its windows (wlr-foreign-toplevel-management)\n"), E_STRLOC);
}

Taskbar::~Taskbar() {
	wl_toplevels_stop();
}

TaskButton *Taskbar::add_toplevel_button(void *toplevel) {
	TaskButton *b = new TaskButton(0, 0, DEFAULT_CHILD_W, 25);
	b->set_toplevel(toplevel);
	b->callback((Fl_Callback*)button_cb, this);
	add(b);

	layout_children();
	panel_redraw();
	return b;
}

void Taskbar::remove_toplevel_button(TaskButton *b) {
	if(curr_active == b) curr_active = NULL;
	if(prev_active == b) prev_active = NULL;

	remove(b);
	/* may be called from inside the button's own callback (close from its menu) */
	Fl::delete_widget(b);

	layout_children();
	panel_redraw();
}

void Taskbar::toplevel_state_changed(TaskButton *b, bool activated) {
	if(activated) {
		if(curr_active != b) {
			prev_active = curr_active;
			curr_active = b;
		}
	} else if(curr_active == b) {
		curr_active = NULL;
	}

	for(int i = 0; i < children(); i++) {
		TaskButton *o = (TaskButton*)child(i);
		o->box(o == curr_active ? FL_DOWN_BOX : FL_UP_BOX);
	}

	redraw();
}

void Taskbar::resize(int X, int Y, int W, int H) {
	Fl_Widget::resize(X, Y, W, H);
	layout_children();
}

void Taskbar::layout_children(void) {
	if(!children()) return;

	Fl_Widget *o;
	int X, Y, W, child_h, reduce = 0, sz = 0, all_buttons_w = 0;

	X = x() + Fl::box_dx(box());
	Y = y() + Fl::box_dy(box());
	W = w() - Fl::box_dw(box());
	child_h = parent()->h() - 10; /* same sizes as in panel */

	for(int i = 0; i < children(); i++) {
		o = child(i);
		if(!o->visible()) continue;

		sz++;

		/* resize every child to default size so we can calculate total length */
		o->resize(o->x(), o->y(), (fixed_layout ? DEFAULT_CHILD_W : W), child_h);
		all_buttons_w += o->w();

		/* do not include ending spaces */
		if(i != children() - 1)
			all_buttons_w += DEFAULT_SPACING;
	}

	/* find reduction size */
	if(all_buttons_w > W)
		reduce = (all_buttons_w - W) / sz;

	/* now, position each child and resize it if needed */
	for(int i = 0; i < children(); i++) {
		o = child(i);
		if(!o->visible()) continue;

		/*
		 * I'm putting -1 here to leave a small space at the end of group; this will also
		 * make children adaptive to not overflow group in case too many of them was created
		 */
		o->resize(X, Y, o->w() - reduce - 1, child_h);
		X += o->w() + DEFAULT_SPACING;
	}
}

void Taskbar::activate_window(TaskButton *b) {
	E_RETURN_IF_FAIL(b != NULL);

	/* clicking the active window minimizes it; the compositor reports the new states */
	if(b == curr_active && !wl_toplevel_is_minimized(b->get_toplevel()))
		wl_toplevel_minimize(b->get_toplevel());
	else
		wl_toplevel_activate(b->get_toplevel());
}

void Taskbar::panel_redraw(void) {
	parent()->redraw();
}

EDE_PANEL_APPLET_EXPORT (
 Taskbar, 
 EDE_PANEL_APPLET_OPTION_ALIGN_LEFT | EDE_PANEL_APPLET_OPTION_RESIZABLE_H |
 EDE_PANEL_APPLET_OPTION_RIGHT_CLICK,
 "Taskbar",
 "0.1",
 "empty",
 "Sanel Zukan"
)
