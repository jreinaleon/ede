// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * ede-weather: chooses the place and the units of the weather applet. The name typed here is
 * sent to the search service of the settings; the applet is told when something is saved.
 */

#include "Forecast.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Hold_Browser.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Return_Button.H>

#include <cstdio>
#include <cstring>
#include <libintl.h>
#include <locale.h>
#include <string>
#include <vector>

#include <edelib/Child.h>
#include <edelib/Db.h>
#include <edelib/Ede.h>
#include <edelib/ForeignCallback.h>
#include <edelib/MessageBox.h>
#include <edelib/Nls.h>
#include <edelib/SingleInstance.h>
#include <edelib/Window.h>
#include <edelib/WindowUtils.h>

EDELIB_NS_USING(Child)

#define WIN_W 420
#define WIN_H 340

static weather::Settings settings;
static std::vector<weather::Place> places;
static Child request;
static edelib::Window  *win;
static Fl_Input        *name_input;
static Fl_Hold_Browser *results;
static Fl_Choice       *units;
static Fl_Box          *status_line;

static const char *unit_values[] = {"", "celsius", "fahrenheit"};

/* the language of the names of the places: "es" of "es_ES.UTF-8" */
static std::string language(void) {
	const char *l = setlocale(LC_MESSAGES, NULL);
	if(!l || strlen(l) < 2 || !strncmp(l, "C.", 2) || !strcmp(l, "POSIX")) return "en";
	return std::string(l, 2);
}

static void poll_request(void *) {
	if(!request.poll()) {
		Fl::repeat_timeout(0.1, poll_request);
		return;
	}
	std::optional<std::vector<weather::Place>> found;
	if(request.succeeded()) found = weather::parse_places(request.output());
	if(!found) {
		status_line->label(_("The search failed. Check the network connection."));
		return;
	}
	places = *found;
	for(const weather::Place &p : places) results->add(p.label().c_str());
	if(places.empty()) {
		status_line->label(_("No place has that name."));
		return;
	}
	results->value(1);
	status_line->label(_("Choose a place and press OK."));
}

static void search_cb(Fl_Widget *, void *) {
	std::string name = name_input->value();
	name.erase(0, name.find_first_not_of(" \t"));
	name.erase(name.find_last_not_of(" \t") + 1);

	request.stop();
	Fl::remove_timeout(poll_request);
	results->clear();
	places.clear();

	const std::vector<std::string> command = weather::search_command(settings, name, language());
	if(command.empty()) return;
	if(!request.start(command)) {
		status_line->label(_("The search needs the program curl."));
		return;
	}
	status_line->label(_("Searching..."));
	Fl::add_timeout(0.1, poll_request);
}

static void ok_cb(Fl_Widget *, void *) {
	const int chosen = results->value();
	edelib::Db db;
	bool ok = db.open_default(true);
	if(ok && chosen > 0 && chosen <= (int)places.size())
		ok = weather::write_place(db, places[chosen - 1]);
	if(ok) {
		const char *value = unit_values[units->value()];
		/* "automatic" is the absence of a value of the user */
		ok = *value ? db.set("weather.units", value) : (db.unset("weather.units") || db.get("weather.units", "").empty());
	}
	if(!ok) {
		edelib::alert(_("Unable to save the settings: %s"), db.error().c_str());
		return;
	}
	db.close();
	edelib::foreign_callback_call(WEATHER_CHANGED);
	win->hide();
}

static void cancel_cb(Fl_Widget *, void *) { win->hide(); }

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-weather");
	/* one set of translations for the applet and this dialog */
	bindtextdomain("ede-applet-weather", bindtextdomain("ede-weather", NULL));
	bind_textdomain_codeset("ede-applet-weather", "UTF-8");

	int first = 1;
	Fl::args(argc, argv, first);
	if(first < argc) {
		printf("%s", _("Usage: ede-weather\n\nPlace and units of the weather in the panel.\n"));
		return strcmp(argv[first], "--help") == 0 ? 0 : 1;
	}
	if(!edelib::single_instance("ede-weather", argc, argv)) return 0;

	{
		edelib::Db db;
		db.open_default();
		settings = weather::read_settings(db);
	}

	win = new edelib::Window(WIN_W, WIN_H, _("Weather"));
	win->begin();
		const std::string current = settings.has_place()
			? std::string(_("Current place: ")) + weather::label_text(settings.place)
			: std::string(_("No place chosen yet."));
		Fl_Box *now = new Fl_Box(10, 8, WIN_W - 20, 22);
		now->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
		now->copy_label(current.c_str());

		name_input = new Fl_Input(10, 36, WIN_W - 126, 26);
		name_input->tooltip(_("Name of a town or city"));
		Fl_Return_Button *search = new Fl_Return_Button(WIN_W - 110, 36, 100, 26, _("Search"));
		search->callback(search_cb);

		results = new Fl_Hold_Browser(10, 70, WIN_W - 20, 170);
		results->format_char(0); /* the names come from outside */
		status_line = new Fl_Box(10, 244, WIN_W - 20, 22, _("Write the name of a town and press Enter."));
		status_line->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);

		units = new Fl_Choice(110, 272, 180, 26, _("Units:"));
		units->add(_("Automatic"));
		units->add(_("Celsius"));
		units->add(_("Fahrenheit"));
		units->value(settings.units == "celsius" ? 1 : (settings.units == "fahrenheit" ? 2 : 0));

		Fl_Button *cancel = new Fl_Button(WIN_W - 210, WIN_H - 36, 95, 26, _("Cancel"));
		cancel->callback(cancel_cb);
		Fl_Button *ok = new Fl_Button(WIN_W - 105, WIN_H - 36, 95, 26, _("OK"));
		ok->callback(ok_cb);
	win->end();

	name_input->take_focus();
	edelib::window_center_on_screen(win);
	win->show(argc, argv);
	const int result = Fl::run();
	request.stop();
	return result;
}
