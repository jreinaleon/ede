// SPDX-FileCopyrightText: 2026 EDE Authors
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * ede-appearance, a tool to set the look of EDE programs
 * Part of Equinox Desktop Environment (EDE).
 * Copyright (c) 2026 EDE Authors.
 *
 * This program is licensed under terms of the
 * GNU General Public License version 2 or newer.
 * See COPYING for details.
 */

/*
 * The settings live in ede-settings.conf (the same XML file the session used to publish
 * through XSETTINGS). edelib::Window reads it when a window is created and again when the
 * "ede-settings" foreign callback is called, so saving here updates running programs.
 * Settings this tool does not know about are kept as they are.
 */

#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <filesystem>
#include <fstream>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <dirent.h>
#include <unistd.h>
#include <algorithm>
#include <list>
#include <set>
#include <string>
#include <vector>

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Scheme.H>
#include <FL/Fl_Spinner.H>
#include <FL/Fl_Color_Chooser.H>

#include <edelib/Ede.h>
#include <edelib/Window.h>
#include <edelib/WindowUtils.h>
#include <edelib/Resource.h>
#include <edelib/Util.h>
#include <edelib/Xml.h>
#include <edelib/IconTheme.h>
#include <edelib/MessageBox.h>
#include <edelib/ForeignCallback.h>
#include <edelib/CompositorSession.h>

#include "Theme.h"

#define SETTINGS_NAME     "ede-settings"
#define DEFAULT_FONT_SIZE 12   /* edelib's default, see Window.cpp */

EDELIB_NS_USING_AS(Window, AppWindow)
EDELIB_NS_USING(Resource)
EDELIB_NS_USING(alert)
EDELIB_NS_USING(compositor_session)
EDELIB_NS_USING(compositor_setting)
EDELIB_NS_USING(compositor_setting_set)
EDELIB_NS_USING(user_config_dir)
EDELIB_NS_USING(system_data_dirs)
EDELIB_NS_USING(user_data_dir)
EDELIB_NS_USING(foreign_callback_call)
EDELIB_NS_USING(window_center_on_screen)
EDELIB_NS_USING(xml_load_file)
EDELIB_NS_USING(xml_save_file)
EDELIB_NS_USING(IconTheme)

struct ColorSetting {
	const char *name;   /* setting name in ede-settings.conf */
	const char *label;
	unsigned char r, g, b;
	Fl_Button *button;
};

static ColorSetting colors[] = {
	{ "Fltk/Background",  N_("Background"),         220, 222, 227, 0 },
	{ "Fltk/Background2", N_("Text background"),    239, 239, 239, 0 },
	{ "Fltk/Foreground",  N_("Text"),               0,   0,   0,   0 },
};

#define NCOLORS (int)(sizeof(colors) / sizeof(colors[0]))

/* room above the groups for the theme choice */
#define TOP 35

/* the styles FLTK knows ("base" is the plain one, saved as "none" as it always was) */
static std::vector<std::string> schemes;

static void find_schemes(void) {
	const char **n = Fl_Scheme::names();
	for(int i = 0; n && n[i]; i++) schemes.push_back(n[i]);
	if(schemes.empty()) schemes.push_back("base");
}

static int scheme_index(const char *name) {
	if(strcasecmp(name, "none") == 0) name = "base";
	for(size_t i = 0; i < schemes.size(); i++)
		if(strcasecmp(schemes[i].c_str(), name) == 0) return (int)i;
	return 0;
}

/* the name of the choice entry as FLTK would show it: no '/' or '&' with a meaning */
static std::string menu_text(const std::string &s) {
	std::string r;
	for(char c : s) {
		if(c == '/' || c == '&' || c == '\\') r += '\\';
		r += c;
	}
	return r;
}

static AppWindow   *win;
/*
 * Fl_Choice opens its list with the selected entry over the field, so the further down the
 * selection is, the higher the list starts. This one always opens it below.
 */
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

static DownChoice  *scheme_choice, *icon_choice, *theme_choice;
static Fl_Spinner  *font_size;
static std::vector<std::string> icon_themes;
static std::vector<Theme> themes;
static pugi::xml_document doc;
static bool saved;

/* the icon themes installed in the XDG data directories (those with an index.theme) */
static void find_icon_themes(void) {
	std::list<std::string> dirs;
	system_data_dirs(dirs);
	dirs.push_front(user_data_dir());

	std::set<std::string> found;
	for(const std::string &d : dirs) {
		std::string icons = d + "/icons";
		DIR *dp = opendir(icons.c_str());
		if(!dp) continue;

		while(struct dirent *e = readdir(dp)) {
			if(e->d_name[0] == '.' || strcmp(e->d_name, "default") == 0) continue;

			std::string index = icons + "/" + e->d_name + "/index.theme";
			if(access(index.c_str(), R_OK) == 0)
				found.insert(e->d_name);
		}
		closedir(dp);
	}

	icon_themes.assign(found.begin(), found.end());
}

static pugi::xml_node find_setting(const char *name) {
	return doc.child("ede-settings").find_child_by_attribute("setting", "name", name);
}

/* sets an attribute, creating it when missing */
template <typename T>
static void set_attr(pugi::xml_node e, const char *attr, T value) {
	pugi::xml_attribute a = e.attribute(attr);
	if(!a) a = e.append_attribute(attr);
	a.set_value(value);
}

/* returns the element for 'name', creating it (with its type) when it is missing */
static pugi::xml_node setting(const char *name, const char *type) {
	pugi::xml_node e = find_setting(name);
	if(e) return e;

	pugi::xml_node root = doc.child("ede-settings");
	if(!root) root = doc.append_child("ede-settings");

	e = root.append_child("setting");
	e.append_attribute("name").set_value(name);
	e.append_attribute("type").set_value(type);
	return e;
}

static const char *string_setting(const char *name, const char *dfl) {
	pugi::xml_attribute a = find_setting(name).attribute("value");
	return a ? a.value() : dfl;
}

static void load_settings(void) {
	std::string file = Resource::find_config(SETTINGS_NAME);
	if(file.empty() || !xml_load_file(doc, file.c_str())) {
		doc.reset();
		doc.append_child("ede-settings");
	}

	for(int i = 0; i < NCOLORS; i++) {
		pugi::xml_node e = find_setting(colors[i].name);
		pugi::xml_attribute r = e.attribute("red"), g = e.attribute("green"), b = e.attribute("blue");
		if(r && g && b) {
			colors[i].r = (unsigned char)r.as_int();
			colors[i].g = (unsigned char)g.as_int();
			colors[i].b = (unsigned char)b.as_int();
		}
	}
}

static void show_color(ColorSetting &c) {
	c.button->color(fl_rgb_color(c.r, c.g, c.b));
	c.button->redraw();
}

static void sync_theme(void);

static void color_cb(Fl_Widget *, void *d) {
	ColorSetting *c = (ColorSetting*)d;
	uchar r = c->r, g = c->g, b = c->b;

	if(fl_color_chooser(_(c->label), r, g, b)) {
		c->r = r; c->g = g; c->b = b;
		show_color(*c);
		sync_theme();
	}
}

/*
 * Window frames drawn by the EDE compositor (decoration.* settings of its database): the
 * title bar colors of the active and the inactive window and the height of the title bar.
 * Only offered in a compositor session; each change reaches the running compositor at once.
 */
struct FrameColor {
	const char *key;    /* setting name */
	const char *label;
	Fl_Button *button;
	uchar r, g, b;
};

static FrameColor frame_colors[] = {
	{"decoration.active_bg",   N_("Active title bar"),   0, 0, 0, 0},
	{"decoration.active_fg",   N_("Active title text"),  0, 0, 0, 0},
	{"decoration.inactive_bg", N_("Inactive title bar"), 0, 0, 0, 0},
	{"decoration.inactive_fg", N_("Inactive title text"), 0, 0, 0, 0},
};
static const int NFRAME_COLORS = sizeof(frame_colors) / sizeof(frame_colors[0]);
static Fl_Spinner *title_height;
static DownChoice *cursor_size;
static std::set<int> cursor_sizes;

static void show_frame_color(FrameColor &c) {
	c.button->color(fl_rgb_color(c.r, c.g, c.b));
	c.button->redraw();
}

static void frame_color_cb(Fl_Widget *, void *d) {
	FrameColor *c = (FrameColor*)d;
	uchar r = c->r, g = c->g, b = c->b;

	if(fl_color_chooser(_(c->label), r, g, b)) {
		c->r = r; c->g = g; c->b = b;
		show_frame_color(*c);
		sync_theme();
	}
}

static void load_frame_colors(void) {
	for(int i = 0; i < NFRAME_COLORS; i++) {
		std::string v = compositor_setting(frame_colors[i].key, "#808080");
		unsigned int r = 128, g = 128, b = 128;
		if(v.size() == 7 && v[0] == '#') sscanf(v.c_str() + 1, "%2x%2x%2x", &r, &g, &b);
		frame_colors[i].r = (uchar)r;
		frame_colors[i].g = (uchar)g;
		frame_colors[i].b = (uchar)b;
	}
}

/* the sizes an Xcursor file has images of (format: Xcursor(3)); empty if it is not one */
static std::set<int> xcursor_sizes(const std::string &path) {
	std::set<int> sizes;
	std::ifstream f(path, std::ios::binary);

	/* all numbers are 32 bit little endian */
	auto number = [&f]() {
		unsigned char b[4] = {0, 0, 0, 0};
		f.read((char *)b, 4);
		return (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
	};

	char magic[4] = {0};
	f.read(magic, 4);
	if(!f || memcmp(magic, "Xcur", 4) != 0) return sizes;

	number(); /* header size */
	number(); /* version */
	uint32_t entries = number();
	for(uint32_t i = 0; i < entries && i < 4096 && f; i++) {
		uint32_t type = number(), size = number();
		number(); /* position */
		if(f && type == 0xfffd0002u && size >= 8 && size <= 128)
			sizes.insert((int)size);
	}
	return sizes;
}

/* the sizes of the arrow of a cursor theme, or of the theme it inherits from */
static std::set<int> theme_cursor_sizes(const std::string &theme, int depth) {
	std::list<std::string> dirs;
	system_data_dirs(dirs);
	dirs.push_front(user_data_dir());

	std::vector<std::string> roots;
	const char *home = getenv("HOME");
	if(home) roots.push_back(std::string(home) + "/.icons");
	for(const std::string &d : dirs) roots.push_back(d + "/icons");

	for(const std::string &r : roots) {
		for(const char *name : { "/cursors/left_ptr", "/cursors/default" }) {
			std::set<int> sizes = xcursor_sizes(r + "/" + theme + name);
			if(!sizes.empty()) return sizes;
		}
	}

	for(const std::string &r : roots) {
		std::ifstream index(r + "/" + theme + "/index.theme");
		std::string line;
		while(depth < 4 && std::getline(index, line)) {
			if(line.compare(0, 9, "Inherits=") != 0) continue;
			std::string parent = line.substr(9, line.find_first_of(",;", 9) - 9);
			return theme_cursor_sizes(parent, depth + 1);
		}
	}
	return std::set<int>();
}

static int cursor_size_value(void) {
	const Fl_Menu_Item *m = cursor_size->mvalue();
	return m ? atoi(m->label()) : 24;
}

/* a size the theme does not list (set by hand) is added, so that it is not changed unasked */
static void set_cursor_size(int size) {
	cursor_sizes.insert(size);
	cursor_size->clear();
	for(int s : cursor_sizes)
		cursor_size->add(std::to_string(s).c_str());
	int i = 0;
	for(int s : cursor_sizes) {
		if(s == size) cursor_size->value(i);
		i++;
	}
}

static bool save_frame_settings(void) {
	bool ok = true;
	for(int i = 0; i < NFRAME_COLORS; i++) {
		char hex[16];
		snprintf(hex, sizeof(hex), "#%02x%02x%02x", frame_colors[i].r, frame_colors[i].g, frame_colors[i].b);
		ok = compositor_setting_set(frame_colors[i].key, hex) && ok;
	}
	ok = compositor_setting_set("decoration.title_height", std::to_string((int)title_height->value())) && ok;
	ok = compositor_setting_set("cursor.size", std::to_string(cursor_size_value())) && ok;
	return ok;
}

static bool save_settings(void) {
	for(int i = 0; i < NCOLORS; i++) {
		pugi::xml_node e = setting(colors[i].name, "color");
		set_attr(e, "red", (int)colors[i].r);
		set_attr(e, "green", (int)colors[i].g);
		set_attr(e, "blue", (int)colors[i].b);
		set_attr(e, "alpha", 0);
	}

	const std::string &sch = schemes[scheme_choice->value()];
	set_attr(setting("Fltk/Scheme", "string"), "value", sch == "base" ? "none" : sch.c_str());
	set_attr(setting("Fltk/FontSize", "int"), "value", (int)font_size->value());

	int ic = icon_choice->value();
	if(ic >= 0 && ic < (int)icon_themes.size())
		set_attr(setting("Net/IconThemeName", "string"), "value", icon_themes[ic].c_str());

	/* always written to the user file; the system one is only the default */
	std::string dir = user_config_dir() + "/ede";
	std::error_code ec;
	std::filesystem::create_directories(dir, ec);

	std::string path = dir + "/" SETTINGS_NAME ".conf";
	if(!xml_save_file(doc, path.c_str())) {
		alert(_("Unable to save %s"), path.c_str());
		return false;
	}

	/* running EDE programs (this one included) reload the file */
	foreign_callback_call(SETTINGS_NAME);

	if(title_height && !save_frame_settings()) {
		alert(_("The window frame settings could not be applied"));
		return false;
	}
	return true;
}

/* the directories with themes: the user's first, so that it wins */
static std::vector<std::string> theme_dirs(void) {
	std::vector<std::string> v;
	v.push_back(user_data_dir() + "/ede/themes");

	std::list<std::string> dirs;
	system_data_dirs(dirs);
	for(const std::string &d : dirs) v.push_back(d + "/ede/themes");
	return v;
}

/* the keys of a theme for each colour of the two tables above, in the same order */
static const char *theme_color_keys[NCOLORS] = { "Colors/Background", "Colors/TextBackground", "Colors/Text" };
static const char *theme_frame_keys[] = { "Frame/ActiveBackground", "Frame/ActiveText", "Frame/InactiveBackground", "Frame/InactiveText" };

/*
 * Choosing a theme only fills the controls (what the theme does not say is left as it is);
 * nothing is saved until Apply or OK.
 */
/* a whole number of a theme into a spinner, if it is written well and inside the range of the spinner */
static void theme_number(const Theme &t, const char *key, Fl_Spinner *sp) {
	const std::string &v = t.get(key);
	if(!sp || v.empty()) return;

	char *end = nullptr;
	long n = strtol(v.c_str(), &end, 10);
	if(*end == '\0' && n >= sp->minimum() && n <= sp->maximum()) sp->value((double)n);
}

static void load_theme(const Theme &t) {
	if(!t.get("Theme/Scheme").empty())
		scheme_choice->value(scheme_index(t.get("Theme/Scheme").c_str()));

	theme_number(t, "Theme/FontSize", font_size);

	const std::string &ic = t.get("Theme/IconTheme");
	for(size_t k = 0; k < icon_themes.size() && !ic.empty(); k++)
		if(icon_themes[k] == ic) icon_choice->value((int)k);

	for(int k = 0; k < NCOLORS; k++) {
		uchar r, g, b;
		if(theme_parse_color(t.get(theme_color_keys[k]), r, g, b)) {
			colors[k].r = r; colors[k].g = g; colors[k].b = b;
			show_color(colors[k]);
		}
	}

	if(title_height) {
		theme_number(t, "Frame/TitleHeight", title_height);
		int cs = atoi(t.get("Cursor/Size").c_str());
		if(cs >= 8 && cs <= 128) set_cursor_size(cs);
		for(int k = 0; k < NFRAME_COLORS; k++) {
			uchar r, g, b;
			if(theme_parse_color(t.get(theme_frame_keys[k]), r, g, b)) {
				frame_colors[k].r = r; frame_colors[k].g = g; frame_colors[k].b = b;
				show_frame_color(frame_colors[k]);
			}
		}
	}
}

static void theme_cb(Fl_Widget *, void *) {
	int i = theme_choice->value() - 1;   /* entry 0: settings that match no theme */
	if(i >= 0 && i < (int)themes.size())
		load_theme(themes[i]);
	else
		sync_theme();
}

/* "#rrggbb" of a theme against a colour of the dialog */
static bool same_color(const std::string &v, uchar r, uchar g, uchar b) {
	uchar tr, tg, tb;
	return theme_parse_color(v, tr, tg, tb) && tr == r && tg == g && tb == b;
}

/* how many of the values of the theme the dialog shows, or -1 if one of them differs */
static int theme_match(const Theme &t) {
	int n = 0;

	for(int k = 0; k < NCOLORS; k++) {
		const std::string &v = t.get(theme_color_keys[k]);
		if(v.empty()) continue;
		if(!same_color(v, colors[k].r, colors[k].g, colors[k].b)) return -1;
		n++;
	}

	const std::string &sc = t.get("Theme/Scheme");
	if(!sc.empty()) {
		if(scheme_index(sc.c_str()) != scheme_choice->value()) return -1;
		n++;
	}

	const std::string &fs = t.get("Theme/FontSize");
	if(!fs.empty()) {
		if(atoi(fs.c_str()) != (int)font_size->value()) return -1;
		n++;
	}

	/* an icon theme that is not installed cannot be chosen, so it does not count */
	int ic = icon_choice->value();
	const std::string &want = t.get("Theme/IconTheme");
	if(!want.empty() && ic >= 0 && ic < (int)icon_themes.size() &&
	   std::find(icon_themes.begin(), icon_themes.end(), want) != icon_themes.end()) {
		if(icon_themes[ic] != want) return -1;
		n++;
	}

	if(title_height) {
		for(int k = 0; k < NFRAME_COLORS; k++) {
			const std::string &v = t.get(theme_frame_keys[k]);
			if(v.empty()) continue;
			if(!same_color(v, frame_colors[k].r, frame_colors[k].g, frame_colors[k].b)) return -1;
			n++;
		}

		const std::string &th = t.get("Frame/TitleHeight"), &cs = t.get("Cursor/Size");
		if(!th.empty()) {
			if(atoi(th.c_str()) != (int)title_height->value()) return -1;
			n++;
		}
		if(!cs.empty()) {
			if(atoi(cs.c_str()) != cursor_size_value()) return -1;
			n++;
		}
	}

	return n;
}

/* shows the theme the settings are, or "Personalized" */
static void sync_theme(void) {
	if(!theme_choice) return;

	int best = 0, found = 0;
	for(size_t i = 0; i < themes.size(); i++) {
		int n = theme_match(themes[i]);
		if(n > best) {
			best = n;
			found = (int)i + 1;
		}
	}
	theme_choice->value(found);
}

static void changed_cb(Fl_Widget *, void *) {
	sync_theme();
}

/* the settings EDE comes with: the "default-light" theme, with a plain list of values when it is missing */
static void defaults_cb(Fl_Widget *, void *) {
	static const unsigned char dfl[NCOLORS][3] = { {220, 222, 227}, {239, 239, 239}, {0, 0, 0} };
	static const unsigned char frame_dfl[NFRAME_COLORS][3] =
		{ {0x2f, 0x5d, 0x8a}, {255, 255, 255}, {0x4a, 0x4a, 0x4a}, {0xc0, 0xc0, 0xc0} };

	for(int i = 0; i < NCOLORS; i++) {
		colors[i].r = dfl[i][0];
		colors[i].g = dfl[i][1];
		colors[i].b = dfl[i][2];
		show_color(colors[i]);
	}
	scheme_choice->value(scheme_index("base"));
	font_size->value(DEFAULT_FONT_SIZE);
	for(size_t i = 0; i < icon_themes.size(); i++)
		if(icon_themes[i] == "Papirus") icon_choice->value((int)i);

	if(title_height) {
		for(int i = 0; i < NFRAME_COLORS; i++) {
			frame_colors[i].r = frame_dfl[i][0];
			frame_colors[i].g = frame_dfl[i][1];
			frame_colors[i].b = frame_dfl[i][2];
			show_frame_color(frame_colors[i]);
		}
		title_height->value(24);
		set_cursor_size(24);
	}

	for(const Theme &t : themes)
		if(t.id == "default-light") load_theme(t);
	sync_theme();
}

static void apply_cb(Fl_Widget *, void *) {
	saved = save_settings();
}

static void ok_cb(Fl_Widget *, void *) {
	if(save_settings()) win->hide();
}

static void cancel_cb(Fl_Widget *, void *) {
	win->hide();
}

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-appearance");

	load_settings();
	find_icon_themes();
	find_schemes();
	themes = theme_find(theme_dirs());

	bool frames = compositor_session();
	int width = frames ? 720 : 360;
	if(frames) load_frame_colors();

	win = new AppWindow(width, 300 + TOP, _("Appearance"));
	win->begin();
		theme_choice = new DownChoice(120, 8, 220, 25, _("Theme:"));
		theme_choice->add(menu_text(_("Personalized")).c_str());
		for(const Theme &t : themes) theme_choice->add(menu_text(t.name).c_str());
		theme_choice->callback(theme_cb);
		if(themes.empty()) theme_choice->deactivate();

		Fl_Group *cg = new Fl_Group(10, 25 + TOP, 340, 120, _("Colors"));
		cg->box(FL_ENGRAVED_BOX);
		cg->align(FL_ALIGN_TOP_LEFT);
		cg->begin();
			for(int i = 0; i < NCOLORS; i++) {
				int y = 35 + TOP + i * 35;
				Fl_Box *l = new Fl_Box(20, y, 180, 25, _(colors[i].label));
				l->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);

				colors[i].button = new Fl_Button(250, y, 90, 25);
				colors[i].button->tooltip(_("Click to choose the color"));
				colors[i].button->callback(color_cb, &colors[i]);
				show_color(colors[i]);
			}
		cg->end();

		Fl_Group *wg = new Fl_Group(10, 170 + TOP, 340, 85, _("Widgets and icons"));
		wg->box(FL_ENGRAVED_BOX);
		wg->align(FL_ALIGN_TOP_LEFT);
		wg->begin();
			scheme_choice = new DownChoice(120, 180 + TOP, 110, 25, _("Style:"));
			const char *cur_scheme = string_setting("Fltk/Scheme", "none");
			for(size_t i = 0; i < schemes.size(); i++)
				scheme_choice->add(menu_text(schemes[i]).c_str());
			scheme_choice->value(scheme_index(cur_scheme));
			scheme_choice->callback(changed_cb);

			font_size = new Fl_Spinner(290, 180 + TOP, 50, 25, _("Font size:"));
			font_size->range(8, 24);
			int fs = find_setting("Fltk/FontSize").attribute("value").as_int(DEFAULT_FONT_SIZE);
			font_size->value(fs);
			font_size->callback(changed_cb);

			icon_choice = new DownChoice(120, 215 + TOP, 220, 25, _("Icon theme:"));
			const char *cur_icons = string_setting("Net/IconThemeName", IconTheme::default_theme_name());
			for(size_t i = 0; i < icon_themes.size(); i++) {
				icon_choice->add(icon_themes[i].c_str());
				if(icon_themes[i] == cur_icons) icon_choice->value((int)i);
			}
			if(icon_themes.empty()) icon_choice->deactivate();
			else if(icon_choice->value() < 0) icon_choice->value(0);
			icon_choice->callback(changed_cb);
		wg->end();

		if(frames) {
			Fl_Group *fg = new Fl_Group(370, 25 + TOP, 340, 230, _("Window frames"));
			fg->box(FL_ENGRAVED_BOX);
			fg->align(FL_ALIGN_TOP_LEFT);
			fg->begin();
				for(int i = 0; i < NFRAME_COLORS; i++) {
					int col = i % 2, row = i / 2;
					Fl_Box *l = new Fl_Box(380 + col * 165, 40 + TOP + row * 45, 95, 25, _(frame_colors[i].label));
					l->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_WRAP);
					l->labelsize(11);
					frame_colors[i].button = new Fl_Button(480 + col * 165, 40 + TOP + row * 45, 55, 25);
					frame_colors[i].button->tooltip(_("Click to choose the color"));
					frame_colors[i].button->callback(frame_color_cb, &frame_colors[i]);
					show_frame_color(frame_colors[i]);
				}
				title_height = new Fl_Spinner(620, 150 + TOP, 60, 25, _("Title bar height (pixels):"));
				title_height->range(16, 64);
				title_height->value(atoi(compositor_setting("decoration.title_height", "24").c_str()));

				cursor_size = new DownChoice(620, 190 + TOP, 60, 25, _("Cursor size (pixels):"));
				std::string cursor_theme = compositor_setting("cursor.theme", "");
				cursor_sizes = theme_cursor_sizes(cursor_theme.empty() ? "default" : cursor_theme, 0);
				if(cursor_sizes.empty()) cursor_sizes = { 24, 30, 36, 48, 72, 96 };
				set_cursor_size(atoi(compositor_setting("cursor.size", "24").c_str()));
				title_height->callback(changed_cb);
				cursor_size->callback(changed_cb);
			fg->end();
		}

		Fl_Button *dfl = new Fl_Button(10, 265 + TOP, 80, 25, _("&Defaults"));
		dfl->callback(defaults_cb);
		Fl_Button *ok = new Fl_Button(width - 255, 265 + TOP, 75, 25, _("&OK"));
		ok->callback(ok_cb);
		Fl_Button *ap = new Fl_Button(width - 175, 265 + TOP, 80, 25, _("&Apply"));
		ap->callback(apply_cb);
		Fl_Button *cancel = new Fl_Button(width - 90, 265 + TOP, 80, 25, _("&Cancel"));
		cancel->callback(cancel_cb);
	win->end();
	win->callback(cancel_cb);

	sync_theme();
	window_center_on_screen(win);
	win->show(argc, argv);
	return Fl::run();
}
