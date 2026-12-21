// SPDX-FileCopyrightText: 2012 Sanel Zukan
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 *
 * Copyright (C) 2012 Sanel Zukan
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

#include <unistd.h>
#include <FL/Fl.H>
#include <FL/Fl_Window.H>
#include <edelib/Nls.h>
#include <edelib/Debug.h>

#include "Hider.h"
#include "AppletHover.h"
#include "Panel.h"

static void hide_cb(Fl_Widget*, void *h) {
	Hider *hh = (Hider*)h;
	hh->panel_hidden() ? hh->panel_show() : hh->panel_hide();
}

/* the same light shade under the pointer as the applets */
int Hider::handle(int e) {
	if(applet_hover_handle(this, e))
		return 1;

	return Fl_Button::handle(e);
}

Hider::Hider() : Fl_Button(0, 0, 10, 25, "@>"), old_x(0), old_y(0), is_hidden(0) {
	labelsize(8);
	box(FL_FLAT_BOX);
	tooltip(_("Hide panel"));
	callback(hide_cb, this);
}

/* a Wayland client cannot move its window: the panel's layer surface shrinks instead */
void Hider::panel_hide(void) {
	Panel *p = (Panel*)parent();
	post_hide();
	p->collapse(true, w() + 2 * Fl::box_dx(p->box()));
}

void Hider::post_hide(void) {
	Panel *p = (Panel*)parent();

	/* hide all children on panel except us */
	hidden.clear();
	for(int i = 0; i < p->children(); i++) {
		Fl_Widget *c = p->child(i);
		if(c != this && c->visible()) {
			c->hide();
			hidden.push_back(c);
		}
	}

	/* append us to the beginning */
	old_x = x();
	old_y = y();

	position(0 + Fl::box_dx(p->box()), y());
	label("@<");

	panel_hidden(1);
	tooltip(_("Show panel"));
}

void Hider::panel_show(void) {
	post_show();
	((Panel*)parent())->collapse(false, 0);
}

void Hider::post_show(void) {
	Panel *p = (Panel*)parent();

	/* show again what we hid */
	for(int i = 0; i < p->children(); i++) {
		Fl_Widget *c = p->child(i);
		for(Fl_Widget *h : hidden)
			if(h == c) c->show();
	}
	hidden.clear();

	/* move ourself to previous position */
	position(old_x, old_y);
	label("@>");

	panel_hidden(0);
	tooltip(_("Hide panel"));
}
