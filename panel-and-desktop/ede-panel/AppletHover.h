// SPDX-FileCopyrightText: 2026 EDE Authors
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * Hover shade for clickable panel applets
 * Copyright (C) 2026 EDE Authors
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

#ifndef __APPLETHOVER_H__
#define __APPLETHOVER_H__

#include <FL/Fl.H>
#include <FL/Fl_Widget.H>
#include <edelib/Db.h>

/*
 * A clickable applet shades its background lightly while the pointer is over it, as on
 * other desktops, instead of drawing a button frame. The shade is computed from the
 * current colors, so it follows the color scheme (ede-appearance).
 *
 * Call it first in the applet's handle(): it returns 1 for FL_ENTER and FL_LEAVE (the
 * widget must take FL_ENTER to get FL_LEAVE), 0 for every other event.
 */
inline int applet_hover_handle(Fl_Widget *w, int e) {
	if(e == FL_ENTER) {
		w->color(fl_color_average(FL_BACKGROUND_COLOR, FL_FOREGROUND_COLOR, 0.88f));
		w->redraw();
		return 1;
	}

	if(e == FL_LEAVE) {
		w->color(FL_BACKGROUND_COLOR);
		w->redraw();
		return 1;
	}

	return 0;
}

/*
 * Where an applet's popup goes, in the panel window's coordinates: above a bottom panel, below
 * a top one. The compositor alone does not move it off a panel that reserves no room (a narrow
 * one), and it would cover the panel.
 */
inline int applet_popup_y(const Fl_Widget *applet, int popup_h) {
	edelib::Db db;
	const bool top = db.open_default() && db.get_long("panel.position", 1) == 0;
	/* 5: what is left of the panel under the applet */
	return top ? applet->y() + applet->h() + 5 : applet->y() - popup_h;
}

#endif
