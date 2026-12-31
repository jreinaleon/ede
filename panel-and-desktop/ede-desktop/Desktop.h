// SPDX-FileCopyrightText: 2013 Sanel Zukan
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 *
 * Copyright (C) 2013 Sanel Zukan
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

#ifndef __EDE_DESKTOP_H__
#define __EDE_DESKTOP_H__

#include <FL/Fl_Menu_Button.H>
#include <edelib/DesktopFile.h>
#include <edelib/edelib-global.h>
#include <edelib/Debug.h>
#include <list>
#include <edelib/edelib-global.h>
#include <string.h>
#include <string>
#include <memory>

#ifdef USE_EDELIB_WINDOW
# include <edelib/Window.h>
# define EDE_DESKTOP_WINDOW EDELIB_NS_PREPEND(Window)
#else
# include <FL/Fl_Window.H>
# define EDE_DESKTOP_WINDOW Fl_Window
#endif

#include "Globals.h"

#define EDE_DESKTOP_APP "ede-desktop"

class Fl_Multiline_Input;
struct SelectionOverlay;
struct IconOptions;
class  DesktopIcon;
class  Wallpaper;

typedef std::list<DesktopIcon*> DesktopIconList;
typedef std::list<DesktopIcon*>::iterator DesktopIconListIt;

class Desktop : public EDE_DESKTOP_WINDOW {
private:
	/* SelectionOverlay is complete only in Desktop.cpp, where ~Desktop() is defined */
	std::unique_ptr<SelectionOverlay> selbox;
	std::unique_ptr<DesktopConfig>    conf;
	std::unique_ptr<IconOptions>      icon_opts;

	std::string dpath;
	Fl_Menu_Button *dmenu;
	Wallpaper                     *wallpaper;
	
	int selection_x, selection_y;
	/* last recorded pointer position, so icon can be created at position where menu is clicked */
	int last_px, last_py;
	bool moving;

	/* in-place rename: the field, the icon, and the icon whose label was clicked */
	Fl_Multiline_Input *rename_input;
	DesktopIcon *renaming;
	DesktopIcon *rename_pending;

	/* so we can track selected icons; one or multiselection */
	DesktopIconList  selectionbuf;

	/* what the panel covers at the top and at the bottom of the screen */
	int area_top = 0, area_bottom = 0;
	/* 'Y' moved, if needed, so that an icon of this height and its label are not covered */
	int uncovered_y(int Y, int icon_h) const;

	/* inotify on the desktop folder, -1 without it */
	int watch_fd;
	void watch_desktop_folder(void);
public:
	Desktop();
	~Desktop();

	const char *desktop_path(void);

	void show(void);
	void update_workarea(void);
	void read_config(void);

	void         read_desktop_folder(const char *dpath = NULL);
	DesktopIcon *read_desktop_file(const char *path, const char *base = 0, DesktopConfig *positions = 0);
	
	/* icons for what appeared in the folder since it was read, none for what is gone */
	void sync_desktop_folder(void);
	/* a menu, a dialog, a drag or a rename holds an icon: not the moment to remove any */
	bool busy_with_icons(void) const;

	void arrange_icons(void);
	bool remove_icon(DesktopIcon *di, bool real_delete);
	/* the Delete key: the selected icons go to the trash, asking once */
	void delete_selection(void);
	bool rename_icon(DesktopIcon *di, const char *name);
	void edit_icon(DesktopIcon *di);
	bool save_icons_positions(void);
	bool create_folder(const char *name);

	/* the home folder and trash icons, added or removed as the settings say */
	void update_special_icons(void);
	void update_trash_image(void);
	/* a drag released on the trash icon moves the dragged icons there; false if it was not on it */
	bool drop_on_trash(int px, int py);

	void unfocus_all(void);
	void select(DesktopIcon *ic, bool do_redraw = true);
	void select_only(DesktopIcon *ic);
	bool in_selection(const DesktopIcon *ic);
	void move_selection(int x, int y, bool apply);
	bool spot_taken(const DesktopIcon *self, int X, int Y, int W, int H);
	void place_free(DesktopIcon *icon, int X, int Y);
	/* every icon to its saved place, inside the screen and never on top of another */
	void layout_icons(void);
	/* reads what the panel says it covers */
	void read_panel_area(void);

	DesktopIcon *below_mouse(int px, int py);
	DesktopIcon *label_below_mouse(int px, int py);

	/* rename in place: an input field over the label (F2, or a click on the label of the selected icon) */
	void start_rename(DesktopIcon *ic);
	void finish_rename(bool commit);
	void draw_rename_field(void);
	DesktopIcon *renaming_icon(void) const { return renaming; }
	void select_in_area(void);

	/* use with the keyboard: the icons (arrows, Home, End, Enter, Ctrl+A) and the menus */
	bool handle_navigation(void);
	void keyboard_select(DesktopIcon *ic, bool extend);

	void draw(void);
	int  handle(int event);
	void resize(int X, int Y, int W, int H);
};

#endif
