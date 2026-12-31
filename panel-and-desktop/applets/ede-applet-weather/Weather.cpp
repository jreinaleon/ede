// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * Weather applet for ede-panel: the sky and the temperature of one place; a click opens a popup
 * with the current conditions and the next days. The data come from the service named in the
 * settings (Open-Meteo), asked with curl without blocking the panel. Nothing is sent until the
 * user chooses a place (ede-weather). Without curl the applet hides itself.
 */

#include <edelib/Rounded.h>
#include "Applet.h"
#include "AppletHover.h"
#include "Forecast.h"

#include <memory>
#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Shared_Image.H>
#include <FL/fl_draw.H>

#include <ctime>
#include <cstdio>
#include <optional>
#include <string>

#include <edelib/Child.h>
#include <edelib/Db.h>
#include <edelib/ForeignCallback.h>
#include <edelib/IconLoader.h>
#include <edelib/Nls.h>
#include <edelib/Run.h>

EDELIB_NS_USING(Child)
EDELIB_NS_USING(IconLoader)
EDELIB_NS_USING(ICON_SIZE_SMALL)
EDELIB_NS_USING(ICON_SIZE_LARGE)
EDELIB_NS_USING(foreign_callback_add)
EDELIB_NS_USING(foreign_callback_remove)
EDELIB_NS_USING(have_program)
EDELIB_NS_USING(run_async)

#define DIALOG_PROGRAM  "ede-weather"
#define POLL_INTERVAL   0.2
#define RETRY_MINUTES   5
/* older data than this are not shown as the weather of now */
#define STALE_SECONDS   (3 * 60 * 60)

#define POPUP_W  320
#define MARGIN   10
#define ROW      22
#define DAYS     4
#define POPUP_H  (MARGIN + ROW + 52 + 2 * ROW + 6 + DAYS * ROW + 8 + 26 + 4 + ROW + 4)

class Weather;
static void popup_closed(Weather *w);

static const char *sky_name(weather::Sky sky) {
	using weather::Sky;
	switch(sky) {
		case Sky::clear:    return _("Clear");
		case Sky::partly:   return _("Partly cloudy");
		case Sky::overcast: return _("Overcast");
		case Sky::fog:      return _("Fog");
		case Sky::drizzle:  return _("Drizzle");
		case Sky::rain:     return _("Rain");
		case Sky::showers:  return _("Showers");
		case Sky::snow:     return _("Snow");
		case Sky::storm:    return _("Thunderstorm");
		case Sky::unknown:  break;
	}
	return "";
}

/* a themed icon, or nothing: the text says it too */
static void set_icon(Fl_Widget *w, const char *name, bool large) {
	Fl_Image *img = NULL;
	if(name && *name && IconLoader::inited() &&
	   !IconLoader::get_path(name, large ? ICON_SIZE_LARGE : ICON_SIZE_SMALL).empty())
		img = IconLoader::get(name, large ? ICON_SIZE_LARGE : ICON_SIZE_SMALL);
	w->image(img);
}

static int rounded(double v) {
	return (int)(v < 0 ? v - 0.5 : v + 0.5);
}

/* "2026-12-23" as the short name of the day, in the user's language */
static std::string day_name(const std::string &date) {
	struct tm t = {};
	if(sscanf(date.c_str(), "%d-%d-%d", &t.tm_year, &t.tm_mon, &t.tm_mday) != 3) return "";
	t.tm_year -= 1900;
	t.tm_mon -= 1;
	t.tm_hour = 12;
	if(timegm(&t) == (time_t)-1) return "";
	char buf[32];
	return strftime(buf, sizeof(buf), "%a %d", &t) ? buf : "";
}

/*
 * Background of the popup. It takes the pointer where no other widget is: FLTK treats a
 * tooltip-kind window under the pointer as its own tooltip and would resize the popup.
 */
class WeatherBackground : public Fl_Box {
public:
	WeatherBackground(int X, int Y, int W, int H) : Fl_Box(FL_UP_BOX, X, Y, W, H, 0) { }
	int handle(int e) {
		if(e == FL_ENTER || e == FL_MOVE) return 1;
		return Fl_Box::handle(e);
	}
};

/* popup shown above the applet; the compositor closes it on a click outside */
class WeatherPopup : public Fl_Double_Window, public edelib::RoundedPopup {
public:
	Weather *applet;
	bool     reopen_blocked;
	Fl_Box  *place, *now, *details, *wind, *day_icon[DAYS], *day_text[DAYS], *day_temp[DAYS], *footer;

	static void reopen_allowed(void *o) { ((WeatherPopup*)o)->reopen_blocked = false; }

	WeatherPopup(Weather *a);
	~WeatherPopup() { Fl::remove_timeout(reopen_allowed, this); }

	void hide(void) {
		/* the click outside that closed the popup may be the one on the applet: do not reopen at once */
		reopen_blocked = true;
		Fl::remove_timeout(reopen_allowed, this);
		Fl::add_timeout(0.4, reopen_allowed, this);
		Fl_Double_Window::hide();
		popup_closed(applet);
	}

	int handle(int e) {
		if(e == FL_KEYBOARD && Fl::event_key() == FL_Escape) {
			hide();
			return 1;
		}
		return Fl_Double_Window::handle(e);
	}
};

class Weather : public Fl_Box {
private:
	weather::Settings settings;
	std::optional<weather::Forecast> forecast;
	time_t      fetched;      /* when the forecast came */
	time_t      next_fetch;
	bool        failed;       /* the last request */
	Child       request;
	std::string tip;
	std::unique_ptr<WeatherPopup> popup;

	void read_settings(void) {
		edelib::Db db;
		db.open_default(); /* closed: no place */
		settings = weather::read_settings(db);
	}

	static void tick(void *o) {
		((Weather*)o)->step();
		Fl::repeat_timeout(((Weather*)o)->request.running() ? POLL_INTERVAL : 5.0, tick, o);
	}

	static void settings_changed_cb(Fl_Window *, void *o) {
		Weather *w = (Weather*)o;
		w->request.stop();
		w->forecast.reset();
		w->failed = false;
		w->read_settings();
		w->next_fetch = 0;
		w->update_view();
		w->wake();
	}

	void wake(void) {
		Fl::remove_timeout(tick, this);
		Fl::add_timeout(0, tick, this);
	}

	void step(void) {
		if(request.running()) {
			if(!request.poll()) return;
			std::optional<weather::Forecast> f;
			if(request.succeeded()) f = weather::parse_forecast(request.output());
			failed = !f;
			const time_t now = time(NULL);
			if(f) {
				forecast = f;
				fetched = now;
			}
			next_fetch = now + 60 * (failed ? RETRY_MINUTES : settings.refresh_minutes);
			update_view();
			return;
		}

		/* old data are dropped, not shown as current */
		if(forecast && time(NULL) - fetched > STALE_SECONDS) {
			forecast.reset();
			update_view();
		}

		if(time(NULL) >= next_fetch) fetch();
	}

	void fit_width(void);

public:
	Weather();
	~Weather() {
		Fl::remove_timeout(tick, this);
		foreign_callback_remove(settings_changed_cb);
	}

	void fetch(void) {
		if(request.running()) return;
		const std::vector<std::string> command = weather::forecast_command(settings);
		if(command.empty()) return;
		if(!request.start(command)) {
			failed = true;
			next_fetch = time(NULL) + 60 * RETRY_MINUTES;
		}
		update_view();
		wake();
	}

	void update_view(void);
	void update_popup(void);
	void toggle_popup(void);
	void choose_place(void) {
		if(popup && popup->shown()) popup->hide();
		run_async(DIALOG_PROGRAM);
	}

	int handle(int e);
	void draw(void) {
		Fl_Box::draw();
		if(Fl::focus() == this) draw_focus();
	}
};

static void popup_closed(Weather *w) {
	if(Fl::belowmouse() != w) {
		w->color(FL_BACKGROUND_COLOR);
		w->redraw();
	}
}

static void refresh_cb(Fl_Widget *, void *o) { ((Weather*)o)->fetch(); }
static void place_cb(Fl_Widget *, void *o)   { ((Weather*)o)->choose_place(); }

static Fl_Box *line(int x, int y, int w, int h) {
	Fl_Box *b = new Fl_Box(x, y, w, h);
	b->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
	return b;
}

WeatherPopup::WeatherPopup(Weather *a) : Fl_Double_Window(POPUP_W, POPUP_H), applet(a), reopen_blocked(false) {
	const int w = POPUP_W - 2 * MARGIN;
	box(FL_NO_BOX);
	begin();
		new WeatherBackground(0, 0, POPUP_W, POPUP_H);
		int y = MARGIN;
		place = line(MARGIN, y, w, ROW);
		place->labelfont(FL_HELVETICA_BOLD);
		y += ROW;
		now = line(MARGIN, y, w, 52);
		now->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_IMAGE_NEXT_TO_TEXT | FL_ALIGN_CLIP);
		now->labelsize(18);
		y += 52;
		details = line(MARGIN, y, w, ROW);
		y += ROW;
		wind = line(MARGIN, y, w, ROW);
		y += ROW + 6;
		for(int i = 0; i < DAYS; i++, y += ROW) {
			day_icon[i] = new Fl_Box(MARGIN, y, ROW, ROW);
			day_text[i] = line(MARGIN + ROW + 4, y, w - ROW - 4 - 74, ROW);
			day_temp[i] = line(POPUP_W - MARGIN - 74, y, 74, ROW);
			day_temp[i]->align(FL_ALIGN_INSIDE | FL_ALIGN_RIGHT | FL_ALIGN_CLIP);
		}
		y += 8;
		const int bw = (w - 6) / 2;
		Fl_Button *refresh = new Fl_Button(MARGIN, y, bw, 26, _("Refresh"));
		refresh->callback(refresh_cb, a);
		Fl_Button *change = new Fl_Button(MARGIN + bw + 6, y, w - bw - 6, 26, _("Change place"));
		change->callback(place_cb, a);
		y += 30;
		footer = line(MARGIN, y, w, ROW);
		footer->labelsize(10);
	end();
	clear_border();
	/*
	 * A popup (xdg_popup) of the panel, placed relative to it. FLTK treats every popup
	 * marked as a menu window as one of its own menus, so this one is a tooltip-kind popup.
	 */
	set_tooltip_window();
	set_flag(POPUP);
}

Weather::Weather() : Fl_Box(0, 0, 30, 25), fetched(0), next_fetch(0), failed(false) {
	box(FL_FLAT_BOX);
	align(FL_ALIGN_CENTER | FL_ALIGN_IMAGE_NEXT_TO_TEXT);

	/* no way to ask for the weather: take no room in the panel */
	if(!have_program("curl")) {
		hide();
		return;
	}

	read_settings();
	update_view();
}

void Weather::fit_width(void) {
	int tw = 0, th = 0;
	if(label() && *label()) {
		fl_font(labelfont(), labelsize());
		fl_measure(label(), tw, th, 0);
	}
	int nw = tw + (image() ? image()->w() : 0) + 10;
	if(nw < 30) nw = 30;
	if(nw == w()) return;
	size(nw, h());
	EDE_PANEL_APPLET_RELAYOUT(this);
}

void Weather::update_view(void) {
	char text[64] = "";
	std::string next_tip;

	if(!settings.has_place()) {
		set_icon(this, "weather-few-clouds", false);
		if(!image()) snprintf(text, sizeof(text), "%s", "\xc2\xb0?");
		next_tip = _("Weather: click to choose a place");
	} else if(forecast) {
		const weather::Sky sky = weather::sky_of(forecast->code);
		set_icon(this, weather::icon_of(sky, forecast->day), false);
		snprintf(text, sizeof(text), "%i\xc2\xb0", rounded(forecast->temperature));
		next_tip = weather::label_text(settings.place) + "\n" + sky_name(sky) + ", " + text;
	} else {
		set_icon(this, "weather-severe-alert", false);
		snprintf(text, sizeof(text), "%s", "\xe2\x80\x93\xc2\xb0");
		next_tip = weather::label_text(settings.place) + "\n" +
		           (failed ? _("No weather data") : _("Getting the weather..."));
	}

	copy_label(text);
	if(next_tip != tip) {
		tip = next_tip;
		copy_tooltip(tip.c_str());
	}
	fit_width();
	update_popup();
	redraw();
}

void Weather::update_popup(void) {
	if(!popup || !popup->shown()) return;

	char text[160];
	popup->place->copy_label(weather::label_text(settings.place).c_str());

	const bool f = weather::fahrenheit(settings);
	const char *degrees = f ? "\xc2\xb0""F" : "\xc2\xb0""C";

	if(forecast) {
		const weather::Sky sky = weather::sky_of(forecast->code);
		set_icon(popup->now, weather::icon_of(sky, forecast->day), true);
		snprintf(text, sizeof(text), " %i %s  %s", rounded(forecast->temperature), degrees, sky_name(sky));
		popup->now->copy_label(text);
		if(forecast->humidity >= 0)
			snprintf(text, sizeof(text), _("Feels like %i %s, humidity %i%%"),
			         rounded(forecast->feels_like), degrees, forecast->humidity);
		else
			snprintf(text, sizeof(text), _("Feels like %i %s"), rounded(forecast->feels_like), degrees);
		popup->details->copy_label(text);
		snprintf(text, sizeof(text), _("Wind %i %s"), rounded(forecast->wind), f ? "mph" : "km/h");
		popup->wind->copy_label(text);
	} else {
		popup->now->image(NULL);
		popup->now->copy_label(failed ? _("No weather data") : _("Getting the weather..."));
		popup->details->copy_label("");
		popup->wind->copy_label("");
	}

	for(int i = 0; i < DAYS; i++) {
		std::string what, temps;
		const char *icon = "";
		if(forecast && i < (int)forecast->days.size()) {
			const weather::Day &d = forecast->days[i];
			const weather::Sky sky = weather::sky_of(d.code);
			icon = weather::icon_of(sky, true);
			what = day_name(d.date) + "  " + sky_name(sky);
			if(d.rain >= 20) what += " " + std::to_string(d.rain) + "%";
			temps = std::to_string(rounded(d.max)) + "\xc2\xb0 / " + std::to_string(rounded(d.min)) + "\xc2\xb0";
		}
		set_icon(popup->day_icon[i], icon, false);
		popup->day_text[i]->copy_label(what.c_str());
		popup->day_temp[i]->copy_label(temps.c_str());
	}

	/* the licence of the data asks for the name of the source */
	if(forecast) {
		char at[32] = "";
		struct tm t;
		if(localtime_r(&fetched, &t)) strftime(at, sizeof(at), "%H:%M", &t);
		snprintf(text, sizeof(text), failed ? _("Data: Open-Meteo.com, from %s (not updated)")
		                                    : _("Data: Open-Meteo.com, from %s"), at);
	} else {
		snprintf(text, sizeof(text), "%s", _("Data: Open-Meteo.com"));
	}
	popup->footer->copy_label(text);
	popup->redraw();
}

void Weather::toggle_popup(void) {
	/* with no place there is nothing to show: go and choose one */
	if(!settings.has_place()) {
		choose_place();
		return;
	}

	if(!popup) {
		Fl_Group *cur = Fl_Group::current();
		Fl_Group::current(NULL);
		popup = std::make_unique<WeatherPopup>(this);
		Fl_Group::current(cur);
	}

	if(popup->shown()) {
		popup->hide();
		return;
	}

	if(popup->reopen_blocked)
		return;

	/* above the applet and inside the panel's right edge; the compositor keeps it on the screen */
	int px = x() + w() / 2 - POPUP_W / 2;
	if(px + POPUP_W > window()->w()) px = window()->w() - POPUP_W;
	if(px < 0) px = 0;

	popup->position(px, applet_popup_y(this, POPUP_H));
	popup->show();
	update_popup();

	/* what is on the screen should not be old: ask again after ten minutes */
	if(!forecast || time(NULL) - fetched > 10 * 60) fetch();
}

int Weather::handle(int e) {
	/* the applet stays shaded while its popup is open */
	if(e == FL_LEAVE && popup && popup->shown())
		return 1;
	if(applet_hover_handle(this, e))
		return 1;

	switch(e) {
		case FL_SHOW: {
			int ret = Fl_Box::handle(e);
			foreign_callback_remove(settings_changed_cb);
			foreign_callback_add(window(), WEATHER_CHANGED, settings_changed_cb, this);
			if(!IconLoader::inited()) IconLoader::init();
			update_view();
			wake();
			return ret;
		}

		case FL_HIDE:
			Fl::remove_timeout(tick, this);
			break;

		case FL_PUSH:
			return 1;

		case FL_RELEASE:
			if(Fl::event_button() == FL_LEFT_MOUSE)
				toggle_popup();
			return 1;

		/* reachable with Tab, as any button */
		case FL_FOCUS:
		case FL_UNFOCUS:
			if(!Fl::visible_focus()) break;
			redraw();
			return 1;
		case FL_KEYBOARD:
			/* the panel keeps the keyboard while the popup is open */
			if(popup && popup->shown() && Fl::event_key() == FL_Escape) {
				popup->hide();
				return 1;
			}
			if(Fl::event_key() == ' ' || Fl::event_key() == FL_Enter || Fl::event_key() == FL_KP_Enter) {
				toggle_popup();
				return 1;
			}
			break;
	}

	return Fl_Box::handle(e);
}

EDE_PANEL_APPLET_EXPORT (
 Weather,
 EDE_PANEL_APPLET_OPTION_ALIGN_RIGHT,
 "Weather applet",
 "0.1",
 "empty",
 "EDE Authors"
)
