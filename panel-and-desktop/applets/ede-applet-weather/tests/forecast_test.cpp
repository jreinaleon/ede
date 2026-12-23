// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Forecast.h"

#include <cassert>
#include <cstdio>

#include <edelib/Db.h>

using namespace weather;

int main() {
	Settings s;
	s.forecast_url = "https://example.org/f";
	s.search_url = "https://example.org/s";
	s.units = "celsius";
	assert(!s.has_place() && forecast_command(s).empty());

	s.place = "Madrid";
	s.latitude = "40.4165";
	s.longitude = "-3.7026";
	assert(s.has_place());
	std::vector<std::string> c = forecast_command(s);
	assert(!c.empty() && c[0] == "curl");
	assert(c.back().find("latitude=40.4165&longitude=-3.7026") != std::string::npos);
	assert(c.back().find("fahrenheit") == std::string::npos);
	s.units = "fahrenheit";
	assert(forecast_command(s).back().find("temperature_unit=fahrenheit") != std::string::npos);

	/* values that must not reach the request */
	for(const char *bad : {"", "40,4", "40.4&x=1", "nan", "91"}) {
		Settings b = s;
		b.latitude = bad;
		assert(forecast_command(b).empty());
	}
	Settings plain = s;
	plain.forecast_url = "http://example.org/f";
	assert(forecast_command(plain).empty());

	c = search_command(s, "San Sebasti\xc3\xa1n&count=999", "es");
	assert(c.back().find("name=San%20Sebasti%C3%A1n%26count%3D999&count=20") != std::string::npos);
	assert(search_command(s, "", "es").empty());

	auto f = parse_forecast(R"({"current":{"temperature_2m":12.4,"apparent_temperature":10.1,
		"relative_humidity_2m":71,"wind_speed_10m":9.5,"weather_code":61,"is_day":0},
		"daily":{"time":["2026-12-23","2026-12-24"],"weather_code":[61,3],
		"temperature_2m_max":[14.0,null],"temperature_2m_min":[8.0,7.0],
		"precipitation_probability_max":[80,null]}})");
	assert(f && f->code == 61 && !f->day && f->humidity == 71);
	assert(f->days.size() == 1 && f->days[0].rain == 80); /* the day with no maximum is skipped */
	for(const char *bad : {"", "<html>", "[]", "{}", R"({"current":3})", R"({"current":{"temperature_2m":"12"}})"})
		assert(!parse_forecast(bad));

	auto p = parse_places(R"({"results":[{"name":"Madrid","admin1":"Madrid","country":"Spain",
		"latitude":40.4165,"longitude":-3.70256},{"name":"Nowhere","latitude":500,"longitude":0},
		{"name":"a\nb","latitude":1,"longitude":2}]})");
	assert(p && p->size() == 2);
	assert((*p)[0].label() == "Madrid, Spain" && (*p)[0].longitude == "-3.7026");
	assert((*p)[1].name == "a b");
	assert(parse_places("{}") && parse_places("{}")->empty());
	assert(!parse_places("nothing") && !parse_places(R"({"error":true})"));

	assert(label_text("a@b") == "a@@b");
	assert(sky_of(0) == Sky::clear && sky_of(96) == Sky::storm && sky_of(1234) == Sky::unknown);
	assert(std::string(icon_of(Sky::clear, false)) == "weather-clear-night");

	edelib::Db closed;
	assert(!read_settings(closed).has_place());

	puts("ok");
	return 0;
}
