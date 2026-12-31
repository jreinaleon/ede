// SPDX-FileCopyrightText: 2009 EDE Authors
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 *
 * ede-keyboard-conf, a tool to configure keyboard
 * Part of Equinox Desktop Environment (EDE).
 * Copyright (c) 2009 EDE Authors.
 *
 * This program is licensed under terms of the 
 * GNU General Public License version 2 or newer.
 * See COPYING for details.
 */

/*
 * The keyboard layout belongs to the compositor. With the EDE compositor the chosen layout
 * is saved in the configuration database (keyboard.layout) and sent to the running compositor;
 * under labwc it is written to its environment file (XKB_DEFAULT_LAYOUT) and labwc is asked to
 * reconfigure. Either way it applies at once. Layouts are listed from the xkeyboard-config rules (evdev.lst).
 */

#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <edelib/Nls.h>
#include <string.h>
#include <fstream>
#include <string>
#include <vector>

#include <FL/Fl.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Hold_Browser.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Box.H>

#include <edelib/Ede.h>
#include <edelib/Window.h>
#include <edelib/WindowUtils.h>
#include <edelib/Debug.h>
#include <edelib/Db.h>
#include <edelib/MessageBox.h>
#include <edelib/ForeignCallback.h>
#include <edelib/LabwcSession.h>
#include <edelib/CompositorSession.h>
#include <edelib/SingleInstance.h>

#define PANEL_APPLET_ID  "ede-keyboard"
#define DEFAULT_LAYOUT   "us"

EDELIB_NS_USING_AS(Window, AppWindow)
EDELIB_NS_USING(alert)
EDELIB_NS_USING(session_keyboard_layout)
EDELIB_NS_USING(compositor_session)
EDELIB_NS_USING(compositor_setting_set)
EDELIB_NS_USING(labwc_environment_set)
EDELIB_NS_USING(labwc_environment_path)
EDELIB_NS_USING(labwc_reconfigure)
EDELIB_NS_USING(foreign_callback_call)
EDELIB_NS_USING(window_center_on_screen)

struct Layout {
	std::string name, desc;
};

static AppWindow       *win;
static Fl_Hold_Browser *layout_browser;
static Fl_Check_Button *show_flag;
static bool             dialog_canceled;

/* xkeyboard-config rules: the '! layout' section has "  name   Description" lines */
static const char *rules_files[] = {
	"/usr/share/X11/xkb/rules/evdev.lst",
	"/usr/local/share/X11/xkb/rules/evdev.lst",
	"/usr/share/X11/xkb/rules/base.lst",
	0
};

static std::vector<Layout> read_layouts(void) {
	std::vector<Layout> ret;

	for(int i = 0; rules_files[i]; i++) {
		std::ifstream in(rules_files[i]);
		if(!in) continue;

		std::string line;
		bool in_layouts = false;
		while(std::getline(in, line)) {
			if(line.compare(0, 1, "!") == 0) {
				in_layouts = (line.find("layout") != std::string::npos);
				continue;
			}
			if(!in_layouts) continue;

			size_t b = line.find_first_not_of(" \t");
			if(b == std::string::npos) continue;
			size_t e = line.find_first_of(" \t", b);
			if(e == std::string::npos) continue;
			size_t d = line.find_first_not_of(" \t", e);

			Layout l;
			l.name = line.substr(b, e - b);
			l.desc = (d == std::string::npos) ? l.name : line.substr(d);
			ret.push_back(l);
		}

		if(!ret.empty()) break;
	}

	return ret;
}

static void cancel_cb(Fl_Widget*, void*) {
	win->hide();
	dialog_canceled = true;
}

static void ok_cb(Fl_Widget*, void*) {
	win->hide();
	dialog_canceled = false;
}

static bool read_show_flag(void) {
	edelib::Db db;
	return !db.open_default() || db.get_long("panel.keyboard_flag", 1) != 0;
}

static void save_config(bool flag) {
	edelib::Db db;
	if(!db.open_default(true) || !db.set("panel.keyboard_flag", flag ? "1" : "0"))
		E_WARNING(_("%s: Unable to save the settings: %s\n"), E_STRLOC, db.error().c_str());
}

static void apply_layout(const std::string &layout, const std::string &previous) {
	if(layout != previous && compositor_session()) {
		/* a variant belongs to its layout: the new one starts without */
		if(!compositor_setting_set("keyboard.variant", "") || !compositor_setting_set("keyboard.layout", layout)) {
			alert(_("Unable to change the keyboard layout"));
			return;
		}
	} else if(layout != previous) {
		if(!labwc_environment_set("XKB_DEFAULT_LAYOUT", layout.c_str())) {
			alert(_("Unable to write %s"), labwc_environment_path().c_str());
			return;
		}
		/* labwc applies XKB_DEFAULT_* again when it reconfigures */
		if(!labwc_reconfigure())
			E_WARNING(_("%s: not running under labwc; the layout applies at the next login\n"), E_STRLOC);
	}

	/* the panel applet reads the flag setting again */
	foreign_callback_call(PANEL_APPLET_ID);
}

/* a double click on a layout chooses it, as OK does */
static void browser_cb(Fl_Widget *w, void *d) {
	if(Fl::event_clicks() > 0 && layout_browser->value())
		ok_cb(w, d);
}

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-keyboard-conf");

	/* labwc loads its environment file at startup: nothing to apply (kept for old scripts) */
	if(argc > 1 && strcmp(argv[1], "--apply") == 0)
		return 0;

	/* one dialog at a time: each click on the panel flag starts this program */
	if(!edelib::single_instance("ede-keyboard-conf", argc, argv))
		return 0;

	std::string current = session_keyboard_layout();
	if(current.empty()) current = DEFAULT_LAYOUT;

	std::vector<Layout> layouts = read_layouts();
	dialog_canceled = true;

	win = new AppWindow(340, 320, _("Keyboard configuration tool"));
	win->begin();
		Fl_Group *g = new Fl_Group(10, 25, 320, 250, _("Layout"));
		g->box(FL_ENGRAVED_BOX);
		g->align(FL_ALIGN_TOP_LEFT);
		g->begin();
			layout_browser = new Fl_Hold_Browser(20, 35, 300, 195);
			layout_browser->when(FL_WHEN_RELEASE_ALWAYS);
			layout_browser->callback(browser_cb);

			/* so things can be nicely aligned per column */
			static int cwidths[] = {100, 0};
			layout_browser->column_widths(cwidths);
			layout_browser->column_char('\t');

			for(size_t i = 0; i < layouts.size(); i++) {
				std::string row = layouts[i].name + "\t" + layouts[i].desc;
				layout_browser->add(row.c_str());
				/* Fl_Browser counts items from 1 */
				if(layouts[i].name == current)
					layout_browser->select((int)i + 1);
			}
			if(layout_browser->value())
				layout_browser->middleline(layout_browser->value());

			show_flag = new Fl_Check_Button(20, 240, 300, 25, _("Show country flag"));
			show_flag->tooltip(_("Display country flag in panel keyboard applet"));
			show_flag->down_box(FL_DOWN_BOX);
			show_flag->value(read_show_flag());
			g->resizable(layout_browser);
		g->end();
		win->resizable(g);

		Fl_Button *ok_button = new Fl_Button(145, 285, 90, 25, _("&OK"));
		ok_button->callback(ok_cb);

		Fl_Button *cancel_button = new Fl_Button(240, 285, 90, 25, _("&Cancel"));
		cancel_button->callback(cancel_cb);
	win->end();
	win->callback(cancel_cb);

	if(layouts.empty())
		alert(_("Unable to find the list of keyboard layouts (xkeyboard-config)"));

	/* fixed like the other settings windows: the compositor centres those, and cascades the
	   ones that can be resized */
	win->size_range(win->w(), win->h(), win->w(), win->h());
	window_center_on_screen(win);
	win->show(argc, argv);
	Fl::run();

	int sel = layout_browser->value();
	if(!dialog_canceled && sel > 0 && sel <= (int)layouts.size()) {
		const std::string &chosen = layouts[sel - 1].name;
		save_config(show_flag->value() != 0);
		apply_layout(chosen, current);
	}

	return 0;
}
