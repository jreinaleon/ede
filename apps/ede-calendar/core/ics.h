// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Events of an iCalendar file (RFC 5545). Only what the calendar shows is interpreted; every
// other line and component of the file is kept as it is, so saving never loses data.
#ifndef EDE_CALENDAR_ICS_H
#define EDE_CALENDAR_ICS_H

#include <chrono>
#include <set>
#include <string>
#include <vector>

namespace cal {

using Day = std::chrono::sys_days;  // a calendar date; no time zone in it

enum class Repeat { None, Daily, Weekly, Monthly, Yearly, Other };

struct Event {
	std::string uid;
	std::string summary, location, description;
	Day start_day{}, end_day{};  // both inclusive, local time
	bool all_day = true;
	int start_min = 0, end_min = 0;  // minutes after midnight, local time
	Repeat repeat = Repeat::None;    // Other: a rule this program does not expand
	int interval = 1;
	int count = 0;             // 0: no limit by number
	bool has_until = false;
	Day until{};               // last day an occurrence may start
	std::set<int> weekdays;    // weekly: 0 = Monday ... 6 = Sunday; empty: that of the start
	std::set<Day> excluded;    // EXDATE

	// Lines of the VEVENT this program does not write itself (kept as read)
	std::vector<std::string> extra;
	std::string rrule;  // the rule as read; written back while repeat is Other

	// True if an occurrence starts on day d.
	bool starts_on(Day d) const;
	// True if an occurrence covers day d (multi-day events).
	bool covers(Day d) const;
};

class Calendar {
public:
	std::vector<Event> events;

	// Replaces the content with the text of a file. False if it is not an iCalendar file.
	bool parse(const std::string &text);
	std::string serialize() const;

	// Reads a file; a file that does not exist is an empty calendar.
	bool load(const std::string &path, std::string &error);
	// Writes atomically (temporary file and rename).
	bool save(const std::string &path, std::string &error) const;

	// Adds the events of another calendar; one with the same UID replaces the old one.
	// Returns how many events were added or replaced.
	int merge(const Calendar &other);

	// Events that cover day d, all day ones first, then by start time.
	std::vector<std::size_t> on(Day d) const;

private:
	std::vector<std::string> head_, other_;  // calendar properties and other components
};

std::string new_uid();
std::string format_date(Day d);   // YYYY-MM-DD
bool parse_date(const std::string &s, Day &out);
std::string format_time(int minutes);  // HH:MM
bool parse_time(const std::string &s, int &minutes);

}  // namespace cal

#endif
