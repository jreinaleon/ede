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

#include <string.h>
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
#include <FL/Fl_Spinner.H>
#include <FL/Fl_Color_Chooser.H>

#include <edelib/Ede.h>
#include <edelib/Window.h>
#include <edelib/WindowUtils.h>
#include <edelib/Resource.h>
#include <edelib/Util.h>
#include <edelib/Directory.h>
#include <edelib/TiXml.h>
#include <edelib/MessageBox.h>
#include <edelib/ForeignCallback.h>

#define SETTINGS_NAME     "ede-settings"
#define DEFAULT_FONT_SIZE 12   /* edelib's default, see Window.cpp */

EDELIB_NS_USING_AS(Window, AppWindow)
EDELIB_NS_USING(Resource)
EDELIB_NS_USING(alert)
EDELIB_NS_USING(user_config_dir)
EDELIB_NS_USING(system_data_dirs)
EDELIB_NS_USING(user_data_dir)
EDELIB_NS_USING(dir_create_with_parents)
EDELIB_NS_USING(foreign_callback_call)
EDELIB_NS_USING(window_center_on_screen)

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

static const char *schemes[] = { "none", "gtk+", "gleam", "plastic", "oxy" };
#define NSCHEMES (int)(sizeof(schemes) / sizeof(schemes[0]))

static AppWindow   *win;
static Fl_Choice   *scheme_choice, *icon_choice;
static Fl_Spinner  *font_size;
static std::vector<std::string> icon_themes;
static TiXmlDocument doc;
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

static TiXmlElement *find_setting(const char *name) {
	TiXmlNode *root = doc.FirstChild("ede-settings");
	if(!root) return NULL;

	for(TiXmlElement *e = root->FirstChildElement("setting"); e; e = e->NextSiblingElement("setting")) {
		const char *n = e->Attribute("name");
		if(n && strcmp(n, name) == 0)
			return e;
	}
	return NULL;
}

/* returns the element for 'name', creating it (with its type) when it is missing */
static TiXmlElement *setting(const char *name, const char *type) {
	TiXmlElement *e = find_setting(name);
	if(e) return e;

	TiXmlNode *root = doc.FirstChild("ede-settings");
	if(!root) root = doc.LinkEndChild(new TiXmlElement("ede-settings"));

	e = new TiXmlElement("setting");
	e->SetAttribute("name", name);
	e->SetAttribute("type", type);
	root->LinkEndChild(e);
	return e;
}

static const char *string_setting(const char *name, const char *dfl) {
	TiXmlElement *e = find_setting(name);
	const char *v = e ? e->Attribute("value") : NULL;
	return v ? v : dfl;
}

static void load_settings(void) {
	std::string file = Resource::find_config(SETTINGS_NAME);
	if(file.empty() || !doc.LoadFile(file.c_str())) {
		doc.Clear();
		doc.LinkEndChild(new TiXmlElement("ede-settings"));
	}

	for(int i = 0; i < NCOLORS; i++) {
		TiXmlElement *e = find_setting(colors[i].name);
		if(!e) continue;

		int r, g, b;
		if(e->QueryIntAttribute("red", &r) == TIXML_SUCCESS &&
		   e->QueryIntAttribute("green", &g) == TIXML_SUCCESS &&
		   e->QueryIntAttribute("blue", &b) == TIXML_SUCCESS)
		{
			colors[i].r = (unsigned char)r;
			colors[i].g = (unsigned char)g;
			colors[i].b = (unsigned char)b;
		}
	}
}

static void show_color(ColorSetting &c) {
	c.button->color(fl_rgb_color(c.r, c.g, c.b));
	c.button->redraw();
}

static void color_cb(Fl_Widget *, void *d) {
	ColorSetting *c = (ColorSetting*)d;
	uchar r = c->r, g = c->g, b = c->b;

	if(fl_color_chooser(_(c->label), r, g, b)) {
		c->r = r; c->g = g; c->b = b;
		show_color(*c);
	}
}

static void defaults_cb(Fl_Widget *, void *) {
	static const unsigned char dfl[NCOLORS][3] = { {220, 222, 227}, {239, 239, 239}, {0, 0, 0} };

	for(int i = 0; i < NCOLORS; i++) {
		colors[i].r = dfl[i][0];
		colors[i].g = dfl[i][1];
		colors[i].b = dfl[i][2];
		show_color(colors[i]);
	}
	scheme_choice->value(0);
	font_size->value(DEFAULT_FONT_SIZE);
}

static bool save_settings(void) {
	for(int i = 0; i < NCOLORS; i++) {
		TiXmlElement *e = setting(colors[i].name, "color");
		e->SetAttribute("red", colors[i].r);
		e->SetAttribute("green", colors[i].g);
		e->SetAttribute("blue", colors[i].b);
		e->SetAttribute("alpha", 0);
	}

	setting("Fltk/Scheme", "string")->SetAttribute("value", schemes[scheme_choice->value()]);
	setting("Fltk/FontSize", "int")->SetAttribute("value", (int)font_size->value());

	int ic = icon_choice->value();
	if(ic >= 0 && ic < (int)icon_themes.size())
		setting("Net/IconThemeName", "string")->SetAttribute("value", icon_themes[ic].c_str());

	/* always written to the user file; the system one is only the default */
	std::string dir = user_config_dir() + "/ede";
	dir_create_with_parents(dir.c_str());

	std::string path = dir + "/" SETTINGS_NAME ".conf";
	if(!doc.SaveFile(path.c_str())) {
		alert(_("Unable to save %s"), path.c_str());
		return false;
	}

	/* running EDE programs (this one included) reload the file */
	foreign_callback_call(SETTINGS_NAME);
	return true;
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

	win = new AppWindow(360, 300, _("Appearance"));
	win->begin();
		Fl_Group *cg = new Fl_Group(10, 25, 340, 120, _("Colors"));
		cg->box(FL_ENGRAVED_BOX);
		cg->align(FL_ALIGN_TOP_LEFT);
		cg->begin();
			for(int i = 0; i < NCOLORS; i++) {
				int y = 35 + i * 35;
				Fl_Box *l = new Fl_Box(20, y, 180, 25, _(colors[i].label));
				l->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);

				colors[i].button = new Fl_Button(250, y, 90, 25);
				colors[i].button->tooltip(_("Click to choose the color"));
				colors[i].button->callback(color_cb, &colors[i]);
				show_color(colors[i]);
			}
		cg->end();

		Fl_Group *wg = new Fl_Group(10, 170, 340, 85, _("Widgets and icons"));
		wg->box(FL_ENGRAVED_BOX);
		wg->align(FL_ALIGN_TOP_LEFT);
		wg->begin();
			scheme_choice = new Fl_Choice(120, 180, 110, 25, _("Style:"));
			const char *cur_scheme = string_setting("Fltk/Scheme", "none");
			for(int i = 0; i < NSCHEMES; i++) {
				scheme_choice->add(schemes[i]);
				if(strcmp(cur_scheme, schemes[i]) == 0) scheme_choice->value(i);
			}
			if(scheme_choice->value() < 0) scheme_choice->value(0);

			font_size = new Fl_Spinner(290, 180, 50, 25, _("Font size:"));
			font_size->range(8, 24);
			TiXmlElement *fe = find_setting("Fltk/FontSize");
			int fs = DEFAULT_FONT_SIZE;
			if(fe) fe->QueryIntAttribute("value", &fs);
			font_size->value(fs);

			icon_choice = new Fl_Choice(120, 215, 220, 25, _("Icon theme:"));
			const char *cur_icons = string_setting("Net/IconThemeName", "edeneu");
			for(size_t i = 0; i < icon_themes.size(); i++) {
				icon_choice->add(icon_themes[i].c_str());
				if(icon_themes[i] == cur_icons) icon_choice->value((int)i);
			}
			if(icon_themes.empty()) icon_choice->deactivate();
			else if(icon_choice->value() < 0) icon_choice->value(0);
		wg->end();

		Fl_Button *dfl = new Fl_Button(10, 265, 80, 25, _("&Defaults"));
		dfl->callback(defaults_cb);
		Fl_Button *ok = new Fl_Button(105, 265, 75, 25, _("&OK"));
		ok->callback(ok_cb);
		Fl_Button *ap = new Fl_Button(185, 265, 80, 25, _("&Apply"));
		ap->callback(apply_cb);
		Fl_Button *cancel = new Fl_Button(270, 265, 80, 25, _("&Cancel"));
		cancel->callback(cancel_cb);
	win->end();
	win->callback(cancel_cb);

	window_center_on_screen(win);
	win->show(argc, argv);
	return Fl::run();
}
