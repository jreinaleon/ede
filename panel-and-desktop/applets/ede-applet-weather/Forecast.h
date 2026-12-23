// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * What the applet and its place dialog share: the settings, the curl command lines and the
 * reading of the answers of the weather service. No FLTK here (tests/forecast_test.cpp).
 */

#pragma once

#include <optional>
#include <string>
#include <vector>

namespace edelib { class Db; }

/* foreign callback: the place or the units changed */
#define WEATHER_CHANGED "ede-weather-changed"

namespace weather {

struct Settings {
	std::string place;                  /* shown name; empty: no place chosen */
	std::string latitude, longitude;    /* as stored, always with a '.' */
	std::string units;                  /* "celsius", "fahrenheit" or "" (the locale) */
	std::string forecast_url, search_url;
	long refresh_minutes = 30;

	bool has_place() const;
};

struct Day {
	std::string date;                   /* YYYY-MM-DD */
	int code = -1;
	double max = 0, min = 0;
	int rain = -1;                      /* probability in percent; -1: not given */
};

struct Forecast {
	double temperature = 0, feels_like = 0, wind = 0;
	int humidity = -1, code = -1;
	bool day = true;
	std::vector<Day> days;              /* today first */
};

struct Place {
	std::string name, region, country;
	std::string latitude, longitude;

	std::string label() const;          /* "name, region, country" */
};

/* what the sky does, from a WMO weather code */
enum class Sky { unknown, clear, partly, overcast, fog, drizzle, rain, showers, snow, storm };

Sky sky_of(int code);
/* themed icon name, or "" for an unknown sky */
const char *icon_of(Sky sky, bool day);

Settings read_settings(const edelib::Db &db);
bool write_place(edelib::Db &db, const Place &place);
bool fahrenheit(const Settings &s);

/* empty when the URL of the settings is not https or the values are not usable */
std::vector<std::string> forecast_command(const Settings &s);
std::vector<std::string> search_command(const Settings &s, const std::string &name, const std::string &language);

std::optional<Forecast> parse_forecast(const std::string &json);
/* nothing: the answer is not understood; empty: no place has that name */
std::optional<std::vector<Place>> parse_places(const std::string &json);

/* FLTK labels take '@' as the start of a symbol: for texts that come from outside */
std::string label_text(const std::string &text);

}
