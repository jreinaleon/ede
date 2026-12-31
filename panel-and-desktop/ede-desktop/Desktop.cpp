// SPDX-FileCopyrightText: 2006-2013 Sanel Zukan
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 *
 * Copyright (C) 2006-2013 Sanel Zukan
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

#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <cstdlib>
#include <fstream>
#include <set>
#include <vector>
#include <filesystem>
#include <string_view>
#include <sys/types.h>
#include <dirent.h>
#include <limits.h>
#include <stdlib.h>

#include <errno.h>
#include <sys/inotify.h>
#include <unistd.h>
#include <stdio.h>
#include <FL/fl_accessibility.H>
#include <FL/Fl.H>
#include <FL/Fl_Multiline_Input.H>
#include <algorithm>
#include <FL/fl_draw.H>
#include <FL/platform.H>
#include <edelib/MimeType.h>
#include <edelib/Handle.h>
#include <edelib/Debug.h>
#include <edelib/Resource.h>
#include <edelib/WindowUtils.h>
#include <edelib/ForeignCallback.h>
#include <FL/Fl_Menu_Button.H>
#include <FL/Fl_Multi_Label.H>
#include <FL/Fl_Shared_Image.H>
#include <edelib/Nls.h>
#include <edelib/StrUtil.h>
#include <edelib/Util.h>
#include <edelib/Run.h>
#include <edelib/MessageBox.h>
#include <edelib/IconLoader.h>
#include <edelib/FontFind.h>

#include "Desktop.h"
#include "Trash.h"
#include "DesktopIcon.h"
#include "Wallpaper.h"
#include "Utils.h"
#include "IconDialog.h"

using std::string;
EDELIB_NS_USING(DesktopFile)
EDELIB_NS_USING(IconLoader)
EDELIB_NS_USING(foreign_callback_add)
EDELIB_NS_USING(dir_home)
EDELIB_NS_USING(build_filename)
EDELIB_NS_USING(run_async)
EDELIB_NS_USING(input)
EDELIB_NS_USING(alert)
EDELIB_NS_USING(font_find)
EDELIB_NS_USING(DESK_FILE_TYPE_UNKNOWN)
EDELIB_NS_USING(ICON_SIZE_TINY)

#define DOT_OR_DOTDOT(base) (base[0] == '.' && (base[1] == '\0' || (base[1] == '.' && base[2] == '\0')))
/*
 * Only icons are selectable. Tested by type, not against a list: while a context menu is
 * open, edelib adds a hidden menu button to the desktop to anchor it, and the dialogs are
 * not modal, so the desktop keeps running with that child.
 */
#define NOT_SELECTABLE(widget) (dynamic_cast<DesktopIcon*>(widget) == NULL)

#define SELECTION_SINGLE (Fl::event_button() == 1)
#define SELECTION_MULTI  (Fl::event_button() == 1 && (Fl::event_key(FL_Shift_L) || Fl::event_key(FL_Shift_R)))

#undef MIN
#define MIN(x,y)  ((x) < (y) ? (x) : (y))
#undef MAX
#define MAX(x,y)  ((x) > (y) ? (x) : (y))

/* where the user's database keeps the position of an icon: icons.pos.NAME.x and .y */
static std::string icon_pos_key(const char *name, char axis) {
	return std::string("icons.pos.") + name + '.' + axis;
}

static void background_conf_cb(Fl_Widget*, void*);
static void icons_conf_cb(Fl_Widget*, void*);
static void folder_create_cb(Fl_Widget*, void*);
static void launcher_create_cb(Fl_Widget*, void*);
static void arrange_icons_cb(Fl_Widget*, void*);
static void rename_pending_cb(void*);

struct SelectionOverlay {
	int x, y, w, h;
	bool show;
	SelectionOverlay() : x(0), y(0), w(0), h(0), show(false) { }
};

/* label storage for the desktop menu (the menu keeps a pointer to it) */
static Fl_Multi_Label desktop_menu_ml[5];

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

static Fl_Menu_Item desktop_menu[] = {
	{N_("Create &launcher..."), 0, launcher_create_cb},
	{N_("Create &folder..."), 0, folder_create_cb, 0, FL_MENU_DIVIDER},
	{N_("A&rrange icons"), 0, arrange_icons_cb, 0, FL_MENU_DIVIDER},
	{N_("&Icons settings..."), 0, icons_conf_cb, 0},
	{N_("&Background..."), 0, background_conf_cb, 0},
	{0}
};

inline bool intersects(int x1, int y1, int w1, int h1, int x2, int y2, int w2, int h2) {
	return (MAX(x1, x2) <= MIN(w1, w2) && 
			MAX(y1, y2) <= MIN(h1, h2));
}

static void settings_changed_cb(Fl_Window *win, void *data) {
	Desktop *d = (Desktop*)win;
	d->read_config();
	d->update_special_icons();
	d->redraw();
}

static void area_changed_cb(Fl_Window *win, void *data) {
	Desktop *d = (Desktop*)win;
	d->read_panel_area();
	d->layout_icons();
	d->redraw();
}

/* other programs trash and empty too, so the trash icon is checked from time to time */
static void trash_poll_cb(void *d) {
	((Desktop*)d)->update_trash_image();
	Fl::repeat_timeout(2.0, trash_poll_cb, d);
}

/* the folder changed: wait for the changes to settle, and until no icon is in use */
static void folder_sync_cb(void *d) {
	Desktop *self = (Desktop*)d;
	if(self->busy_with_icons())
		Fl::repeat_timeout(1.0, folder_sync_cb, d);
	else
		self->sync_desktop_folder();
}

static void folder_changed_cb(FL_SOCKET fd, void *d) {
	alignas(struct inotify_event) char events[4096];
	while(read(fd, events, sizeof(events)) > 0)
		;
	Fl::remove_timeout(folder_sync_cb, d);
	Fl::add_timeout(0.3, folder_sync_cb, d);
}

/* the name under which the position of an icon is saved */
static std::string icon_pos_name(DesktopIcon *o) {
	if(o->get_icon_type() == DESKTOP_ICON_TYPE_HOME)  return "::home";
	if(o->get_icon_type() == DESKTOP_ICON_TYPE_TRASH) return "::trash";
	return get_basename(o->get_path());
}

static void background_conf_cb(Fl_Widget*, void*) {
	run_async("ede-launch ede-desktop-conf");
}

static void icons_conf_cb(Fl_Widget*, void*) {
	run_async("ede-launch ede-desktop-conf --icons");
}

static void launcher_create_cb(Fl_Widget*, void* d) {
	Desktop *self = (Desktop*)d;
	icon_dialog_icon_create(self);
}

static void arrange_icons_cb(Fl_Widget*, void *d) {
	E_RETURN_IF_FAIL(d != NULL);

	Desktop *self = (Desktop*)d;
	self->arrange_icons();
	self->redraw();
}

static void folder_create_cb(Fl_Widget*, void *d) {
	E_RETURN_IF_FAIL(d != NULL);

	const char *n = input(_("Create a new folder with the name"));
	if(!n) return;
	
	Desktop *self = (Desktop*)d;
	self->create_folder(n);
}

Desktop::Desktop() : EDE_DESKTOP_WINDOW(0, 0, 100, 100, EDE_DESKTOP_APP) {
	end();
	/* use nice darker blue color as default for background */
	color(fl_rgb_color(73, 64, 102));

	selbox.reset(new SelectionOverlay);
	rename_input = NULL;
	renaming = rename_pending = NULL;

	wallpaper = NULL;
	dmenu = NULL;
	
	selection_x = selection_y = 0;
	last_px = last_py = -1;

	moving = false;

	/*
	 * first update workarea _then_ read configuration, as it will have correct size for
	 * wallpaper which will prevent wallpaper load and scalle image twice
	 */
	update_workarea();
	read_config();
	/* watched before it is read, so that nothing falls in between */
	watch_desktop_folder();
	read_panel_area();
	read_desktop_folder(desktop_path());
	update_special_icons();
	layout_icons();
	Fl::add_timeout(2.0, trash_poll_cb, this);

	foreign_callback_add(this, EDE_DESKTOP_APP, settings_changed_cb);
	foreign_callback_add(this, "ede-desktop-area", area_changed_cb);

	/*
	 * The button only holds the context menu, opened with dmenu->menu()->popup();
	 * it must not be drawn (FLTK 1.4 draws a zero-height box and its arrow, the
	 * grey strip seen at the top left of the screen).
	 */
	dmenu = new Fl_Menu_Button(0, 0, 500, 0);
	dmenu->box(FL_NO_BOX);
	ede_translate_menu(desktop_menu);
	dmenu->menu(desktop_menu);
	fl_accessible_name(dmenu, _("Desktop menu"));
	fl_accessible_name(this, _("Desktop"));
	set_menu_icon(&desktop_menu[1], &desktop_menu_ml[1], IconLoader::get("folder", ICON_SIZE_TINY));
	desktop_menu[0].user_data(this);
	desktop_menu[1].user_data(this);
	desktop_menu[2].user_data(this);
	add(dmenu);
}

Desktop::~Desktop() {
	Fl::remove_timeout(folder_sync_cb, this);
	if(watch_fd >= 0) {
		Fl::remove_fd(watch_fd);
		close(watch_fd);
	}
	Fl::remove_timeout(trash_poll_cb, this);
	E_DEBUG("Desktop::~Desktop()\n");
}

const char *Desktop::desktop_path(void) {
	if(dpath.empty())
		dpath = build_filename(dir_home().c_str(), "Desktop");
	return dpath.c_str();
}

void Desktop::show(void) {
	if(shown()) {
		EDE_DESKTOP_WINDOW::show();
		return;
	}

	/*
	 * A background layer surface over the whole output. It ignores the panel's
	 * exclusive zone (-1) so its size is the screen size we already laid out for;
	 * the panel stays above it in the top layer. Without layer-shell in the
	 * compositor it is an ordinary window.
	 */
	fl_wl_layer_window(this, FL_WL_LAYER_BACKGROUND,
					   FL_WL_ANCHOR_TOP | FL_WL_ANCHOR_BOTTOM | FL_WL_ANCHOR_LEFT | FL_WL_ANCHOR_RIGHT,
					   -1, FL_WL_KEYBOARD_ON_DEMAND, "ede-desktop");
	EDE_DESKTOP_WINDOW::show();
}

/*
 * The desktop gets a new size when the screen resolution changes (configure event of
 * the layer surface). Icons keep their place instead of being
 * scaled like ordinary children, but are kept inside the new area; the wallpaper follows.
 */
void Desktop::resize(int X, int Y, int W, int H) {
	bool sized = (W != w() || H != h());

	Fl_Widget *r = resizable();
	resizable(NULL);
	EDE_DESKTOP_WINDOW::resize(X, Y, W, H);
	resizable(r);

	if(!sized) return;

	if(wallpaper && wallpaper->visible())
		wallpaper->resize(0, 0, W, H);

	layout_icons();
	redraw();
}

void Desktop::update_workarea(void) {
	int X, Y, W, H;

	Fl::screen_xywh(X, Y, W, H);

	E_DEBUG(E_STRLOC ": resizing to %i %i %i %i\n", X, Y, W, H);
	/* resize() also takes care of the wallpaper and the icons */
	resize(X, Y, W, H);
}

/* without it (no folder, no inotify watches left) the desktop shows what it found at start */
void Desktop::watch_desktop_folder(void) {
	watch_fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
	if(watch_fd >= 0 &&
	   inotify_add_watch(watch_fd, desktop_path(),
	                     IN_CREATE | IN_DELETE | IN_MOVED_FROM | IN_MOVED_TO | IN_CLOSE_WRITE) < 0) {
		close(watch_fd);
		watch_fd = -1;
	}

	if(watch_fd >= 0)
		Fl::add_fd(watch_fd, FL_READ, folder_changed_cb, this);
	else
		E_WARNING("Unable to watch '%s': %s\n", desktop_path(), strerror(errno));
}

bool Desktop::busy_with_icons(void) const {
	return moving || renaming || Fl::grab() || Fl::modal() || icon_dialog_open();
}

void Desktop::sync_desktop_folder(void) {
	std::error_code ec;
	std::vector<DesktopIcon*> gone;
	std::set<std::string> shown;

	for(int i = 0; i < children(); i++) {
		if(NOT_SELECTABLE(child(i))) continue;

		DesktopIcon *o = (DesktopIcon*)child(i);
		if(o->is_special()) continue;

		if(!std::filesystem::exists(std::filesystem::symlink_status(o->get_path(), ec)))
			gone.push_back(o);
		else
			shown.insert(std::filesystem::path(o->get_path()).filename().string());
	}

	for(DesktopIcon *o : gone)
		remove_icon(o, false);

	DesktopConfig pos;
	pos.open_default();

	for(const auto &entry : std::filesystem::directory_iterator(desktop_path(), ec)) {
		std::string name = entry.path().filename().string();
		if(shown.count(name)) continue;

		DesktopIcon *o = read_desktop_file(entry.path().c_str(), name.c_str(), &pos);
		if(o) add(o);
	}

	redraw();
}

void Desktop::read_config(void) {
	E_DEBUG(E_STRLOC ": Reading desktop config...\n");

	/* open again each time: the settings program changed the user's database */
	conf.reset(new DesktopConfig());
	if(!conf->open_default())
		E_WARNING(_("%s: Unable to read the configuration: %s\n"), E_STRLOC, conf->error().c_str());

	bool wp_use = conf->get_long("desktop.wallpaper_use", 0) != 0;

	/* the defaults are in the package database; the current color is the fallback of a missing one */
	color((Fl_Color)(unsigned long)conf->get_long("desktop.color", (long)color()));

	/* get wallpaper */
	if(wp_use) {
		std::string wp = conf->get("desktop.wallpaper", "");
		/* a bare name is one of the installed wallpapers */
		if(!wp.empty() && wp[0] != '/')
			wp = edelib::Resource::find_data(("wallpapers/" + wp).c_str(), edelib::RES_USER_FIRST, nullptr);
		if(!wp.empty()) {
			if(!wallpaper)
				wallpaper = new Wallpaper(0, 0, w(), h());

			wallpaper->load(wp.c_str(), (int)conf->get_long("desktop.wallpaper_mode", WALLPAPER_CENTER));

			/*
			 * wallpaper is another widget, but we add it to the bottom of the list
			 * to preserve stacking order
			 */
			if(find(*wallpaper) == children())
				insert(*wallpaper, 0);

			/* show it in case it got hidden before */
			wallpaper->show();
		}
	} else {
		if(wallpaper) wallpaper->hide();
	}

	if(!icon_opts) icon_opts.reset(new IconOptions);

#define ICON_CONF_GET(var) icon_opts->var = (int)conf->get_long("icons." #var, icon_opts->var)
	ICON_CONF_GET(label_background);
	ICON_CONF_GET(label_foreground);
	ICON_CONF_GET(label_maxwidth);
	ICON_CONF_GET(label_transparent);
	ICON_CONF_GET(label_visible);
	icon_opts->one_click_exec = conf->get_long("icons.one_click_exec", icon_opts->one_click_exec) != 0;

	/* the font as "face size" */
	std::string fontname = conf->get("icons.label_fontname", "");
	if(!fontname.empty()) {
		if(!font_find(fontname.c_str(), (Fl_Font&)icon_opts->label_font, icon_opts->label_fontsize))
			E_WARNING(_("%s: Unable to find '%s' font. Using default values...\n"), E_STRLOC, fontname.c_str());
	}

	icon_opts->sanitize_font();

	/*
	 * The icons keep the label font, size and box measured with the old options: measure
	 * them again, or a new font, size or label width shows only on icons created later.
	 */
	for(int i = 0; i < children(); i++) {
		if(NOT_SELECTABLE(child(i))) continue;
		((DesktopIcon*)child(i))->update_label_font_and_size();
	}

	/* doing this will redraw _all_ children, and they will in turn read modified 'icon_opts' */
	if(visible()) redraw();
}

void Desktop::read_desktop_folder(const char *dpath) {
	std::error_code ec;
	E_RETURN_IF_FAIL(dpath != NULL);
	std::string path;

	edelib::DirHandle dir(opendir(dpath));
	E_RETURN_IF_FAIL(dir != NULL);
	
	DesktopConfig pos;
	pos.open_default();

	dirent *d;
	while((d = readdir(dir.get())) != NULL) {
		if(DOT_OR_DOTDOT(d->d_name))
			continue;

		if(d->d_type > 0) {
			if(d->d_type != DT_REG && d->d_type != DT_LNK && d->d_type != DT_DIR)
				continue;

			path = dpath;
			path += '/';
			path += d->d_name;
		} else {
			/* 
			 * If we got here, it means d_type isn't set and we must do it via file_test() which could be much slower.
			 * By POSIX standard, only d_name must be set, but many modern *nixes set all dirent members correctly. Except Slackware ;)
			 */
			path = dpath;
			path += '/';
			path += d->d_name;

			if(!(std::filesystem::is_regular_file(path, ec) ||
			     std::filesystem::is_directory(path, ec)    ||
			     std::filesystem::is_symlink(path, ec)))
				continue;
		}

		DesktopIcon *o = read_desktop_file(path.c_str(), (const char*)d->d_name, &pos);
		if(o) add(o);
	}
}

DesktopIcon *Desktop::read_desktop_file(const char *path, const char *base, DesktopConfig *pos) {
	std::error_code ec;
	DesktopIcon *ret = NULL;

	/* hidden files and folders have no icon */
	if(base && base[0] == '.')
		return ret;
	
	if(std::filesystem::is_directory(path, ec)) {
		ret = new DesktopIcon(_("No Name"));
		ret->set_icon_type(DESKTOP_ICON_TYPE_FOLDER);
		/* hardcoded */
		ret->set_image("folder");

		/* copy label explicitly, as DesktopIcon() will only store a pointer */
		ret->copy_label(base);
	} else {
		/*
		 * try to load it as plain .desktop file by looking only at extension
		 */
		if(!std::string_view(path).ends_with(EDE_DESKTOP_DESKTOP_EXT)) {
			/* any other file, with the icon of its type; a broken link is not shown */
			if(!std::filesystem::is_regular_file(path, ec))
				return ret;

			edelib::MimeType mime;
			std::string icon = mime.set(path) ? mime.icon_name() : "";

			ret = new DesktopIcon(_("No Name"));
			ret->set_icon_type(DESKTOP_ICON_TYPE_FILE);
			ret->set_image(icon.empty() ? "text-x-generic" : icon.c_str());
			ret->copy_label(base);
		} else {

		DesktopFile df;
		char        buf[PATH_MAX];

		E_RETURN_VAL_IF_FAIL(df.load(path), ret);
		E_RETURN_VAL_IF_FAIL(df.type() != DESK_FILE_TYPE_UNKNOWN, ret);

		ret = new DesktopIcon(_("No Name"));
		ret->set_icon_type(DESKTOP_ICON_TYPE_NORMAL);

		if(df.name(buf, sizeof(buf))) ret->copy_label(buf);
		ret->set_image(df.icon(buf, sizeof(buf)) ? buf : NULL);
		if(df.comment(buf, sizeof(buf))) ret->set_tooltip(buf);
		}
	}

	/* try to put random icon position in the middle of the desktop, so it is easier to notice */
	int X = (rand() % (w() / 4)) + (w() / 4);
	int Y = (rand() % (h() / 4)) + (h() / 4);

	/* lookup icons locations if possible */
	if(base && pos && pos->is_open()) {
		X = (int)pos->get_long(icon_pos_key(base, 'x'), X);
		Y = (int)pos->get_long(icon_pos_key(base, 'y'), Y);
	}

	/* use loaded icon options */
	ret->set_options(icon_opts.get());

	/* a saved place is kept as it is; a new icon takes a free one */
	bool saved = base && pos && pos->is_open() && pos->get(icon_pos_key(base, 'x')).has_value();
	E_DEBUG("Setting icon '%s' (%i,%i)\n", base, X, Y);
	ret->wanted_x = X;
	ret->wanted_y = Y;
	if(saved) ret->position(X, uncovered_y(Y, ret->h()));
	else      place_free(ret, X, uncovered_y(Y, ret->h()));
	ret->set_path(path);
	return ret;
}


/*
 * Icons must not sit on top of each other. An icon occupies its box and the label below it
 * (half the box height more, the spacing arrange_icons() uses) and, sideways, a cell as wide as
 * the label can be. place_free() keeps the wanted spot if nothing else is there and otherwise
 * takes the free cell of the grid nearest to it, so a new icon or a dropped one never lands on another.
 */
bool Desktop::spot_taken(const DesktopIcon *self, int X, int Y, int W, int H) {
	for(int i = 0; i < children(); i++) {
		if(NOT_SELECTABLE(child(i))) continue;

		const DesktopIcon *o = (const DesktopIcon*)child(i);
		if(o == self || !o->visible()) continue;
		if(X < o->x() + o->w() && o->x() < X + W && Y < o->y() + o->h() + o->h() / 2 && o->y() < Y + H)
			return true;
	}
	return false;
}

void Desktop::read_panel_area(void) {
	int top = 0, bottom = 0;
	if(const char *dir = getenv("XDG_RUNTIME_DIR")) {
		std::ifstream in(std::string(dir) + "/ede-panel-area");
		if(!(in >> top >> bottom) || top < 0 || bottom < 0)
			top = bottom = 0;
	}
	area_top = top;
	area_bottom = bottom;
}

int Desktop::uncovered_y(int Y, int icon_h) const {
	/* the label below takes half the icon's height more */
	const int lowest = h() - area_bottom - icon_h - icon_h / 2;
	if(area_bottom > 0 && Y > lowest)
		Y = lowest;
	if(area_top > 0 && Y < area_top)
		Y = area_top + 10;
	return Y;
}

void Desktop::place_free(DesktopIcon *icon, int X, int Y) {
	const int W = icon->w();
	const int H = icon->h() + icon->h() / 2;

	if(!spot_taken(icon, X, Y, W, H)) {
		icon->position(X, Y);
		return;
	}

	int lw = icon_opts ? icon_opts->label_maxwidth : 75;
	int stepx = lw + (W / 2);
	int stepy = H;
	int x0 = (lw / 5) + 10;
	int y0 = 10 + area_top;
	int cols = (w() - x0) / stepx;
	int rows = (h() - area_bottom - y0) / stepy;

	long best = -1;
	int bx = X, by = Y;
	for(int c = 0; c < cols; c++) {
		for(int r = 0; r < rows; r++) {
			int cx = x0 + c * stepx, cy = y0 + r * stepy;
			long d = (long)(cx - X) * (cx - X) + (long)(cy - Y) * (cy - Y);
			if((best < 0 || d < best) && !spot_taken(icon, cx, cy, W, H)) {
				best = d;
				bx = cx;
				by = cy;
			}
		}
	}
	/* no free cell at all: the wanted spot is the least bad */
	icon->position(bx, by);
}

void Desktop::arrange_icons(void) {
	int lw = icon_opts ? icon_opts->label_maxwidth : 75;
	int X = (lw / 5) + 10;
	int Y = 10 + area_top;
	int H = h() - area_bottom;
	DesktopIcon *o;
	
	for(int i = 0; i < children(); i++) {
		if(NOT_SELECTABLE(child(i))) continue;
		
		o = (DesktopIcon*)child(i);
		o->position(X, Y);
		o->wanted_x = X;
		o->wanted_y = Y;
		Y += o->h() + (o->h() / 2);
		
		if(Y + (o->h() / 2) > H) {
			Y = 10 + area_top;
			X += lw + (o->w() / 2);
		}
	}
}

bool Desktop::remove_icon(DesktopIcon *di, bool real_delete) {
	bool ret = true;

	if(renaming == di) finish_rename(false);
	if(rename_pending == di) {
		Fl::remove_timeout(rename_pending_cb, this);
		rename_pending = NULL;
	}

	if(real_delete) {
		/* to the trash, a folder with all it holds */
		std::string error;
		if(!trash_put(di->get_path(), error)) {
			alert(_("Unable to move to the trash: %s"), error.c_str());
			return false;
		}
	}

	selectionbuf.remove(di);
	remove(di);
	Fl::delete_widget(di);
	update_trash_image();
	redraw();
	return ret;
}

void Desktop::delete_selection(void) {
	DesktopIconList doomed;
	for(DesktopIcon *o : selectionbuf)
		if(!o->is_special())
			doomed.push_back(o);
	if(doomed.empty()) return;

	if(!edelib::ask(doomed.size() == 1 ? _("Move this icon to the trash?") : _("Move the selected icons to the trash?")))
		return;

	for(DesktopIcon *o : doomed)
		remove_icon(o, true);
}

/*
 * A launcher (.desktop) keeps its file and gets a new Name (for the current language); a
 * folder is renamed on disk, and its saved position moves with it. Errors are shown here.
 */
bool Desktop::rename_icon(DesktopIcon *di, const char *name) {
	E_RETURN_VAL_IF_FAIL(name != NULL && *name, false);

	if(di->get_icon_type() == DESKTOP_ICON_TYPE_NORMAL) {
		DesktopFile df;
		if(!df.load(di->get_path())) {
			alert(_("Unable to read '%s'"), di->get_path());
			return false;
		}

		df.set_name(name);
		if(!df.save(di->get_path())) {
			alert(_("Unable to rename this icon. Please check if you have enough permissions to do so"));
			return false;
		}
	} else {
		if(strchr(name, '/') || strcmp(name, ".") == 0 || strcmp(name, "..") == 0) {
			alert(_("The name '%s' is not valid"), name);
			return false;
		}

		std::string to = desktop_path();
		to += '/';
		to += name;

		/* rename() would replace an empty folder or a file of that name */
		if(access(to.c_str(), F_OK) == 0) {
			alert(_("'%s' already exists on the desktop"), name);
			return false;
		}

		if(rename(di->get_path(), to.c_str()) != 0) {
			alert(_("Unable to rename '%s': %s"), di->label(), strerror(errno));
			return false;
		}

		di->set_path(to.c_str());
	}

	di->copy_label(name);
	di->update_label_font_and_size();
	redraw();

	/* positions are saved by file name: the folder keeps its place under the new one */
	save_icons_positions();
	return true;
}

void Desktop::edit_icon(DesktopIcon *di) { 
	icon_dialog_icon_edit(this, di);
}

bool Desktop::save_icons_positions(void) {
	DesktopConfig pos;
	DesktopIcon   *o;
	bool          ok = pos.open_default(true);

	for(int i = 0; i < children(); i++) {
		if(NOT_SELECTABLE(child(i))) continue;

		o = (DesktopIcon*)child(i);
		std::string name = icon_pos_name(o);
		/* where it was put, not where the panel has pushed it for now */
		const int x = o->wanted_x >= 0 ? o->wanted_x : o->x();
		const int y = o->wanted_y >= 0 ? o->wanted_y : o->y();
		ok = pos.set(icon_pos_key(name.c_str(), 'x'), std::to_string(x)) && ok;
		ok = pos.set(icon_pos_key(name.c_str(), 'y'), std::to_string(y)) && ok;
	}

	return ok;
}

bool Desktop::create_folder(const char *name) {
	std::error_code ec;
	std::string path = desktop_path();
	path += '/';
	path += name;

	if(!std::filesystem::create_directory(path, ec)) {
		alert(_("Unable to create directory '%s'! Please check if directory already exists or you have enough permissions to create it"), path.c_str());
		return false;
	}
	
	DesktopIcon *ic = read_desktop_file(path.c_str(), name);
	if(ic) {
		/* use mouse position so folder icon gets created where was clicked */
		ic->position(last_px, last_py);
		ic->wanted_x = last_px;
		ic->wanted_y = last_py;
		add(ic);
		redraw();
	}
	
	return true;
}

void Desktop::layout_icons(void) {
	std::vector<DesktopIcon*> icons;
	for(int i = 0; i < children(); i++) {
		if(NOT_SELECTABLE(child(i))) continue;
		icons.push_back((DesktopIcon*)child(i));
	}
	if(icons.empty()) return;

	DesktopConfig pos;
	pos.open_default();

	/* spot_taken() only looks at visible icons: each one shows up once it is placed */
	for(DesktopIcon *o : icons)
		o->clear_visible();

	for(DesktopIcon *o : icons) {
		std::string name = icon_pos_name(o);
		int X = (int)pos.get_long(icon_pos_key(name.c_str(), 'x'), o->wanted_x >= 0 ? o->wanted_x : o->x());
		int Y = (int)pos.get_long(icon_pos_key(name.c_str(), 'y'), o->wanted_y >= 0 ? o->wanted_y : o->y());
		o->fix_position(X, Y);
		place_free(o, o->x(), uncovered_y(o->y(), o->h()));
		o->set_visible();
	}
}

void Desktop::update_special_icons(void) {
	struct {
		int type;
		const char *key, *pos_name, *label, *image;
		std::string path;
	} special[] = {
		{DESKTOP_ICON_TYPE_HOME, "icons.show_home", "::home", _("Home"), "user-home", dir_home()},
		{DESKTOP_ICON_TYPE_TRASH, "icons.show_trash", "::trash", _("Trash"), "user-trash", trash_files_dir()},
	};

	DesktopConfig pos;
	pos.open_default();

	for(const auto &sp : special) {
		DesktopIcon *icon = NULL;
		for(int i = 0; i < children() && !icon; i++) {
			if(NOT_SELECTABLE(child(i))) continue;
			if(((DesktopIcon*)child(i))->get_icon_type() == sp.type)
				icon = (DesktopIcon*)child(i);
		}

		bool show = conf->get_long(sp.key, 1) != 0;
		if(icon && !show) {
			selectionbuf.remove(icon);
			remove(icon);
			Fl::delete_widget(icon);
		} else if(!icon && show) {
			icon = new DesktopIcon(sp.label);
			icon->set_icon_type(sp.type);
			icon->set_image(sp.image);
			icon->set_options(icon_opts.get());
			icon->set_path(sp.path.c_str());

			/* its old place may have been taken while it was hidden */
			place_free(icon, (int)pos.get_long(icon_pos_key(sp.pos_name, 'x'), 10),
			           (int)pos.get_long(icon_pos_key(sp.pos_name, 'y'), 10));
			add(icon);
		}
	}

	update_trash_image();
}

void Desktop::update_trash_image(void) {
	for(int i = 0; i < children(); i++) {
		if(NOT_SELECTABLE(child(i))) continue;

		DesktopIcon *o = (DesktopIcon*)child(i);
		if(o->get_icon_type() != DESKTOP_ICON_TYPE_TRASH) continue;

		bool full = trash_has_items();
		const Fl_Image *before = o->image();
		o->set_image(full ? "user-trash-full" : "user-trash");
		o->set_papers(full);
		if(o->image() != before) redraw();
	}
}

bool Desktop::drop_on_trash(int px, int py) {
	DesktopIcon *trash = NULL;
	for(int i = 0; i < children() && !trash; i++) {
		if(NOT_SELECTABLE(child(i))) continue;

		DesktopIcon *o = (DesktopIcon*)child(i);
		if(o->get_icon_type() == DESKTOP_ICON_TYPE_TRASH && !in_selection(o) &&
		   px >= o->x() && py >= o->y() && px < o->x() + o->w() && py < o->y() + o->h())
			trash = o;
	}
	if(!trash) return false;

	DesktopIconList dropped;
	dropped.swap(selectionbuf);

	std::string failed;
	DesktopConfig pos;
	pos.open_default();

	for(DesktopIcon *o : dropped) {
		std::string error;
		if(!o->is_special() && trash_put(o->get_path(), error)) {
			remove(o);
			Fl::delete_widget(o);
			continue;
		}
		if(!o->is_special())
			failed = error;

		/* what stays goes back to where it was */
		std::string name = icon_pos_name(o);
		int X = (int)pos.get_long(icon_pos_key(name.c_str(), 'x'), o->x());
		int Y = (int)pos.get_long(icon_pos_key(name.c_str(), 'y'), o->y());
		place_free(o, X, Y);
		o->do_unfocus();
	}

	update_trash_image();
	redraw();
	if(!failed.empty())
		alert(_("Unable to move to the trash: %s"), failed.c_str());
	return true;
}

void Desktop::unfocus_all(void) {
	DesktopIcon *o;
	for(int i = 0; i < children(); i++) {
		if(NOT_SELECTABLE(child(i))) continue;

		o = (DesktopIcon*)child(i);
		o->do_unfocus();
		o->fast_redraw();
	}
}

void Desktop::select(DesktopIcon *ic, bool do_redraw) { 
	E_ASSERT(ic != NULL);

	if(in_selection(ic)) return;
	selectionbuf.push_back(ic);

	if(!ic->is_focused()) {
		ic->do_focus();
		if(do_redraw) ic->fast_redraw();
	}
}

void Desktop::select_only(DesktopIcon *ic) { 
	E_ASSERT(ic != NULL);

	unfocus_all();
	selectionbuf.clear();
	selectionbuf.push_back(ic);

	ic->do_focus();
	ic->fast_redraw();
}

bool Desktop::in_selection(const DesktopIcon* ic) { 
	E_ASSERT(ic != NULL);

	if(selectionbuf.empty())
		return false;

	for(DesktopIconListIt it = selectionbuf.begin(), ite = selectionbuf.end(); it != ite; ++it) {
		if((*it) == ic)
			return true;
	}

	return false;
}

void Desktop::move_selection(int x, int y, bool apply) { 
	if(selectionbuf.empty()) return; 

	int prev_x, prev_y, tmp_x, tmp_y;
	DesktopIcon *ic;

	for(DesktopIconListIt it = selectionbuf.begin(), ite = selectionbuf.end(); it != ite; ++it) {
		ic = (*it);

		prev_x = ic->drag_icon_x();
		prev_y = ic->drag_icon_y();

		tmp_x = x - selection_x;
		tmp_y = y - selection_y;

		ic->drag(prev_x + tmp_x, prev_y + tmp_y, apply);
	}

	selection_x = x;
	selection_y = y;

	/*
	 * move the last moved icon on the top of the stack, so it be drawn the top most; also
	 * when called arrange_icons(), last moved icon will be placed last in the list
	 */
	ic = selectionbuf.back();
	insert(*ic, children());
	
	if(apply) {
		/* dropped on other icons: each one goes to the nearest free place */
		for(DesktopIcon *moved : selectionbuf) {
			place_free(moved, moved->x(), uncovered_y(moved->y(), moved->h()));
			moved->wanted_x = moved->x();
			moved->wanted_y = moved->y();
		}
		redraw();
		save_icons_positions();
	}
}

/*
 * Tries to figure out icon below mouse. It is alternative to Fl::belowmouse() since with this we hunt 
 * only icons, not other childs (wallpaper, menu), which can be returned by Fl::belowmouse() and bad 
 * things be hapened.
 */
DesktopIcon* Desktop::label_below_mouse(int px, int py) {
	int X, Y, W, H;
	for(int i = children() - 1; i >= 0; i--) {
		if(NOT_SELECTABLE(child(i))) continue;

		DesktopIcon *o = (DesktopIcon*)child(i);
		if(o->label_area(X, Y, W, H) && px >= X && py >= Y && px < X + W && py < Y + H)
			return o;
	}
	return NULL;
}

/* the click on the label of the selected icon turns into a rename unless a double click follows */
static void rename_pending_cb(void *d) {
	Desktop *self = (Desktop*)d;
	self->start_rename(NULL);
}

/*
 * The rename field: the label's font and width, wrapped over several lines like the label.
 * Enter applies instead of starting a new line; Escape is left to the desktop (cancel).
 */
class RenameInput : public Fl_Multiline_Input {
public:
	RenameInput(int X, int Y, int W, int H) : Fl_Multiline_Input(X, Y, W, H) {
		wrap(1);
		box(FL_NO_BOX);
	}

	/* transparent: the desktop draws what is below first (see Desktop::draw_rename_field()) */
	void draw(void) FL_OVERRIDE {
		if(box() == FL_NO_BOX) {
			/* without a box, Fl_Input_ would erase changed lines with color() */
			damage(FL_DAMAGE_ALL);
		}
		Fl_Multiline_Input::draw();

		/* dotted frame, as the label of a selected icon */
		fl_color(textcolor());
		fl_line_style(FL_DOT);
		fl_rect(x(), y(), w(), h());
		fl_line_style(0);
	}

	int handle(int event) FL_OVERRIDE {
		if(event == FL_KEYBOARD) {
			int k = Fl::event_key();
			if(k == FL_Enter || k == FL_KP_Enter) {
				do_callback();
				return 1;
			}
			if(k == FL_Escape) return 0;

			int ret = Fl_Multiline_Input::handle(event);
			fit_height();
			return ret;
		}
		return Fl_Multiline_Input::handle(event);
	}

	/* as tall as the text wrapped at the field width, so it grows while typing */
	void fit_height(void) {
		fl_font(textfont(), textsize());
		int tw = w() - Fl::box_dw(box()) - 6, th = 0;
		fl_measure(value() && *value() ? value() : "X", tw, th, FL_ALIGN_WRAP);
		int nh = std::max(th, fl_height()) + Fl::box_dh(box()) + 4;
		if(nh != h()) {
			size(w(), nh);
			/* a smaller field leaves its old area behind */
			if(window()) window()->redraw();
		}
	}
};

static void rename_input_cb(Fl_Widget*, void *d) {
	((Desktop*)d)->finish_rename(true);
}

void Desktop::start_rename(DesktopIcon *ic) {
	if(ic->is_special()) return;

	/* from the timeout: the icon clicked, if it is still the only one selected */
	if(!ic) {
		ic = rename_pending;
		rename_pending = NULL;
		if(!ic || selectionbuf.size() != 1 || selectionbuf.front() != ic) return;
	}

	finish_rename(true);

	int X, Y, W, H;
	if(!ic->label_area(X, Y, W, H)) {
		/* labels hidden: same as the menu entry */
		const char *n = input(_("New name:"), ic->label());
		if(n && *n && strcmp(n, ic->label()) != 0) {
			std::string name = n;
			rename_icon(ic, name.c_str());
		}
		return;
	}

	/*
	 * In place of the label (not drawn while renaming), as wide as it or a little wider for
	 * short names, and as tall as the name wrapped at that width (fit_height()).
	 */
	W = std::max(W, 90);
	H = ic->labelsize() + 8;
	X = ic->x() + ic->w() / 2 - W / 2;
	if(X < 0) X = 0;
	if(X + W > w()) X = w() - W;

	rename_input = new RenameInput(X, Y, W, H);
	rename_input->textfont(ic->labelfont());
	rename_input->textsize(ic->labelsize());

	/* the label's colors: transparent, or on the label background if labels have one */
	const IconOptions *op = ic->options();
	if(op) {
		rename_input->textcolor(op->label_foreground);
		rename_input->cursor_color(op->label_foreground);
		if(!op->label_transparent) {
			rename_input->box(FL_FLAT_BOX);
			rename_input->color(op->label_background);
		}
		rename_input->selection_color(FL_SELECTION_COLOR);
	}
	rename_input->value(ic->label());
	rename_input->insert_position(0, (int)strlen(ic->label()));
	((RenameInput*)rename_input)->fit_height();
	if(rename_input->y() + rename_input->h() > h())
		rename_input->resize(rename_input->x(), h() - rename_input->h(), rename_input->w(), rename_input->h());
	/* applied only on Enter (RenameInput) or a click elsewhere, not when it loses focus */
	rename_input->when(FL_WHEN_NEVER);
	rename_input->callback(rename_input_cb, this);
	add(rename_input);
	renaming = ic;

	redraw();
	Fl::focus(rename_input);
}

/* commit with Enter or a click elsewhere; Escape cancels */
void Desktop::finish_rename(bool commit) {
	Fl::remove_timeout(rename_pending_cb, this);
	rename_pending = NULL;
	if(!rename_input) return;

	std::string name = rename_input->value() ? rename_input->value() : "";
	/* a pasted line break would end up in the file name or the Name key */
	for(char &c : name) if(c == '\n' || c == '\r' || c == '\t') c = ' ';
	DesktopIcon *ic = renaming;

	remove(rename_input);
	/* may be called from the field's own callback */
	Fl::delete_widget(rename_input);
	rename_input = NULL;
	renaming = NULL;
	Fl::focus(this);
	redraw();

	if(commit && ic && !name.empty() && name != ic->label())
		rename_icon(ic, name.c_str());
}

/*
 * Redraw the rename field when it changes. It is transparent, so what is under it (the
 * background, the wallpaper, icons nearby) is drawn again first, or old text would stay.
 */
void Desktop::draw_rename_field(void) {
	int X = rename_input->x(), Y = rename_input->y(), W = rename_input->w(), H = rename_input->h();
	fl_push_clip(X, Y, W, H);

	fl_color(color());
	fl_rectf(X, Y, W, H);

	for(int i = 0; i < children(); i++) {
		Fl_Widget *o = child(i);
		if(o == rename_input || !o->visible()) continue;
		/* icons draw their label below their box: test that area too */
		int oh = o->h() + (NOT_SELECTABLE(o) ? 0 : 3 * o->labelsize() + 8);
		if(o->x() > X + W || o->y() > Y + H || o->x() + o->w() < X || o->y() + oh < Y) continue;
		o->damage(FL_DAMAGE_ALL);
		draw_child(*o);
	}

	rename_input->damage(FL_DAMAGE_ALL);
	draw_child(*rename_input);
	fl_pop_clip();
}

DesktopIcon* Desktop::below_mouse(int px, int py) {
	DesktopIcon *o;

	for(int i = 0; i < children(); i++) {
		if(NOT_SELECTABLE(child(i))) continue;
		
		o = (DesktopIcon*)child(i);
		if(o->x() < px && o->y() < py && px < (o->x() + o->h()) && py < (o->y() + o->h()))
			return o;
	}

	return NULL;
}

void Desktop::select_in_area(void) {
	if(!selbox->show) return;

	int ax = selbox->x;
	int ay = selbox->y;
	int aw = selbox->w;
	int ah = selbox->h;

	if(aw < 0) {
		ax += aw;
		aw = -aw;
	} else if(!aw)
		aw = 1;

	if(ah < 0) {
		ay += ah;
		ah = -ah;
	} else if(!ah)
		ah = 1;

	/*
	 * XXX: This function can fail since icon coordinates are absolute (event_x_root)
	 * but selbox use relative (event_root). It will work as expected if desktop is at x=0 y=0.
	 * This should be checked further.
	 */
	DesktopIcon* o;
	for(int i = 0; i < children(); i++) {
		if(NOT_SELECTABLE(child(i))) continue;
		o = (DesktopIcon*)child(i);
		
		if(intersects(ax, ay, ax+aw, ay+ah, o->x(), o->y(), o->w()+o->x(), o->h()+o->y())) {
			if(!o->is_focused()) {
				o->do_focus();
				/* updated from Desktop::draw() */
				o->damage(EDE_DESKTOP_DAMAGE_CHILD_LABEL);
			}
		} else {
			if(o->is_focused()) {
				o->do_unfocus();
				o->fast_redraw();
			}
		}
	} 
}

void Desktop::draw(void) {
	if(!damage()) return;
	
	if(damage() & (FL_DAMAGE_ALL | FL_DAMAGE_EXPOSE)) {
		/*
		 * If any overlay was previously visible during full redraw, it will not be cleared because of fast flip.
		 * This will assure that does not happened.
		 */
		fl_overlay_clear();
		EDE_DESKTOP_WINDOW::draw();
		//E_DEBUG(E_STRLOC ": REDRAW ALL\n");
	}

	/*
	 * The rename field changes as one types: draw it (a full redraw above already did).
	 * Only the icons were redrawn here before, so the field showed nothing until Enter.
	 */
	else if(rename_input && rename_input->damage())
		draw_rename_field();

	if(damage() & EDE_DESKTOP_DAMAGE_OVERLAY) {
		if(selbox->show)
			fl_overlay_rect(selbox->x, selbox->y, selbox->w, selbox->h);
		else
			fl_overlay_clear();

		/*
		 * now scan all icons and see if they needs redraw, and if do
		 * just update their label since it is indicator of selection
		 */
		for(int i = 0; i < children(); i++) {
			if(child(i)->damage() == EDE_DESKTOP_DAMAGE_CHILD_LABEL) {
				update_child(*child(i));
				child(i)->clear_damage();
				//E_DEBUG(E_STRLOC ": ICON REDRAW \n");
			}
		}
	}

	clear_damage();
}

/* moves the selection to an icon, with the focus on it so that a screen reader says it */
void Desktop::keyboard_select(DesktopIcon *ic, bool extend) {
	if(extend) {
		/* the last one selected is the one the arrows start from */
		selectionbuf.remove(ic);
		select(ic);
	} else {
		select_only(ic);
	}
	Fl::focus(ic);
}

/* the icon to go to from 'from' in the direction (dx, dy): the closest one, preferring the same row or column */
static DesktopIcon *icon_towards(Fl_Group *desk, const DesktopIcon *from, int dx, int dy) {
	DesktopIcon *best = NULL;
	int best_score = 0;
	for(int i = 0; i < desk->children(); i++) {
		DesktopIcon *o = dynamic_cast<DesktopIcon*>(desk->child(i));
		if(!o || o == from) continue;
		int along = (o->x() - from->x()) * dx + (o->y() - from->y()) * dy;
		int across = (o->x() - from->x()) * dy + (o->y() - from->y()) * dx;
		if(along <= 0) continue;
		int score = along + 2 * (across < 0 ? -across : across);
		if(!best || score < best_score) {
			best = o;
			best_score = score;
		}
	}
	return best;
}

/* the first or (last = true) the last icon, column by column from the left */
static DesktopIcon *end_icon(Fl_Group *desk, bool last) {
	DesktopIcon *best = NULL;
	for(int i = 0; i < desk->children(); i++) {
		DesktopIcon *o = dynamic_cast<DesktopIcon*>(desk->child(i));
		if(!o) continue;
		if(!best || (last ? (o->x() > best->x() || (o->x() == best->x() && o->y() > best->y()))
		                  : (o->x() < best->x() || (o->x() == best->x() && o->y() < best->y()))))
			best = o;
	}
	return best;
}

bool Desktop::handle_navigation(void) {
	int key = Fl::event_key();
	bool extend = Fl::event_state(FL_SHIFT) != 0;
	DesktopIcon *current = selectionbuf.empty() ? NULL : selectionbuf.back();

	if(key == FL_Left || key == FL_Right || key == FL_Up || key == FL_Down) {
		DesktopIcon *next = current
			? icon_towards(this, current, key == FL_Left ? -1 : key == FL_Right ? 1 : 0,
			               key == FL_Up ? -1 : key == FL_Down ? 1 : 0)
			: end_icon(this, false);
		if(next) keyboard_select(next, extend);
		return true;
	}
	if(key == FL_Home || key == FL_End) {
		DesktopIcon *next = end_icon(this, key == FL_End);
		if(next) keyboard_select(next, extend);
		return true;
	}
	if(key == FL_Enter || key == FL_KP_Enter) {
		for(DesktopIcon *o : selectionbuf)
			o->open_target();
		return true;
	}
	if(key == 'a' && Fl::event_state(FL_CTRL)) {
		for(int i = 0; i < children(); i++) {
			DesktopIcon *o = dynamic_cast<DesktopIcon*>(child(i));
			if(o) select(o);
		}
		return true;
	}
	if(key == FL_Escape && current) {
		unfocus_all();
		selectionbuf.clear();
		Fl::focus(this);
		return true;
	}
	if(key == FL_Menu || (key == FL_F + 10 && extend)) {
		if(current) {
			current->popup_menu(current->x() + current->w() / 2, current->y() + current->h() / 2);
		} else {
			last_px = w() / 2;
			last_py = h() / 2;
			damage(EDE_DESKTOP_DAMAGE_OVERLAY);
			const Fl_Menu_Item *item = dmenu->menu()->popup(last_px, last_py, 0, 0, dmenu);
			dmenu->picked(item);
		}
		return true;
	}
	return false;
}

int Desktop::handle(int event) {
	switch(event) {
		case FL_FOCUS:
		case FL_UNFOCUS:
			return 1;

		case FL_KEYBOARD:
		case FL_SHORTCUT:
			/* the field does not use Escape: it cancels the rename */
			if(rename_input && Fl::event_key() == FL_Escape) {
				finish_rename(false);
				return 1;
			}
			/* F2 renames the selected icon, as in Cinnamon */
			if(!rename_input && Fl::event_key() == FL_F + 2 && selectionbuf.size() == 1) {
				start_rename(selectionbuf.front());
				return 1;
			}
			/* once: the key may come again as a shortcut */
			if(event == FL_KEYBOARD && !rename_input && Fl::event_key() == FL_Delete) {
				delete_selection();
				return 1;
			}
			if(event == FL_KEYBOARD && !rename_input && handle_navigation())
				return 1;
			/* also keeps Escape away from the window callback, which would close the surface */
			return 1;

		case FL_PUSH: {
			/* clicks in the rename field are its own; anywhere else they commit it first */
			if(rename_input) {
				if(Fl::event_inside(rename_input))
					return EDE_DESKTOP_WINDOW::handle(event);
				finish_rename(true);
			}

			/* any click cancels a rename about to start (a double click opens instead) */
			bool was_pending = rename_pending != NULL;
			Fl::remove_timeout(rename_pending_cb, this);
			rename_pending = NULL;

			/*
			 * First check where we clicked. If we do it on desktop unfocus any possible focused childs, and handle
			 * specific clicks. Otherwise, do rest for childs.
			 */
			Fl_Widget* clicked = Fl::belowmouse();

			/* the label is drawn below the icon, outside its box: a click on it is on the icon */
			DesktopIcon *label_hit = NULL;
			if(NOT_SELECTABLE(clicked)) {
				label_hit = label_below_mouse(Fl::event_x(), Fl::event_y());
				if(label_hit) clicked = label_hit;
			}

			/*
			 * A single click on the label of the icon already selected alone renames it, after
			 * the double-click time, as in Cinnamon; not with "one click" opening.
			 */
			if(label_hit && Fl::event_button() == 1 && !Fl::event_clicks() && !was_pending &&
			   !(Fl::event_state() & (FL_SHIFT | FL_CTRL)) &&
			   selectionbuf.size() == 1 && selectionbuf.front() == label_hit &&
			   !(label_hit->options() && label_hit->options()->one_click_exec)) {
				rename_pending = label_hit;
				Fl::add_timeout(0.5, rename_pending_cb, this);
			}
			
			if(NOT_SELECTABLE(clicked)) {
				//E_DEBUG(E_STRLOC ": DESKTOP CLICK !!!\n");
				if(!selectionbuf.empty()) {
					/*
					 * Only focused are in selectionbuf, so this is fine to do; also will prevent 
					 * full redraw when is clicked on desktop
					 */
					unfocus_all();
					selectionbuf.clear();
				}

				/* track position so moving can be deduced */
				if(Fl::event_button() == 1) {
					selbox->x = Fl::event_x();
					selbox->y = Fl::event_y();
				} else if(Fl::event_button() == 3) {
					last_px = Fl::event_x();
					last_py = Fl::event_y();

					damage(EDE_DESKTOP_DAMAGE_OVERLAY);
					/*
					 * With the button, FLTK attaches the menu to the desktop surface; without it,
					 * to the window focused last, which is a dialog if one is open.
					 */
					const Fl_Menu_Item* item = dmenu->menu()->popup(Fl::event_x(), Fl::event_y(), 0, 0, dmenu);
					dmenu->picked(item);
				}

				return 1;
			}

			/* from here, all events are managed for icons */
			DesktopIcon* tmp_icon = (DesktopIcon*)clicked;

			/* do no use assertion on this, since fltk::belowmouse() can miss our icon */
			if(!tmp_icon) return 1;

			if(SELECTION_MULTI) {
				Fl::event_is_click(0);
				select(tmp_icon);
				return 1;
			} else if(SELECTION_SINGLE) {
				if(!in_selection(tmp_icon)) {
					select_only(tmp_icon);
				}
			} else if(Fl::event_button() == 3) {
				select_only(tmp_icon);
			}

			/* 
			 * Let child handle the rest.
			 * Also prevent click on other mouse buttons during move.
			 */
			if(!moving)
				tmp_icon->handle(FL_PUSH);

			//E_DEBUG(E_STRLOC ": FL_PUSH from desktop\n");
			selection_x = Fl::event_x_root();
			selection_y = Fl::event_y_root();
	
			return 1;
		 }

		case FL_DRAG:
			if(rename_input && Fl::pushed() == rename_input)
				return EDE_DESKTOP_WINDOW::handle(event);
			Fl::remove_timeout(rename_pending_cb, this);
			rename_pending = NULL;
			moving = true;
			if(!selectionbuf.empty()) {
				//E_DEBUG(E_STRLOC ": DRAG icon from desktop\n");
				move_selection(Fl::event_x_root(), Fl::event_y_root(), false);
			} else {
				//E_DEBUG(E_STRLOC ": DRAG from desktop\n");
				/*
				 * Moving is started with pushed button.
				 * From this point selection box is created and is rolled until release
				 */
				if(selbox->x != 0 || selbox->y != 0) {
					selbox->w = Fl::event_x() - selbox->x;
					selbox->h = Fl::event_y() - selbox->y;

					selbox->show = true;

					/* see if there some icons inside selection area */
					select_in_area();

					/* redraw selection box */
					damage(EDE_DESKTOP_DAMAGE_OVERLAY);
				}
			}

			return 1;

		case FL_RELEASE:
			if(rename_input && Fl::pushed() == rename_input)
				return EDE_DESKTOP_WINDOW::handle(event);
			//E_DEBUG(E_STRLOC ": RELEASE from desktop\n");
			//E_DEBUG(E_STRLOC ": clicks: %i\n", Fl::event_is_click());

			if(selbox->show) {
				selbox->x = selbox->y = selbox->w = selbox->h = 0;
				selbox->show = false;
				damage(EDE_DESKTOP_DAMAGE_OVERLAY);

				/*
				 * Now pickup those who are in is_focused() state.
				 *
				 * Possible flickers due overlay will be later removed when is called move_selection(), which 
				 * will in turn redraw icons again after position them.
				 */
				if(!selectionbuf.empty())
					selectionbuf.clear();

				DesktopIcon *o;
				for(int i = 0; i < children(); i++) {
					if(NOT_SELECTABLE(child(i))) continue;

					o = (DesktopIcon*)child(i);
					if(o->is_focused())
						select(o, false);
				}

				return 1;
			}

			if(!selectionbuf.empty() && moving && drop_on_trash(Fl::event_x(), Fl::event_y())) {
				moving = false;
				return 1;
			}

			if(!selectionbuf.empty() && moving)
				move_selection(Fl::event_x_root(), Fl::event_y_root(), true);

			/* 
			 * Do not send FL_RELEASE during move
			 * TODO: should be alowed FL_RELEASE to multiple icons? (aka. run command for all selected icons)?
			 */
			if(selectionbuf.size() == 1 && !moving)
				selectionbuf.front()->handle(FL_RELEASE);

			moving = false;
			return 1;

		case FL_DND_ENTER:
		case FL_DND_DRAG:
		case FL_DND_LEAVE:
			return 1;

		case FL_DND_RELEASE: {
			DesktopIcon* di = below_mouse(Fl::event_x(), Fl::event_y());
			if(di) return di->handle(event);
			return 1;
		}

		case FL_PASTE: {
			DesktopIcon* di = below_mouse(Fl::event_x(), Fl::event_y());
			if(di) return di->handle(event);
			return 1;
		}

		case FL_ENTER:
		case FL_LEAVE:
		case FL_MOVE:
			return EDE_DESKTOP_WINDOW::handle(event);

		default:
			break;
	}

	return 0;
}
