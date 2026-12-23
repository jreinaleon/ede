// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Forecast.h"

#include <charconv>
#include <cmath>
#include <cstdlib>
#include <langinfo.h>
#include <nlohmann/json.hpp>

#include <edelib/Db.h>

using nlohmann::json;

namespace weather {

namespace {

/* a coordinate written with '.', whatever the locale */
bool coordinate(const std::string &text, double limit) {
	double v = 0;
	const auto r = std::from_chars(text.data(), text.data() + text.size(), v);
	return r.ec == std::errc() && r.ptr == text.data() + text.size() && std::isfinite(v) && std::fabs(v) <= limit;
}

std::string format_coordinate(double v) {
	char buf[32];
	const auto r = std::to_chars(buf, buf + sizeof(buf), v, std::chars_format::fixed, 4);
	return r.ec == std::errc() ? std::string(buf, r.ptr) : std::string();
}

std::string encode(const std::string &text) {
	static const char hex[] = "0123456789ABCDEF";
	std::string out;
	for(const unsigned char c : text) {
		if((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
		   c == '-' || c == '.' || c == '_' || c == '~') {
			out += char(c);
		} else {
			out += '%';
			out += hex[c >> 4];
			out += hex[c & 15];
		}
	}
	return out;
}

/* the request, with every limit curl offers: nothing here may hang or grow without end */
std::vector<std::string> curl(const std::string &url) {
	return {"curl", "--silent", "--show-error", "--fail", "--max-time", "20", "--max-filesize", "60000",
	        "--proto", "=https", "--", url};
}

bool https(const std::string &url) {
	return url.rfind("https://", 0) == 0;
}

/* a finite number of a plausible size */
bool number(const json &o, const char *key, double &out) {
	if(!o.is_object()) return false;
	const auto it = o.find(key);
	if(it == o.end() || !it->is_number()) return false;
	const double v = it->get<double>();
	if(!std::isfinite(v) || std::fabs(v) > 100000) return false;
	out = v;
	return true;
}

bool item(const json &o, const char *key, std::size_t i, double &out) {
	if(!o.is_object()) return false;
	const auto it = o.find(key);
	if(it == o.end() || !it->is_array() || i >= it->size() || !(*it)[i].is_number()) return false;
	const double v = (*it)[i].get<double>();
	if(!std::isfinite(v) || std::fabs(v) > 100000) return false;
	out = v;
	return true;
}

/* a text for one line of the screen: no control characters, not endless */
std::string text(const json &o, const char *key) {
	if(!o.is_object()) return "";
	const auto it = o.find(key);
	if(it == o.end() || !it->is_string()) return "";
	std::string s = it->get<std::string>();
	for(char &c : s)
		if(static_cast<unsigned char>(c) < 32 || c == 127) c = ' ';
	if(s.size() > 80) {
		std::size_t n = 80;
		while(n > 0 && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80) n--;
		s.resize(n);
	}
	return s;
}

}

bool Settings::has_place() const {
	return !place.empty() && coordinate(latitude, 90) && coordinate(longitude, 180);
}

std::string Place::label() const {
	std::string out = name;
	if(!region.empty() && region != name) out += ", " + region;
	if(!country.empty()) out += ", " + country;
	return out;
}

Sky sky_of(int code) {
	switch(code) {
		case 0:                                     return Sky::clear;
		case 1: case 2:                             return Sky::partly;
		case 3:                                     return Sky::overcast;
		case 45: case 48:                           return Sky::fog;
		case 51: case 53: case 55: case 56: case 57: return Sky::drizzle;
		case 61: case 63: case 65: case 66: case 67: return Sky::rain;
		case 80: case 81: case 82:                  return Sky::showers;
		case 71: case 73: case 75: case 77: case 85: case 86: return Sky::snow;
		case 95: case 96: case 99:                  return Sky::storm;
	}
	return Sky::unknown;
}

const char *icon_of(Sky sky, bool day) {
	switch(sky) {
		case Sky::clear:    return day ? "weather-clear" : "weather-clear-night";
		case Sky::partly:   return day ? "weather-few-clouds" : "weather-few-clouds-night";
		case Sky::overcast: return "weather-overcast";
		case Sky::fog:      return "weather-fog";
		case Sky::drizzle:  return "weather-showers-scattered";
		case Sky::rain:     return "weather-showers";
		case Sky::showers:  return "weather-showers-scattered";
		case Sky::snow:     return "weather-snow";
		case Sky::storm:    return "weather-storm";
		case Sky::unknown:  break;
	}
	return "";
}

Settings read_settings(const edelib::Db &db) {
	Settings s;
	if(!db.is_open()) return s;
	s.place = db.get("weather.place", "");
	s.latitude = db.get("weather.latitude", "");
	s.longitude = db.get("weather.longitude", "");
	s.units = db.get("weather.units", "");
	s.forecast_url = db.get("weather.forecast_url", "");
	s.search_url = db.get("weather.search_url", "");
	s.refresh_minutes = db.get_long("weather.refresh_minutes", 30);
	/* safeguard: the service limits the number of requests */
	if(s.refresh_minutes < 10) s.refresh_minutes = 10;
	if(s.refresh_minutes > 24 * 60) s.refresh_minutes = 24 * 60;
	return s;
}

bool write_place(edelib::Db &db, const Place &place) {
	return db.set("weather.place", place.name) && db.set("weather.latitude", place.latitude) &&
	       db.set("weather.longitude", place.longitude);
}

bool fahrenheit(const Settings &s) {
	if(s.units == "fahrenheit") return true;
	if(s.units == "celsius") return false;
#ifdef _NL_MEASUREMENT_MEASUREMENT
	/* 2 is the US system; only the first byte of the answer counts */
	const char *m = nl_langinfo(_NL_MEASUREMENT_MEASUREMENT);
	return m && m[0] == 2;
#else
	return false;
#endif
}

std::vector<std::string> forecast_command(const Settings &s) {
	if(!https(s.forecast_url) || !s.has_place()) return {};
	const bool f = fahrenheit(s);
	return curl(s.forecast_url + "?latitude=" + s.latitude + "&longitude=" + s.longitude +
	            "&current=temperature_2m,apparent_temperature,relative_humidity_2m,wind_speed_10m,weather_code,is_day"
	            "&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max"
	            "&timezone=auto&forecast_days=4" +
	            (f ? "&temperature_unit=fahrenheit&wind_speed_unit=mph" : ""));
}

std::vector<std::string> search_command(const Settings &s, const std::string &name, const std::string &language) {
	if(!https(s.search_url) || name.empty() || name.size() > 200) return {};
	return curl(s.search_url + "?name=" + encode(name) + "&count=20&format=json&language=" + encode(language));
}

std::optional<Forecast> parse_forecast(const std::string &body) {
	const json j = json::parse(body, nullptr, false);
	if(!j.is_object() || !j.contains("current")) return std::nullopt;
	const json &now = j["current"];
	Forecast f;
	double code = 0, v = 0;
	if(!number(now, "temperature_2m", f.temperature) || !number(now, "weather_code", code)) return std::nullopt;
	f.code = int(code);
	f.feels_like = number(now, "apparent_temperature", v) ? v : f.temperature;
	if(number(now, "wind_speed_10m", v)) f.wind = v;
	if(number(now, "relative_humidity_2m", v) && v >= 0 && v <= 100) f.humidity = int(std::lround(v));
	if(number(now, "is_day", v)) f.day = v != 0;

	const auto daily = j.find("daily");
	if(daily != j.end() && daily->is_object() && daily->contains("time") && (*daily)["time"].is_array()) {
		const json &time = (*daily)["time"];
		for(std::size_t i = 0; i < time.size() && i < 7; i++) {
			Day d;
			if(!time[i].is_string() || !item(*daily, "temperature_2m_max", i, d.max) ||
			   !item(*daily, "temperature_2m_min", i, d.min))
				continue;
			d.date = time[i].get<std::string>();
			if(item(*daily, "weather_code", i, v)) d.code = int(v);
			if(item(*daily, "precipitation_probability_max", i, v) && v >= 0 && v <= 100) d.rain = int(std::lround(v));
			f.days.push_back(d);
		}
	}
	return f;
}

std::optional<std::vector<Place>> parse_places(const std::string &body) {
	const json j = json::parse(body, nullptr, false);
	if(!j.is_object() || j.contains("error")) return std::nullopt;
	std::vector<Place> places;
	const auto results = j.find("results");
	if(results == j.end()) return places;
	if(!results->is_array()) return std::nullopt;
	for(const json &r : *results) {
		Place p;
		double lat = 0, lon = 0;
		p.name = text(r, "name");
		if(p.name.empty() || !number(r, "latitude", lat) || !number(r, "longitude", lon) ||
		   std::fabs(lat) > 90 || std::fabs(lon) > 180)
			continue;
		p.region = text(r, "admin1");
		p.country = text(r, "country");
		p.latitude = format_coordinate(lat);
		p.longitude = format_coordinate(lon);
		places.push_back(p);
		if(places.size() == 20) break;
	}
	return places;
}

std::string label_text(const std::string &text) {
	std::string out;
	for(const char c : text) {
		out += c;
		if(c == '@') out += '@';
	}
	return out;
}

}
