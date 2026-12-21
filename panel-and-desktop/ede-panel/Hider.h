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

#include <FL/Fl_Button.H>
#include <vector>

#ifndef __HIDER_H__
#define __HIDER_H__

class Hider : public Fl_Button {
private:
	int old_x, old_y, is_hidden;
	/* applets hidden by the Hider; the ones that hid themselves stay hidden */
	std::vector<Fl_Widget*> hidden;
public:
	Hider();
	int  handle(int e) override;
	int  panel_hidden(void) { return is_hidden; }
	void panel_hidden(int s) { is_hidden = s; }

	void panel_show(void);
	void panel_hide(void);
	void post_show(void);
	void post_hide(void);
};

#endif
