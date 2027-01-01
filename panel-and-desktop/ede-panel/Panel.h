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

#ifndef __PANEL_H__
#define __PANEL_H__

#include <edelib/Rounded.h>
#include <edelib/Window.h>
#include "AppletManager.h"

#define EDE_PANEL_CAST_TO_PANEL(obj)   ((Panel*)(obj))
#define EDE_PANEL_GET_PANEL_OBJECT(w)  (EDE_PANEL_CAST_TO_PANEL(w->parent()))

EDELIB_NS_USING_AS(Window, PanelWindow)

enum {
	PANEL_POSITION_TOP,
	PANEL_POSITION_BOTTOM
};

class Hider;
class DropDown;
class DropButton;

/* id of the foreign callback ede-panel-conf sends after it saves the settings */
#define EDE_PANEL_CONFIG_CHANGED "ede-panel-config"

class Panel : public PanelWindow, public edelib::RoundedPanel {
private:
	Fl_Widget *clicked;
	Hider     *hider;

	int        vpos;
	int        screen_x, screen_y, screen_w, screen_h;
	int        width_perc; /* user specified panel width */

	/* automatic hiding: the panel slides off the screen edge when nobody uses it */
	bool       autohide;
	bool       concealed;
	bool       keyboard_used; /* a key reached the panel: stay while it has the keyboard */
	int        idle_ticks;
	int        hidden_size; /* pixels left on the screen while concealed */
	Fl_Color   hidden_color; /* and their color */

	AppletManager mgr;

	/* the drop-down for the applets from the fourth on; NULL when not configured */
	DropDown   *drop;
	DropButton *drop_button;

	void read_config(void);
	void do_layout(void);
	bool drop_position(int &edge, int &right);
	void close_drop(void);
	/* the applets' popups, before another menu or popup opens */
	void close_popups(void);
	static void drop_cb(Fl_Widget *, void *data);
	bool menu_wanted(void);
	void show_menu(int X);
	bool in_use(void) const;
	void set_concealed(bool c);
	static void autohide_cb(void *data);
	void draw(void);
public:
	Panel();
	~Panel();

	/* reads the settings again and applies them to the running panel */
	void apply_config(void);
	/* show a concealed panel; it hides again when left alone */
	void reveal(void);

	void show(void);
	void hide(void);
	void update_size_and_pos(bool create);
	int  handle(int e);
	void resize(int X, int Y, int W, int H);
	void load_applets(const char *applets);

	int panel_w(void) { return w(); }
	int panel_h(void) { return h(); }

	void screen_size(int &x, int &y, int &w, int &h) {
		x = screen_x;
		y = screen_y;
		w = screen_w;
		h = screen_h;
	}

	/* Hider: shrink the panel to its last keep_w pixels on the right edge, or restore it */
	void collapse(bool c, int keep_w);

	void relayout(void) { do_layout(); }
};

#endif
