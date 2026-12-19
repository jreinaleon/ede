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

#ifndef __TASKBAR_H__
#define __TASKBAR_H__

#include <FL/Fl_Group.H>
#include "Applet.h"

class TaskButton;

/*
 * Lists the windows of the Wayland compositor (wlr-foreign-toplevel-management, see
 * WaylandToplevels.h): native Wayland and Xwayland windows alike.
 */
class Taskbar : public Fl_Group {
public:
	TaskButton *curr_active, *prev_active;
	bool fixed_layout;           /* fixed or streched layout of buttons */

public:
	Taskbar();
	~Taskbar();

	void resize(int X, int Y, int W, int H);
	void layout_children(void);

	void activate_window(TaskButton *b);
	void panel_redraw(void);

	/* called from WaylandToplevels.cpp */
	TaskButton *add_toplevel_button(void *toplevel);
	void remove_toplevel_button(TaskButton *b);
	void toplevel_state_changed(TaskButton *b, bool activated);
};

#endif
