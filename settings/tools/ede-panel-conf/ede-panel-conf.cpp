// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * ede-panel-conf: which applets the panel shows and in which order, how many virtual desktops
 * there are, the edge of the panel, its width and how it hides. The settings are saved in the EDE database and the running panel is told to
 * read them again.
 */

#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <algorithm>
#include <cstdlib>
#include <dlfcn.h>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Browser.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Spinner.H>
#include <FL/Fl_Color_Chooser.H>
#include <FL/Fl_Choice.H>
#include <FL/fl_draw.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Hor_Value_Slider.H>
#include <FL/Fl_Tabs.H>

#include <edelib/CompositorSession.h>
#include <edelib/Db.h>
#include <edelib/Ede.h>
#include <edelib/ForeignCallback.h>
#include <edelib/MessageBox.h>
#include <edelib/Resource.h>
#include <edelib/SingleInstance.h>
#include <edelib/ToolBar.h>
#include <edelib/Window.h>
#include <edelib/WindowUtils.h>

#include "Applet.h"        /* of the panel SDK: the side each applet goes to */
#include "PanelApplets.h"

EDELIB_NS_USING_AS(Window, AppWindow)
EDELIB_NS_USING(alert)
EDELIB_NS_USING(button_icon)
EDELIB_NS_USING(compositor_session)
EDELIB_NS_USING(compositor_setting_set)
EDELIB_NS_USING(foreign_callback_call)
EDELIB_NS_USING(window_center_on_screen)

/* the panel's: ede-panel/Panel.h */
#define PANEL_CONFIG_CHANGED "ede-panel-config"

/* the names people read; an applet not listed here is shown by its file name */
static const struct {
	const char *name;
	const char *title;
} titles[] = {
	{"start_menu",       N_("Start menu")},
	{"quick_launch",     N_("Quick launch")},
	{"pager",            N_("Virtual desktops")},
	{"taskbar",          N_("Window list")},
	{"clock",            N_("Clock and calendar")},
	{"keyboard_layout",  N_("Keyboard layout")},
	{"weather",          N_("Weather")},
	{"clipboard",        N_("Clipboard history")},
	{"network",          N_("Network")},
	{"bluetooth",        N_("Bluetooth")},
	{"volume",           N_("Volume")},
	{"brightness",       N_("Screen brightness")},
	{"removable_media",  N_("Removable devices")},
	{"updates",          N_("Software updates")},
	{"battery_monitor",  N_("Battery")},
	{"cpu_monitor",      N_("Processor use")},
	{"mem_monitor",      N_("Memory use")},
	{"system_tray",      N_("System tray")},
};

static std::string title_of(const std::string &name) {
	for(const auto &t : titles)
		if(name == t.name)
			return _(t.title);
	return name;
}

/*
 * Fl_Check_Browser ticks a line wherever it is clicked. Here the line is also picked to move
 * it, so only its box ticks.
 */
class AppletList : public Fl_Check_Browser {
public:
	using Fl_Check_Browser::Fl_Check_Browser;

	/* picks a line without touching its tick (selecting a line of this browser toggles it) */
	void pick(int line) {
		int tick = checked(line);
		select_only(item_at(line));
		checked(line, tick);
		redraw();
	}

	int handle(int e) override {
		int X, Y, W, H;
		bbox(X, Y, W, H);
		if(e == FL_PUSH && Fl::event_inside(X, Y, W, H) && Fl::event_x() > X + textsize() + 6) {
			if(void *item = Fl_Browser_::find_item(Fl::event_y())) {
				take_focus();
				for(int n = 1; n <= nitems(); n++)
					if(item_at(n) == item)
						pick(n);
			}
			return 1;
		}
		return Fl_Check_Browser::handle(e);
	}

protected:
	/* mark the picked line: the base class never does */
	int item_selected(void *item) const override { return item == selection(); }
};

static AppWindow *win;
static AppletList *lists[2]; /* left, right */
static Fl_Choice *position, *desktops;
static int desktops_in_force; /* what the compositor has, to send only a change */
static Fl_Hor_Value_Slider *width;
static Fl_Check_Button *autohide, *hider, *dropdown;
static Fl_Spinner *hidden_size;
static Fl_Button *hidden_color;
static uchar hidden_rgb[3];

static PanelApplets applets;
static std::vector<Applet> installed;

/* Every applet in PREFIX/share/ede/panel-applets; its own information says the side. */
static std::vector<Applet> find_applets(void) {
	std::vector<Applet> found;
	const std::string dir = edelib::Resource::find_data("panel-applets");
	if(dir.empty())
		return found;

	std::error_code ec;
	for(const auto &entry : std::filesystem::directory_iterator(dir, ec)) {
		if(entry.path().extension() != ".so")
			continue;
		void *lib = dlopen(entry.path().c_str(), RTLD_LAZY);
		if(!lib)
			continue;
		auto get_info = (applet_get_info_t)dlsym(lib, "ede_panel_applet_get_info");
		auto destroy_info = (applet_destroy_info_t)dlsym(lib, "ede_panel_applet_destroy_info");
		if(get_info && destroy_info) {
			AppletInfo *info = get_info();
			found.push_back({entry.path().stem().string(),
			                 (info->options & EDE_PANEL_APPLET_OPTION_ALIGN_RIGHT) != 0, false,
			                 (info->options & EDE_PANEL_APPLET_OPTION_RESIZABLE_H) != 0});
			destroy_info(info);
		}
		dlclose(lib);
	}

	std::sort(found.begin(), found.end(),
	          [](const Applet &a, const Applet &b) { return a.name < b.name; });
	return found;
}

static std::vector<Applet> &side(int i) {
	return i ? applets.right : applets.left;
}

/* what the panel says it is not showing now; empty without a panel */
static std::vector<std::string> hidden_applets(void) {
	std::vector<std::string> names;
	if(const char *dir = std::getenv("XDG_RUNTIME_DIR")) {
		std::ifstream in(std::string(dir) + "/ede-panel-hidden");
		for(std::string name; std::getline(in, name);)
			names.push_back(name);
	}
	return names;
}

static void fill_list(int i, int selected) {
	AppletList *l = lists[i];
	l->clear();
	const std::vector<std::string> hidden = hidden_applets();
	for(const Applet &a : side(i)) {
		std::string title = title_of(a.name);
		if(std::find(hidden.begin(), hidden.end(), a.name) != hidden.end()) {
			title += " ";
			title += _("(hidden)");
		}
		l->add(title.c_str(), a.shown);
	}
	if(selected > 0)
		l->pick(selected);
}

/* the browser holds the ticks; bring them to the model before using it */
static void read_ticks(void) {
	for(int i = 0; i < 2; i++)
		for(int n = 0; n < (int)side(i).size(); n++)
			side(i)[n].shown = lists[i]->checked(n + 1) != 0;
}

static void move(int i, int step) {
	int at = lists[i]->value() - 1; /* -1: none */
	if(at < 0)
		return;
	read_ticks();
	int to = move_target(side(i), at, step, hidden_applets());
	if(to == at)
		return;
	move_applet(side(i), at, to);
	fill_list(i, to + 1);
}

static void earlier_cb(Fl_Widget *, void *i) { move((int)(fl_intptr_t)i, -1); }
static void later_cb(Fl_Widget *, void *i)   { move((int)(fl_intptr_t)i, +1); }

static void show_hidden_color(void) {
	hidden_color->color(fl_rgb_color(hidden_rgb[0], hidden_rgb[1], hidden_rgb[2]));
	hidden_color->redraw();
}

static void hidden_color_cb(Fl_Widget *, void *) {
	if(fl_color_chooser(_("Choose color"), hidden_rgb[0], hidden_rgb[1], hidden_rgb[2]))
		show_hidden_color();
}

static void autohide_cb(Fl_Widget *, void *) {
	/* a panel that hides by itself needs no button to fold it */
	if(autohide->value()) {
		hider->deactivate();
		hidden_size->activate();
		hidden_color->activate();
	} else {
		hider->activate();
		hidden_size->deactivate();
		hidden_color->deactivate();
	}
}

/* shows the settings in force, or (defaults) those of the package */
static void load(bool defaults) {
	edelib::Db db;
	bool ok = defaults ? db.open(edelib::Db::package_path(), "") : db.open_default();
	if(!ok)
		alert(_("The settings could not be read"));

	applets = arrange_applets(db.get("panel.applets", ""), installed);
	fill_list(0, 0);
	fill_list(1, 0);

	long n = db.get_long("workspace.count", 4);
	desktops->value(n < 1 || n > 4 ? 3 : (int)n - 1);
	if(!defaults)
		desktops_in_force = desktops->value();

	position->value(db.get_long("panel.position", 1) == 0 ? 0 : 1);
	long w = db.get_long("panel.width", 100);
	width->value(w < 10 ? 10 : w > 100 ? 100 : w);
	autohide->value(db.get_long("panel.autohide", 0) != 0);
	hidden_size->value(std::clamp(db.get_long("panel.hidden_size", 4), 1L, 20L));
	unsigned int r = 0, g = 0, b = 128;
	const std::string color = db.get("panel.hidden_color", "#000080");
	if(color.size() == 7)
		sscanf(color.c_str(), "#%2x%2x%2x", &r, &g, &b);
	hidden_rgb[0] = (uchar)r;
	hidden_rgb[1] = (uchar)g;
	hidden_rgb[2] = (uchar)b;
	show_hidden_color();
	hider->value(db.get_long("panel.hider", 1) != 0);
	dropdown->value(db.get_long("panel.dropdown", 0) != 0);
	autohide_cb(nullptr, nullptr);
}

static bool apply(void) {
	read_ticks();

	edelib::Db package, db;
	if(!db.open_default(true)) {
		alert(_("The settings could not be saved"));
		return false;
	}
	package.open(edelib::Db::package_path(), "");

	/* what equals the package's value is not kept: a later change of it then applies */
	auto save = [&package, &db](const char *key, const std::string &value) {
		std::optional<std::string> def = package.get(key);
		if(def && *def == value)
			return db.unset(key) || db.get(key, "") == value;
		return db.set(key, value);
	};

	bool ok = save("panel.applets", join_applets(applets));
	ok = save("panel.position", std::to_string(position->value())) && ok;
	ok = save("panel.width", std::to_string((int)width->value())) && ok;
	ok = save("panel.autohide", autohide->value() ? "1" : "0") && ok;
	ok = save("panel.hidden_size", std::to_string((int)hidden_size->value())) && ok;
	char hex[8];
	snprintf(hex, sizeof(hex), "#%02x%02x%02x", hidden_rgb[0], hidden_rgb[1], hidden_rgb[2]);
	ok = save("panel.hidden_color", hex) && ok;
	ok = save("panel.hider", hider->value() ? "1" : "0") && ok;
	ok = save("panel.dropdown", dropdown->value() ? "1" : "0") && ok;
	if(!ok) {
		alert(_("The settings could not be saved"));
		return false;
	}

	/* the compositor owns the desktops: saved and sent to it; the pager follows by itself */
	if(desktops->active() && desktops->value() != desktops_in_force) {
		if(!compositor_setting_set("workspace.count", std::to_string(desktops->value() + 1))) {
			alert(_("The number of virtual desktops could not be changed"));
			return false;
		}
		desktops_in_force = desktops->value();
	}

	foreign_callback_call(PANEL_CONFIG_CHANGED);
	return true;
}

static void apply_cb(Fl_Widget *, void *)    { apply(); }
static void defaults_cb(Fl_Widget *, void *) { load(true); }
static void cancel_cb(Fl_Widget *, void *)   { win->hide(); }

static void ok_cb(Fl_Widget *, void *) {
	if(apply())
		win->hide();
}

static void applet_side(int i, int X, const char *label) {
	Fl_Box *title = new Fl_Box(X, 45, 225, 20, label);
	title->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);

	lists[i] = new AppletList(X, 68, 225, 230);
	/* the text of a line keeps its colour when picked: the mark must stay light */
	lists[i]->selection_color(fl_color_average(FL_SELECTION_COLOR, FL_BACKGROUND2_COLOR, 0.3f));

	Fl_Button *earlier = new Fl_Button(X, 304, 110, 28, _("Move up"));
	earlier->callback(earlier_cb, (void *)(fl_intptr_t)i);
	Fl_Button *later = new Fl_Button(X + 115, 304, 110, 28, _("Move down"));
	later->callback(later_cb, (void *)(fl_intptr_t)i);
}

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-panel-conf");

	if(!edelib::single_instance("ede-panel-conf", argc, argv))
		return 0;

	installed = find_applets();

	win = new AppWindow(500, 490, _("Panel"));
	win->begin();
		Fl_Tabs *tabs = new Fl_Tabs(5, 5, 490, 435);
		tabs->begin();
			Fl_Group *shown = new Fl_Group(10, 35, 480, 400, _("Applets"));
				applet_side(0, 20, _("Left side"));
				applet_side(1, 255, _("Right side"));
				Fl_Box *note = new Fl_Box(20, 336, 460, 30,
				                          _("Ticked applets are shown. The top of each list is leftmost."));
				note->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_WRAP);
				dropdown = new Fl_Check_Button(20, 370, 460, 25,
				                               _("Only three applets beside the clock, the rest in a drop-down"));
				dropdown->tooltip(_("The clock and the keyboard layout always stay in the panel."));
				desktops = new Fl_Choice(180, 402, 70, 28, _("Virtual desktops:"));
				desktops->add("1|2|3|4");
				desktops->tooltip(_("With one desktop the panel shows no switcher."));
				if(!compositor_session()) {
					desktops->deactivate();
					desktops->tooltip(_("Only with the EDE compositor."));
				}
			shown->end();

			Fl_Group *look = new Fl_Group(10, 35, 480, 400, _("Position"));
				position = new Fl_Choice(150, 55, 160, 28, _("Screen edge:"));
				position->add(_("Top"));
				position->add(_("Bottom"));
				width = new Fl_Hor_Value_Slider(20, 120, 460, 25, _("Width (% of the screen)"));
				width->align(FL_ALIGN_TOP_LEFT);
				width->range(10, 100);
				width->step(5);
				Fl_Box *narrow = new Fl_Box(20, 150, 460, 40,
				                            _("A narrower panel is centred and windows can cover its edge of the screen."));
				narrow->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_WRAP);
				autohide = new Fl_Check_Button(20, 205, 460, 25, _("Hide the panel automatically"));
				autohide->callback(autohide_cb);
				hidden_size = new Fl_Spinner(300, 235, 70, 28, _("Pixels left on the screen:"));
				hidden_size->range(1, 20);
				hidden_size->step(1);
				hidden_color = new Fl_Button(300, 270, 70, 28, _("Color of that line:"));
				hidden_color->align(FL_ALIGN_LEFT);
				hidden_color->callback(hidden_color_cb);
				hider = new Fl_Check_Button(20, 310, 460, 25, _("Button to fold the panel by hand"));
			look->end();
		tabs->end();

		Fl_Button *defaults = new Fl_Button(10, 450, 110, 30, _("Defaults"));
		defaults->callback(defaults_cb);
		Fl_Button *ok = new Fl_Button(195, 450, 95, 30, _("&OK"));
		button_icon(ok, "dialog-ok");
		ok->callback(ok_cb);
		Fl_Button *cancel = new Fl_Button(295, 450, 95, 30, _("&Cancel"));
		button_icon(cancel, "dialog-cancel");
		cancel->callback(cancel_cb);
		Fl_Button *apply_button = new Fl_Button(395, 450, 95, 30, _("&Apply"));
		button_icon(apply_button, "dialog-ok-apply");
		apply_button->callback(apply_cb);
	win->end();
	win->callback(cancel_cb);

	load(false);
	window_center_on_screen(win);
	win->show(argc, argv);
	return Fl::run();
}
