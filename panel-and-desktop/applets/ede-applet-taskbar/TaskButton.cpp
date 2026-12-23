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

#include <stdlib.h>
#include <ctype.h>
#include <string>

#include <FL/Fl.H>
#include <FL/Fl_Pixmap.H>
#include <FL/fl_draw.H>
#include <FL/Fl_Shared_Image.H>

#include <edelib/Debug.h>
#include <edelib/Nls.h>
#include <FL/Fl_Menu_Item.H>
#include <FL/Fl_Multi_Label.H>
#include <edelib/IconLoader.h>
#include <edelib/DesktopFile.h>

#include <map>
#include <string>
#include <stdlib.h>
#include <unistd.h>

#include "TaskButton.h"
#include "WaylandToplevels.h"
#include "Taskbar.h"
#include "icons/window.xpm"

EDELIB_NS_USING(IconLoader)
EDELIB_NS_USING(ICON_SIZE_TINY)
EDELIB_NS_USING(DesktopFile)


static Fl_Pixmap image_window(window_xpm);

static void close_cb(Fl_Widget*, void*);
static void restore_cb(Fl_Widget*, void*);
static void minimize_cb(Fl_Widget*, void*);
static void maximize_cb(Fl_Widget*, void*);

/* label storage for the menu (the menu keeps a pointer to it) */
static Fl_Multi_Label menu_ml_[4];

/* FLTK 1.4 menu items have no image: image on the left, text on the right */
static void set_menu_icon(Fl_Menu_Item *item, Fl_Multi_Label *ml, const Fl_Image *img) {
	if(!img) return;
	if(item->labeltype_ != FL_MULTI_LABEL) {
		ml->labelb = item->text;
		ml->typeb = FL_NORMAL_LABEL;
		item->multi_label(ml);
	}
	ml->typea = FL_IMAGE_LABEL;
	ml->labela = (const char*)img;
}

static Fl_Menu_Item menu_[] = {
	{N_("Restore"), 0, restore_cb, 0},
	{N_("Minimize"), 0, minimize_cb, 0},
	{N_("Maximize"), 0, maximize_cb, 0, FL_MENU_DIVIDER},
	{N_("Close"), 0, close_cb, 0},
	{0}
};

static void redraw_whole_panel(TaskButton *b) {
	/* Taskbar specific member */
	Taskbar *tb = (Taskbar*)b->parent();
	tb->panel_redraw();
}

/* the compositor reports the window's new state, which updates the buttons */
static void close_cb(Fl_Widget*, void *b) {
	wl_toplevel_close(((TaskButton*)b)->get_toplevel());
}

static void restore_cb(Fl_Widget*, void *b) {
	TaskButton *bb = (TaskButton*)b;
	wl_toplevel_activate(bb->get_toplevel());
	redraw_whole_panel(bb);
}

static void minimize_cb(Fl_Widget*, void *b) {
	wl_toplevel_minimize(((TaskButton*)b)->get_toplevel());
}

static void maximize_cb(Fl_Widget*, void *b) {
	TaskButton *bb = (TaskButton*)b;
	wl_toplevel_toggle_maximize(bb->get_toplevel());
	redraw_whole_panel(bb);
}

TaskButton::TaskButton(int X, int Y, int W, int H, const char *l) : Fl_Button(X, Y, W, H, l), toplevel(NULL) {
	box(FL_UP_BOX);
	align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);

	ede_translate_menu(menu_);
	if(IconLoader::inited()) {
		Fl_Shared_Image *img = IconLoader::get("process-stop", ICON_SIZE_TINY);
		set_menu_icon(&menu_[3], &menu_ml_[3], img);
	}

	image(image_window);
}

TaskButton::~TaskButton() {
	clear_image();
}

/* images come from the icon theme (shared) or are the built-in one: nothing to free */
void TaskButton::clear_image(void) {
	image(NULL);
}	

void TaskButton::draw(void) {
	Fl_Color col = value() ? selection_color() : color();
	draw_box(value() ? (down_box() ? down_box() : fl_down(box())) : box(), col);

	if(image()) {
		int X, Y, lw, lh;

		X = x() + 5;
		Y = (y() + h() / 2) - (image()->h() / 2);
		image()->draw(X, Y);

		X += image()->w() + 5;

		if(label()) {
			fl_font(labelfont(), labelsize());
			fl_color(labelcolor());

			lw = lh = 0;
			fl_measure(label(), lw, lh, 0);

			/* use clipping so long labels do not be drawn on the right border, which looks ugly */
			fl_push_clip(x() + Fl::box_dx(box()), 
						 y() + Fl::box_dy(box()), 
						 w() - Fl::box_dw(box()) - 5, 
						 h() - Fl::box_dh(box()));

			Y = (y() + h() / 2) - (lh / 2);

			/* a title wider than the button ends with "..." instead of being cut off */
			int avail = x() + w() - Fl::box_dx(box()) - 5 - X;
			if(lw > avail && avail > 0) {
				std::string t(label());
				const char *dots = "\xe2\x80\xa6"; /* U+2026 HORIZONTAL ELLIPSIS */
				while(!t.empty() && fl_width((t + dots).c_str()) > avail) {
					/* drop the last UTF-8 character */
					size_t n = t.size() - 1;
					while(n > 0 && ((unsigned char)t[n] & 0xC0) == 0x80) n--;
					t.erase(n);
				}
				t += dots;
				fl_draw(t.c_str(), X, Y, avail, lh, align(), 0, 0);
			} else {
				fl_draw(label(), X, Y, lw, lh, align(), 0, 0);
			}

			fl_pop_clip();
		}
	} else {
		draw_label();
	}

	if(Fl::focus() == this)
		draw_focus();
}

int TaskButton::handle(int e) {
	if(e == FL_KEYBOARD && Fl::focus() == this &&
	   (Fl::event_key() == FL_Menu || (Fl::event_key() == FL_F + 10 && Fl::event_state(FL_SHIFT)))) {
		display_menu(x(), y());
		return 1;
	}
	return Fl_Button::handle(e);
}

void TaskButton::display_menu(int X, int Y) {
	const char *t = tooltip();

	/* do not popup tooltip when the menu is on */
	tooltip(NULL);

	/* parameters for callbacks; this is done here, since menu_ is static and shared between buttons */
	menu_[0].user_data(this);
	menu_[1].user_data(this);
	menu_[2].user_data(this);
	menu_[3].user_data(this);

	const Fl_Menu_Item *item = menu_->popup(X, Y, 0, 0, 0);
	if(item && item->callback())
		item->do_callback(this);

	tooltip(t);
}

/*
 * Icon of the desktop entry of a Wayland application id. The id is meant to be the name of
 * the application's desktop file ("ede-calc" -> ede-calc.desktop, "org.gnome.Nautilus"), and
 * its Icon key names the icon, which is often not the id itself (ede-calc uses
 * accessories-calculator). Looked up in the XDG data directories; results are cached.
 */
static std::string desktop_entry_icon(const std::string &app_id) {
	static std::map<std::string, std::string> cache;

	std::map<std::string, std::string>::iterator it = cache.find(app_id);
	if(it != cache.end()) return it->second;

	std::string dirs;
	const char *home = getenv("XDG_DATA_HOME");
	if(home && *home)
		dirs = home;
	else if(getenv("HOME"))
		dirs = std::string(getenv("HOME")) + "/.local/share";

	const char *sys = getenv("XDG_DATA_DIRS");
	dirs += ":";
	dirs += (sys && *sys) ? sys : "/usr/local/share:/usr/share";

	std::string icon;
	size_t start = 0;
	while(icon.empty() && start <= dirs.size()) {
		size_t end = dirs.find(':', start);
		if(end == std::string::npos) end = dirs.size();

		std::string dir = dirs.substr(start, end - start);
		start = end + 1;
		if(dir.empty()) continue;

		std::string path = dir + "/applications/" + app_id + ".desktop";
		if(access(path.c_str(), R_OK) != 0) continue;

		DesktopFile df;
		char buf[256];
		if(df.load(path.c_str()) && df.icon(buf, sizeof(buf)) && buf[0])
			icon = buf;
	}

	cache[app_id] = icon;
	return icon;
}

/* the image of an icon name from the theme, or NULL when the theme has no such icon */
static Fl_Shared_Image *theme_icon(const std::string &name) {
	if(name.empty() || IconLoader::get_path(name.c_str(), ICON_SIZE_TINY).empty())
		return NULL;
	return IconLoader::get(name.c_str(), ICON_SIZE_TINY);
}

/* Wayland toplevels have a title and an application id; the icon comes from the icon theme */
void TaskButton::update_from_toplevel(const char *title, const char *app_id) {
	copy_label(title && *title ? title : app_id);
	tooltip(label());

	if(!IconLoader::inited() || !app_id || !*app_id)
		return;

	/* try the id as given, then in lower case ("org.gnome.Nautilus", "XTerm" -> "xterm") */
	std::string name(app_id), lower(app_id);
	for(size_t i = 0; i < lower.size(); i++)
		lower[i] = (char)tolower((unsigned char)lower[i]);

	/*
	 * First the Icon of the application's desktop entry, then the id itself as an icon name.
	 * get() would give the fallback icon for unknown names; keep the default window icon then.
	 */
	Fl_Shared_Image *img = theme_icon(desktop_entry_icon(name));
	if(!img && lower != name) img = theme_icon(desktop_entry_icon(lower));
	if(!img) img = theme_icon(name);
	if(!img) img = theme_icon(lower);

	if(img) {
		clear_image();
		image((Fl_Image*)img);
	}
}
