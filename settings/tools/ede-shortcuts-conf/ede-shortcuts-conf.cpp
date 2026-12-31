// SPDX-FileCopyrightText: 2026 EDE Authors
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * ede-shortcuts-conf, keyboard shortcuts of the EDE compositor
 * Part of Equinox Desktop Environment (EDE).
 * Copyright (c) 2026 EDE Authors.
 *
 * This program is licensed under the terms of the
 * GNU General Public License version 2 or later.
 * See COPYING for details.
 */

/*
 * What labwc-tweaks and the keybinds of rc.xml were under labwc: the bindings of the
 * compositor, from the configuration database (package defaults plus the user's changes).
 * Add or change one with the form, remove one with Remove; each change reaches the running
 * compositor at once (edelib::compositor_binding_set / compositor_binding_remove), which
 * refuses what it does not understand. The keys cannot be captured by pressing them: the
 * compositor would run the binding it already has.
 */

#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <string.h>
#include <string>
#include <vector>

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Hold_Browser.H>
#include <FL/Fl_Input.H>

#include <edelib/CompositorSession.h>
#include <edelib/Db.h>
#include <edelib/Ede.h>
#include <edelib/MessageBox.h>
#include <edelib/SingleInstance.h>
#include <edelib/Window.h>
#include <edelib/WindowUtils.h>

EDELIB_NS_USING_AS(Window, AppWindow)
EDELIB_NS_USING(Db)
EDELIB_NS_USING(alert)
EDELIB_NS_USING(compositor_session)
EDELIB_NS_USING(compositor_binding_set)
EDELIB_NS_USING(compositor_binding_remove)
EDELIB_NS_USING(window_center_on_screen)

/* action names of the compositor (its IPC `bind` command) with the text shown for each */
struct ActionInfo {
	const char *name;
	const char *label;
	bool has_arg;
};

static const ActionInfo actions[] = {
	{"exec",              N_("Run a program"),                true},
	{"layer-menu",        N_("Open a panel menu"),            true},
	{"close-window",      N_("Close the window"),             false},
	{"maximize-window",   N_("Maximize or restore the window"), false},
	{"minimize-window",   N_("Minimize the window"),          false},
	{"restore-window",    N_("Bring back the last minimized window"), false},
	{"cycle-window",      N_("Switch to the next window"),    false},
	{"workspace",         N_("Go to workspace (number)"),     true},
	{"next-workspace",    N_("Go to the next workspace"),     false},
	{"prev-workspace",    N_("Go to the previous workspace"), false},
	{"move-to-workspace", N_("Move the window to workspace (number)"), true},
	{"switch-vt",         N_("Switch to console (number)"),   true},
	{"exit",              N_("End the session"),              false},
	{"move-window",       N_("Move the window (mouse button)"),   false},
	{"resize-window",     N_("Resize the window (mouse button)"), false},
};
static const int n_actions = sizeof(actions) / sizeof(actions[0]);

static AppWindow *win;
static Fl_Hold_Browser *list;
static Fl_Input *combo_input, *arg_input;
static Fl_Choice *action_choice;
static std::vector<Db::Binding> bindings;

static const char *label_of(const std::string &action) {
	for(int i = 0; i < n_actions; i++)
		if(action == actions[i].name) return _(actions[i].label);
	return action.c_str();
}

static void fill_list(void) {
	bindings.clear();
	Db db;
	if(db.open_default(false))
		bindings = db.bindings();

	list->clear();
	for(const Db::Binding &b : bindings) {
		std::string row = b.combo + "\t" + label_of(b.action);
		if(!b.arg.empty()) row += ": " + b.arg;
		list->add(row.c_str());
	}
}

static int action_index(const std::string &name) {
	for(int i = 0; i < n_actions; i++)
		if(name == actions[i].name) return i;
	return 0;
}

static void select_cb(Fl_Widget *, void *) {
	int sel = list->value();
	if(sel < 1 || sel > (int)bindings.size()) return;

	const Db::Binding &b = bindings[sel - 1];
	combo_input->value(b.combo.c_str());
	action_choice->value(action_index(b.action));
	arg_input->value(b.arg.c_str());
}

static void save_cb(Fl_Widget *, void *) {
	std::string combo = combo_input->value();
	const ActionInfo &a = actions[action_choice->value()];
	std::string arg = a.has_arg ? arg_input->value() : "";

	if(combo.empty() || (a.has_arg && arg.empty())) {
		alert(_("Write the key combination and, for this action, its argument"));
		return;
	}

	if(!compositor_binding_set(combo, a.name, arg)) {
		alert(_("The shortcut was not accepted. Use modifiers (Ctrl, Alt, Shift, Super) and a key name joined by +, such as Ctrl+Alt+T"));
		return;
	}
	fill_list();
}

static void remove_cb(Fl_Widget *, void *) {
	int sel = list->value();
	if(sel < 1 || sel > (int)bindings.size()) return;

	if(!compositor_binding_remove(bindings[sel - 1].combo))
		alert(_("The shortcut could not be removed"));
	fill_list();
}

static void close_cb(Fl_Widget *, void *) {
	win->hide();
}

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-shortcuts-conf");

	if(!edelib::single_instance("ede-shortcuts-conf", argc, argv))
		return 0;

	if(!compositor_session()) {
		alert(_("The shortcuts need the EDE compositor. Under another compositor, use its own tool."));
		return 1;
	}

	win = new AppWindow(520, 420, _("Keyboard shortcuts"));
	win->begin();
		list = new Fl_Hold_Browser(10, 10, 500, 250);
		static int widths[] = {170, 0};
		list->column_widths(widths);
		list->column_char('\t');
		list->callback(select_cb);

		combo_input = new Fl_Input(100, 270, 410, 25, _("Keys:"));
		combo_input->tooltip(_("For example Ctrl+Alt+T, Super+L, Alt+F4 or Alt+Button1"));

		action_choice = new Fl_Choice(100, 300, 410, 25, _("Action:"));
		for(int i = 0; i < n_actions; i++)
			action_choice->add(_(actions[i].label));
		action_choice->value(0);

		arg_input = new Fl_Input(100, 330, 410, 25, _("Argument:"));
		arg_input->tooltip(_("The program to run, or the number"));

		Fl_Button *save = new Fl_Button(10, 380, 130, 25, _("&Add or change"));
		save->callback(save_cb);
		Fl_Button *remove = new Fl_Button(150, 380, 100, 25, _("&Remove"));
		remove->callback(remove_cb);
		Fl_Button *close = new Fl_Button(420, 380, 90, 25, _("&Close"));
		close->callback(close_cb);
		win->resizable(list);
	win->end();
	win->callback(close_cb);

	fill_list();
	/* fixed like the other settings windows: the compositor centres those, and cascades the
	   ones that can be resized */
	win->size_range(win->w(), win->h(), win->w(), win->h());
	window_center_on_screen(win);
	win->show(argc, argv);
	return Fl::run();
}
