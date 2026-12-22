// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "ics.h"

#include <cstdio>
#include <cstdlib>
#include <unistd.h>

using namespace cal;

static int failed = 0;
#define CHECK(c) \
	do { \
		if (!(c)) { \
			std::printf("FAIL line %d: %s\n", __LINE__, #c); \
			failed++; \
		} \
	} while (0)

static Day D(const char *s) {
	Day d{};
	if (!parse_date(s, d)) std::abort();
	return d;
}

static Event only(const std::string &body) {
	Calendar c;
	CHECK(c.parse("BEGIN:VCALENDAR\r\nBEGIN:VEVENT\r\n" + body + "END:VEVENT\r\nEND:VCALENDAR\r\n"));
	CHECK(c.events.size() == 1);
	return c.events.empty() ? Event{} : c.events[0];
}

int main() {
	setenv("TZ", "Europe/Madrid", 1);
	tzset();

	Day d;
	int m;
	CHECK(!parse_date("2026-02-30", d));
	CHECK(!parse_date("2026-02-01x", d));
	CHECK(parse_time("09:05", m) && m == 545);
	CHECK(!parse_time("24:00", m));

	// all day events: the end is exclusive
	Event e = only("SUMMARY:Trip\\, two days\r\nDTSTART;VALUE=DATE:20261224\r\nDTEND;VALUE=DATE:20261226\r\n");
	CHECK(e.summary == "Trip, two days" && e.all_day);
	CHECK(e.covers(D("2026-12-24")) && e.covers(D("2026-12-25")) && !e.covers(D("2026-12-26")));

	// UTC and named zones are shown in local time (Madrid: +1 in December)
	e = only("DTSTART:20261231T233000Z\r\n");
	CHECK(e.start_day == D("2027-01-01") && e.start_min == 30);
	e = only("DTSTART;TZID=America/New_York:20261222T090000\r\nDURATION:PT1H30M\r\n");
	CHECK(e.start_min == 15 * 60 && e.end_min == 16 * 60 + 30);

	// weekly on two days, five times, one excluded
	e = only("DTSTART:20261222T100000\r\nRRULE:FREQ=WEEKLY;BYDAY=TU,TH;COUNT=5\r\nEXDATE:20261224T100000\r\n");
	CHECK(e.repeat == Repeat::Weekly);
	CHECK(e.starts_on(D("2026-12-22")) && !e.starts_on(D("2026-12-24")) && e.starts_on(D("2026-12-29")));
	CHECK(e.starts_on(D("2027-01-05")) && !e.starts_on(D("2027-01-07")) && !e.starts_on(D("2026-12-23")));
	// a count that starts in the middle of a week
	e = only("DTSTART;VALUE=DATE:20261224\r\nRRULE:FREQ=WEEKLY;BYDAY=TU,TH;COUNT=2\r\n");
	CHECK(e.starts_on(D("2026-12-24")) && e.starts_on(D("2026-12-29")) && !e.starts_on(D("2026-12-31")));

	e = only("DTSTART;VALUE=DATE:20260131\r\nRRULE:FREQ=MONTHLY;COUNT=3\r\n");
	CHECK(e.starts_on(D("2026-03-31")) && e.starts_on(D("2026-05-31")) && !e.starts_on(D("2026-07-31")));
	e = only("DTSTART;VALUE=DATE:20240229\r\nRRULE:FREQ=YEARLY\r\n");
	CHECK(e.starts_on(D("2028-02-29")) && !e.starts_on(D("2026-02-28")));
	e = only("DTSTART;VALUE=DATE:20261201\r\nRRULE:FREQ=DAILY;INTERVAL=3;UNTIL=20261207\r\n");
	CHECK(e.starts_on(D("2026-12-07")) && !e.starts_on(D("2026-12-10")) && !e.starts_on(D("2026-12-02")));

	// a rule that is not expanded is kept
	e = only("DTSTART;VALUE=DATE:20261201\r\nRRULE:FREQ=MONTHLY;BYDAY=2TU\r\n");
	CHECK(e.repeat == Repeat::Other && e.starts_on(D("2026-12-01")) && !e.starts_on(D("2027-01-01")));

	// what is not understood survives a save
	Calendar c;
	CHECK(c.parse("BEGIN:VCALENDAR\nVERSION:2.0\nBEGIN:VTODO\nSUMMARY:task\nEND:VTODO\nBEGIN:VEVENT\nUID:1\n"
	              "DTSTART:20261222T100000\nRRULE:FREQ=MONTHLY;BYDAY=2TU\nX-COLOR:red\nBEGIN:VALARM\nTRIGGER:-PT5M\n"
	              "END:VALARM\nSUMMARY:A\\nB with a very long line that has to be folded because it is longer than seventy five "
	              "bytes \u00f1\u00f1\u00f1\u00f1\u00f1\u00f1\u00f1\u00f1\u00f1\u00f1\u00f1\u00f1\u00f1\u00f1\u00f1\u00f1\u00f1\u00f1\u00f1\u00f1\u00f1\nEND:VEVENT\nEND:VCALENDAR\n"));
	const std::string text = c.serialize();
	for (const char *s : {"BEGIN:VTODO", "SUMMARY:task", "X-COLOR:red", "TRIGGER:-PT5M", "FREQ=MONTHLY;BYDAY=2TU"})
		CHECK(text.find(s) != std::string::npos);
	Calendar again;
	CHECK(again.parse(text));
	CHECK(again.events.size() == 1 && again.events[0].summary == c.events[0].summary);

	// merge by UID, order within a day, files
	Calendar other;
	Event x;
	x.uid = "1";
	x.summary = "replaced";
	x.start_day = x.end_day = D("2026-12-22");
	other.events.push_back(x);
	x.uid = "2";
	x.all_day = false;
	x.start_min = x.end_min = 60;
	other.events.push_back(x);
	CHECK(c.merge(other) == 2 && c.events.size() == 2);
	const auto on = c.on(D("2026-12-22"));
	CHECK(on.size() == 2 && c.events[on[0]].uid == "1");

	char dir[] = "/tmp/ede-calendar-test.XXXXXX";
	CHECK(mkdtemp(dir));
	const std::string path = std::string(dir) + "/sub/calendar.ics";
	std::string err;
	CHECK(again.load(path, err) && again.events.empty());
	CHECK(c.save(path, err));
	CHECK(again.load(path, err) && again.events.size() == 2);
	CHECK(!again.parse("not a calendar"));
	std::remove(path.c_str());
	rmdir((std::string(dir) + "/sub").c_str());
	rmdir(dir);

	std::printf("%s\n", failed ? "FAILED" : "OK");
	return failed != 0;
}
