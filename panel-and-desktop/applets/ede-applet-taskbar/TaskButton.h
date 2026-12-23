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

#ifndef __TASKBUTTON_H__
#define __TASKBUTTON_H__

#include <FL/Fl_Button.H>

/* a window of the compositor's list (wlr-foreign-toplevel-management, see WaylandToplevels.h) */
class TaskButton : public Fl_Button {
private:
	/* the Wayland toplevel handle of the window */
	void  *toplevel;

	void clear_image(void);
public:
	TaskButton(int X, int Y, int W, int H, const char *l = 0);
	~TaskButton();

	void draw(void);
	/* the window menu at (X, Y) */
	void display_menu(int X, int Y);
	/* the Menu key and Shift+F10 open the menu */
	int handle(int e);

	void  set_toplevel(void *t) { toplevel = t; }
	void *get_toplevel(void) { return toplevel; }
	void  update_from_toplevel(const char *title, const char *app_id);
};

#endif
