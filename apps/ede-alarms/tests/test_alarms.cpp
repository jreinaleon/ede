// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "alarms.h"

#include <cstdio>
#include <cstdlib>
#include <unistd.h>

using namespace alarms;

static int failures;

#define CHECK(x) \
	do { \
		if (!(x)) std::printf("line %d: %s\n", __LINE__, #x), failures++; \
	} while (0)

static std::time_t at(int year, int month, int day, int hour, int minute) {
	std::tm t{};
	t.tm_year = year - 1900, t.tm_mon = month - 1, t.tm_mday = day, t.tm_hour = hour, t.tm_min = minute;
	t.tm_isdst = -1;
	return std::mktime(&t);
}

int main() {
	setenv("TZ", "Europe/Madrid", 1);
	tzset();

	// 2026-12-23 is a Wednesday
	const std::time_t now = at(2026, 12, 23, 12, 0);
	CHECK(next_occurrence(13, 0, 0, now) == at(2026, 12, 23, 13, 0));
	CHECK(next_occurrence(12, 0, 0, now) == at(2026, 12, 24, 12, 0));
	CHECK(next_occurrence(7, 30, 0, now) == at(2026, 12, 24, 7, 30));
	CHECK(next_occurrence(13, 0, 1u << 3, now) == at(2026, 12, 23, 13, 0));
	CHECK(next_occurrence(11, 0, 1u << 3, now) == at(2026, 12, 30, 11, 0));
	CHECK(next_occurrence(11, 0, 1u << 1, now) == at(2026, 12, 28, 11, 0));
	// over a change of hour the local time stays
	CHECK(next_occurrence(7, 0, 0, at(2026, 3, 28, 12, 0)) == at(2026, 3, 29, 7, 0));
	// an hour that does not exist that day still rings, once
	const std::time_t gap = next_occurrence(2, 30, 0, at(2026, 3, 29, 0, 0));
	CHECK(gap > at(2026, 3, 29, 0, 0) && gap < at(2026, 3, 29, 4, 0));

	Book book;
	book.alarms.push_back({1, true, 13, 0, 0, 0, 0, "once"});
	book.alarms.push_back({2, true, 13, 0, ALL_DAYS, 0, 0, "daily"});
	book.timers.push_back({3, 60, 0, 0, "tea"});
	CHECK(advance(book, now).empty());
	CHECK(book.alarms[0].next == at(2026, 12, 23, 13, 0));
	CHECK(earliest(book) == at(2026, 12, 23, 13, 0));

	Timer &timer = book.timers[0];
	timer.start(now);
	CHECK(timer.running() && timer.left(now + 20) == 40);
	timer.pause(now + 20);
	CHECK(timer.paused() && timer.left(now + 500) == 40);
	timer.start(now + 100);
	CHECK(timer.end == now + 140 && earliest(book) == now + 140);
	std::vector<Due> due = advance(book, now + 140);
	CHECK(due.size() == 1 && due[0].is_timer && due[0].id == 3 && !due[0].missed);
	CHECK(!timer.running() && !timer.paused() && timer.left(now) == 60);

	due = advance(book, at(2026, 12, 23, 13, 0));
	CHECK(due.size() == 2 && !due[0].missed && !due[1].missed);
	CHECK(!book.alarms[0].enabled && book.alarms[1].next == at(2026, 12, 24, 13, 0));
	CHECK(advance(book, at(2026, 12, 23, 13, 0)).empty());

	snooze(book.alarms[0], 10, at(2026, 12, 23, 13, 1));
	due = advance(book, at(2026, 12, 23, 13, 11));
	CHECK(due.size() == 1 && due[0].id == 1);

	// the computer was off
	due = advance(book, at(2026, 12, 25, 9, 0));
	CHECK(due.size() == 1 && due[0].id == 2 && due[0].missed);
	CHECK(book.alarms[1].next == at(2026, 12, 25, 13, 0));

	// the clock set back: the next time follows
	advance(book, at(2026, 12, 20, 9, 0));
	CHECK(book.alarms[1].next == at(2026, 12, 20, 13, 0));

	book.snooze_minutes = 5;
	const Book again = parse(serialize(book));
	CHECK(serialize(again) == serialize(book) && again.next_id == 4 && again.snooze_minutes == 5);

	CHECK(clean_label("a\tb\nc") == "a b c");
	CHECK(clean_label("\xff\xc3\xa9") == "?\xc3\xa9");
	CHECK(clean_label(std::string(199, 'x') + "\xc3\xa9").size() == 199);

	const Book bad = parse("alarm\t1\t1\t24\t0\t0\t0\t0\tx\nalarm\t-1\t1\t2\t0\t0\t0\t0\tx\ntimer\t2\t0\t0\t0\tx\n"
	                       "rubbish\n\ntimer\t2\t999999999\t0\t999999999\tbig\nalarm\t1\t1\t2\t3\n");
	CHECK(bad.alarms.empty() && bad.timers.size() == 1 && bad.timers[0].duration == MAX_DURATION);

	CHECK(format_duration(5) == "00:05" && format_duration(3723) == "1:02:03");
	CHECK(book_path("/h", "") == "/h/.config/ede-alarms/alarms");
	CHECK(book_path("/h", "/c") == "/c/ede-alarms/alarms");

	char dir[] = "/tmp/ede-alarms-test.XXXXXX";
	CHECK(mkdtemp(dir));
	const std::string path = book_path(dir, "");
	CHECK(load(path).alarms.empty());
	CHECK(update(path, [](Book &b) { b.alarms.push_back({b.next_id++, true, 8, 0, 0, 0, 0, "x"}); }));
	CHECK(load(path).alarms.size() == 1);
	CHECK(update(path, [](Book &b) { b.remove_alarm(1); }));
	CHECK(load(path).alarms.empty());
	unlink(path.c_str());
	unlink((path + ".lock").c_str());
	rmdir((std::string(dir) + "/.config/ede-alarms").c_str());
	rmdir((std::string(dir) + "/.config").c_str());
	rmdir(dir);

	return failures ? 1 : 0;
}
