/*
 *
 * Window class
 * Copyright (c) 2005-2009 edelib authors
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this library. If not, see <http://www.gnu.org/licenses/>.
 */


#ifdef HAVE_CONFIG_H
#include <vector>

#include <config.h>
#endif

#include <stdlib.h>
#include <string.h>
#include <string>

#include <FL/Fl.H>
#include <FL/Fl_Tooltip.H>
#include <FL/Fl_Shared_Image.H>
#include <FL/platform.H>

#include <edelib/Window.h>
#include <edelib/WindowUtils.h>
#include <edelib/MessageBox.h>
#include <edelib/Rounded.h>
#include <edelib/IconLoader.h>
#include <edelib/IconTheme.h>
#include <edelib/Debug.h>
#include <edelib/Db.h>
#include <stdio.h>
#include <edelib/ForeignCallback.h>

#define DEFAULT_FONT_SIZE  12

extern int FL_NORMAL_SIZE;

namespace edelib {

static std::string seen_theme;

static bool icon_theme_load_once(const char* theme) {
	if(seen_theme == theme)
		return false;

	seen_theme = theme;
	E_DEBUG(E_STRLOC ": loading '%s' theme\n", theme);

	if(IconLoader::inited())
		IconLoader::reload(theme);
	else
		IconLoader::init(theme);
	return true;
}

static bool read_color(const std::string &v, unsigned char &r, unsigned char &g, unsigned char &b) {
	unsigned int ur, ug, ub;
	if(v.size() != 7 || v[0] != '#' || v.find_first_not_of("0123456789abcdefABCDEF", 1) != std::string::npos ||
	   sscanf(v.c_str() + 1, "%2x%2x%2x", &ur, &ug, &ub) != 3)
		return false;

	r = (unsigned char)ur;
	g = (unsigned char)ug;
	b = (unsigned char)ub;
	return true;
}

/* applies the theme.* keys of the database; returns true if the window must be redrawn */
static bool apply_theme(Window *win, const Db &db) {
	unsigned char r, g, b;
	bool changed = false;

	if(read_color(db.get("theme.background", ""), r, g, b)) {
		Fl::background(r, g, b);
		changed = true;
	}
	if(read_color(db.get("theme.background2", ""), r, g, b)) {
		Fl::background2(r, g, b);
		changed = true;
	}
	if(read_color(db.get("theme.foreground", ""), r, g, b)) {
		Fl::foreground(r, g, b);
		changed = true;
	}

	const std::string scheme = db.get("theme.scheme", "");
	if(!scheme.empty()) {
		/* reloading is not needed because Fl::scheme() will do that for us */
		Fl::scheme(scheme.c_str());
		changed = true;
	}

	const std::string rounded = db.get("theme.rounded", "");
	if(!rounded.empty()) {
		/* after Fl::scheme(), which sets the boxes it then takes over */
		rounded_corners(rounded == "1");
		changed = true;
	}

	/*
	 * The layouts are made for DEFAULT_FONT_SIZE, so a larger font would not fit in them:
	 * the whole interface is scaled instead (text, widgets and windows alike), which also
	 * reaches windows that are already open.
	 */
	const long sz = db.get_long("theme.font_size", 0);
	if(sz >= 8 && sz <= 24) {
		FL_NORMAL_SIZE = DEFAULT_FONT_SIZE;
		float factor = (float)sz / DEFAULT_FONT_SIZE;
		for(int i = 0; i < Fl::screen_count(); i++) {
			if(Fl::screen_scale(i) != factor)
				Fl::screen_scale(i, factor);
		}
		changed = true;
	}

	const std::string icons = db.get("theme.icons", "");
	if(!icons.empty() && (win->component() & WIN_INIT_ICON_THEME))
		changed |= icon_theme_load_once(icons.c_str());

	return changed;
}

void Window::reload_settings(void) {
	Db db;
	if(db.open_default() && apply_theme(this, db)) redraw();
}

/*
 * The windows that exist. A foreign callback can be registered only once per function, so there
 * is one for all of them. Never freed: a static window may be destroyed after it would be.
 */
static std::vector<Window*> &windows(void) {
	static std::vector<Window*> *list = new std::vector<Window*>;
	return *list;
}

/* a settings tool changed the theme.* keys and called foreign_callback_call("ede-settings") */
static void settings_changed_cb(Fl_Window *, void *) {
	for(Window *w : windows())
		w->reload_settings();
}

Window::Window(int X, int Y, int W, int H, const char* l, int c) : Fl_Double_Window(X, Y, W, H, l),
	sbuffer(false), loaded_components(0)
{
	init(c);
}

Window::Window(int W, int H, const char* l, int c) : Fl_Double_Window(W, H, l),
	sbuffer(false), loaded_components(0)
{
	init(c);
}

Window::~Window() {
	std::erase(windows(), this);
	if(windows().empty())
		foreign_callback_remove(settings_changed_cb);

	/*
	 * The icon loader is not shut down: it belongs to the whole program, and other windows
	 * (and the program itself) go on using its icons after a dialog is destroyed.
	 */
	hide();
}

void Window::init(int c) {
	loaded_components = c;

	if(c & WIN_INIT_IMAGES)
		fl_register_images();

	fl_open_display();

	if(c & WIN_INIT_ICON_THEME)
		icon_theme_load_once(IconTheme::default_theme_name());

	/* setup icons for dialogs */
	MessageBox::set_themed_icons(MSGBOX_ICON_INFO,
								 MSGBOX_ICON_ERROR,
								 MSGBOX_ICON_QUESTION,
								 MSGBOX_ICON_QUESTION,
								 MSGBOX_ICON_PASSWORD);

	reload_settings();
	windows().push_back(this);
	foreign_callback_add(this, "ede-settings", settings_changed_cb);
}

void Window::show(void) {
	image(Fl::scheme_bg_);

	if(Fl::scheme_bg_) {
		labeltype(FL_NORMAL_LABEL);
		align(FL_ALIGN_CENTER | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
	} else {
		labeltype(FL_NO_LABEL);
	}

	Fl_Tooltip::exit(this);
	Fl_Double_Window::show();
}

/*
 * window_center_on_screen() was moved here from WindowUtils.cpp, where it was
 * derived from FLTK (Copyright 1998-2006 by Bill Spitzak and others).
 */
void window_center_on_screen(Fl_Window *win) {
	int X, Y, W, H;
	Fl::screen_xywh(X, Y, W, H);
	win->position(X + W/2 - win->w()/2, Y + H/2 - win->h()/2);
}

}
