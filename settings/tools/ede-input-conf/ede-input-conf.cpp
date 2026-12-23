// SPDX-FileCopyrightText: 2026 EDE Authors
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * ede-input-conf, mouse, touchpad and cursor of the EDE compositor
 * Part of Equinox Desktop Environment (EDE).
 * Copyright (c) 2026 EDE Authors.
 *
 * This program is licensed under the terms of the
 * GNU General Public License version 2 or later.
 * See COPYING for details.
 */

/*
 * What labwc-tweaks did for labwc: the settings go to the configuration database
 * (pointer.*, touchpad.*, cursor.*) and to the running compositor at once
 * (edelib::compositor_setting_set). Without the EDE compositor there is nothing to configure.
 */

#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <set>
#include <string>
#include <vector>

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Hor_Value_Slider.H>
#include <FL/Fl_Tabs.H>

#include <edelib/Handle.h>
#include <edelib/CompositorSession.h>
#include <edelib/Ede.h>
#include <edelib/MessageBox.h>
#include <edelib/SingleInstance.h>
#include <edelib/Window.h>
#include <edelib/WindowUtils.h>

EDELIB_NS_USING_AS(Window, AppWindow)
EDELIB_NS_USING(alert)
EDELIB_NS_USING(compositor_session)
EDELIB_NS_USING(compositor_setting)
EDELIB_NS_USING(compositor_setting_set)
EDELIB_NS_USING(cursor_theme_default)
EDELIB_NS_USING(window_center_on_screen)

/* what each device kind offers; the touchpad adds tap and typing pause */
struct DeviceTab {
	const char *prefix;  /* "pointer." or "touchpad." */
	Fl_Check_Button *natural, *left_handed, *flat, *tap, *typing_pause;
	Fl_Hor_Value_Slider *speed;
};

/* Fl_Choice opens its list over the field; this one always below it, as in ede-appearance */
class DownChoice : public Fl_Choice {
public:
	DownChoice(int X, int Y, int W, int H, const char *l) : Fl_Choice(X, Y, W, H, l) { }

	int handle(int e) override {
		bool open = (e == FL_PUSH && Fl::event_button() == FL_LEFT_MOUSE) ||
		            (e == FL_KEYBOARD && Fl::event_key() == ' ');
		if(!open || !menu() || !menu()->text) return Fl_Choice::handle(e);

		const Fl_Menu_Item *m = menu()->pulldown(x(), y(), w(), h(), 0, this);
		if(m && !m->submenu()) {
			int old = value();
			value(m);
			if(value() != old) do_callback();
		}
		return 1;
	}
};

static AppWindow *win;
static DeviceTab mouse = {"pointer.", 0, 0, 0, 0, 0, 0};
static DeviceTab touchpad = {"touchpad.", 0, 0, 0, 0, 0, 0};
static DownChoice *theme_choice, *size_choice;
static std::vector<std::string> themes;

/* the theme of the system, and the one saved; "" in the database follows the system */
static std::string system_theme, saved_theme;

static std::string chosen_theme(void) {
	int sel = theme_choice->value();
	std::string name = sel >= 0 && sel < (int)themes.size() ? themes[sel] : "";
	/* the system's theme stays unpinned, unless it was saved by name */
	return name == system_theme && saved_theme != name ? "" : name;
}

/* the sizes of the chosen theme; a size it does not have stays listed, not changed unasked */
static void fill_sizes(int size) {
	std::set<int> sizes = edelib::cursor_theme_sizes(chosen_theme());
	if(sizes.empty()) sizes = { 24, 30, 36, 48, 72, 96 };
	sizes.insert(size);

	size_choice->clear();
	int i = 0, selected = 0;
	for(int s : sizes) {
		size_choice->add(std::to_string(s).c_str());
		if(s == size) selected = i;
		i++;
	}
	size_choice->value(selected);
}

static int chosen_size(void) {
	const Fl_Menu_Item *m = size_choice->mvalue();
	return m ? atoi(m->label()) : 24;
}

static void theme_cb(Fl_Widget *, void *) {
	fill_sizes(chosen_size());
}

static bool flag(const std::string &key, bool fallback) {
	std::string v = compositor_setting(key, fallback ? "1" : "0");
	return v == "1";
}

/* names of the cursor themes: the directories that have a cursors/ folder in the icon paths */
static std::vector<std::string> find_cursor_themes(void) {
	std::set<std::string> names;
	std::vector<std::string> dirs;
	const char *home = getenv("HOME");
	const char *dh = getenv("XDG_DATA_HOME");
	if(dh && *dh) dirs.push_back(std::string(dh) + "/icons");
	else if(home) dirs.push_back(std::string(home) + "/.local/share/icons");
	if(home) dirs.push_back(std::string(home) + "/.icons");

	const char *xdd = getenv("XDG_DATA_DIRS");
	std::string data = (xdd && *xdd) ? xdd : "/usr/local/share:/usr/share";
	size_t pos = 0;
	while(pos <= data.size()) {
		size_t colon = data.find(':', pos);
		if(colon == std::string::npos) colon = data.size();
		if(colon > pos) dirs.push_back(data.substr(pos, colon - pos) + "/icons");
		pos = colon + 1;
	}

	for(const std::string &d : dirs) {
		edelib::DirHandle dir(opendir(d.c_str()));
		if(!dir) continue;
		while(struct dirent *e = readdir(dir.get())) {
			if(e->d_name[0] == '.') continue;
			std::string cursors = d + "/" + e->d_name + "/cursors";
			if(edelib::DirHandle(opendir(cursors.c_str())))
				names.insert(e->d_name);
		}
	}
	return std::vector<std::string>(names.begin(), names.end());
}

static void make_device_tab(DeviceTab &t, bool is_touchpad, const char *label) {
	Fl_Group *g = new Fl_Group(10, 55, 340, 190, label);
	g->begin();
		int y = 65;
		t.natural = new Fl_Check_Button(20, y, 320, 25, _("Natural scrolling"));
		t.natural->tooltip(_("Content follows the fingers, as on a phone"));
		t.natural->value(flag(std::string(t.prefix) + "natural_scroll", false));
		y += 30;
		t.left_handed = new Fl_Check_Button(20, y, 320, 25, _("Left-handed (swap the buttons)"));
		t.left_handed->value(flag(std::string(t.prefix) + "left_handed", false));
		y += 30;
		t.flat = new Fl_Check_Button(20, y, 320, 25, _("Constant speed (no acceleration)"));
		t.flat->value(compositor_setting(std::string(t.prefix) + "accel_profile", "adaptive") == "flat");
		y += 30;
		if(is_touchpad) {
			t.tap = new Fl_Check_Button(20, y, 320, 25, _("Tap to click"));
			t.tap->value(flag("touchpad.tap", true));
			y += 30;
			t.typing_pause = new Fl_Check_Button(20, y, 320, 25, _("Disable while typing"));
			t.typing_pause->value(flag("touchpad.disable_while_typing", true));
			y += 30;
		}
		t.speed = new Fl_Hor_Value_Slider(20, y + 15, 320, 25, _("Pointer speed"));
		t.speed->align(FL_ALIGN_TOP_LEFT);
		t.speed->range(-1.0, 1.0);
		t.speed->step(0.05);
		t.speed->value(atof(compositor_setting(std::string(t.prefix) + "accel_speed", "0").c_str()));
	g->end();
}

static bool save_device(const DeviceTab &t, bool is_touchpad) {
	std::string p = t.prefix;
	bool ok = compositor_setting_set(p + "natural_scroll", t.natural->value() ? "1" : "0");
	ok = compositor_setting_set(p + "left_handed", t.left_handed->value() ? "1" : "0") && ok;
	ok = compositor_setting_set(p + "accel_profile", t.flat->value() ? "flat" : "adaptive") && ok;
	char speed[32];
	snprintf(speed, sizeof(speed), "%.2f", t.speed->value());
	ok = compositor_setting_set(p + "accel_speed", speed) && ok;
	if(is_touchpad) {
		ok = compositor_setting_set("touchpad.tap", t.tap->value() ? "1" : "0") && ok;
		ok = compositor_setting_set("touchpad.disable_while_typing", t.typing_pause->value() ? "1" : "0") && ok;
	}
	return ok;
}

static void apply_cb(Fl_Widget *, void *) {
	bool ok = save_device(mouse, false);
	ok = save_device(touchpad, true) && ok;

	ok = compositor_setting_set("cursor.theme", chosen_theme()) && ok;
	ok = compositor_setting_set("cursor.size", std::to_string(chosen_size())) && ok;

	if(!ok)
		alert(_("Some settings could not be applied"));
}

static void ok_cb(Fl_Widget *, void *) {
	apply_cb(NULL, NULL);
	win->hide();
}

static void cancel_cb(Fl_Widget *, void *) {
	win->hide();
}

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-input-conf");

	if(!edelib::single_instance("ede-input-conf", argc, argv))
		return 0;

	if(!compositor_session()) {
		alert(_("The mouse and touchpad settings need the EDE compositor. Under another compositor, use its own tool."));
		return 1;
	}

	themes = find_cursor_themes();

	win = new AppWindow(360, 330, _("Mouse and touchpad"));
	win->begin();
		Fl_Tabs *tabs = new Fl_Tabs(5, 5, 350, 275);
		tabs->begin();
			make_device_tab(mouse, false, _("Mouse"));
			make_device_tab(touchpad, true, _("Touchpad"));

			Fl_Group *cg = new Fl_Group(10, 55, 340, 190, _("Cursor"));
			cg->begin();
				theme_choice = new DownChoice(20, 85, 320, 25, _("Theme"));
				theme_choice->align(FL_ALIGN_TOP_LEFT);
				/* the field shows the theme in use, by its name */
				system_theme = cursor_theme_default();
				saved_theme = compositor_setting("cursor.theme", "");
				int selected = -1, fallback = -1;
				for(size_t i = 0; i < themes.size(); i++) {
					/* '/' in a name would start a submenu */
					std::string item = themes[i];
					for(char &c : item) if(c == '/') c = '_';
					theme_choice->add(item.c_str());
					if(themes[i] == saved_theme) selected = (int)i;
					if(themes[i] == system_theme) fallback = (int)i;
				}
				theme_choice->value(selected >= 0 ? selected : fallback);

				theme_choice->callback(theme_cb);

				size_choice = new DownChoice(20, 140, 80, 25, _("Size (pixels)"));
				size_choice->align(FL_ALIGN_TOP_LEFT);
				fill_sizes(atoi(compositor_setting("cursor.size", "24").c_str()));
				Fl_Box *note = new Fl_Box(20, 180, 320, 50, _("Programs that draw their own pointer use a new theme or size when started again."));
				note->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_WRAP);
			cg->end();
		tabs->end();

		Fl_Button *ok = new Fl_Button(80, 295, 85, 25, _("&OK"));
		ok->callback(ok_cb);
		Fl_Button *cancel = new Fl_Button(175, 295, 85, 25, _("&Cancel"));
		cancel->callback(cancel_cb);
		Fl_Button *apply = new Fl_Button(270, 295, 85, 25, _("&Apply"));
		apply->callback(apply_cb);
	win->end();
	win->callback(cancel_cb);

	window_center_on_screen(win);
	win->show(argc, argv);
	return Fl::run();
}
