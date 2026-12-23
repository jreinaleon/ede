// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// What is done with no window: the alarms and timers, when each one is due and the file that
// keeps them, shared by the window, the background program and the windows that ring.

#pragma once

#include <ctime>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace alarms {

// Safeguards
constexpr std::size_t MAX_ITEMS = 200;                 // of each kind
constexpr std::size_t MAX_LABEL = 200;                 // bytes
constexpr int MAX_DURATION = 100 * 3600 - 1;           // of a timer, in seconds
constexpr int MAX_SNOOZE = 120;                        // minutes
constexpr std::time_t LATE = 10 * 60;                  // later than this, it was missed
constexpr unsigned ALL_DAYS = 0x7f;

struct Alarm {
	unsigned id = 0;
	bool enabled = true;
	int hour = 7, minute = 0;  // local time
	unsigned days = 0;         // bit 0 = Sunday ... bit 6 = Saturday; 0 = only once
	std::time_t next = 0;      // when it rings next; 0 = not set
	std::time_t snooze = 0;    // rings again then; 0 = not snoozed
	std::string label;
};

struct Timer {
	unsigned id = 0;
	int duration = 300;   // seconds
	std::time_t end = 0;  // running: when it ends
	int remaining = 0;    // paused: what is left
	std::string label;

	bool running() const { return end != 0; }
	bool paused() const { return end == 0 && remaining > 0; }
	// seconds left (the whole duration if stopped)
	int left(std::time_t now) const;
	void start(std::time_t now);
	void pause(std::time_t now);
	void reset() { end = 0, remaining = 0; }
};

struct Book {
	std::vector<Alarm> alarms;
	std::vector<Timer> timers;
	int snooze_minutes = 10;
	unsigned next_id = 1;

	Alarm *alarm(unsigned id);
	Timer *timer(unsigned id);
	void remove_alarm(unsigned id);
	void remove_timer(unsigned id);
};

// A line that cannot be understood is skipped; values are brought into range
Book parse(std::string_view text);
std::string serialize(const Book &book);

// Valid UTF-8 of one line, no longer than MAX_LABEL
std::string clean_label(std::string_view text);

// The first time after `after` when the local clock says hour:minute on one of the days
// (any day if days is 0)
std::time_t next_occurrence(int hour, int minute, unsigned days, std::time_t after);

// Switches an alarm on from now (or off)
void set_enabled(Alarm &alarm, bool enabled, std::time_t now);
void snooze(Alarm &alarm, int minutes, std::time_t now);

struct Due {
	bool is_timer;
	unsigned id;
	std::time_t when;  // when it should have rung
	bool missed;       // too long ago to ring
};

// What has to ring now; the book is updated so that it does not ring twice. It also sets the
// times again after a change of the clock or of the time zone.
std::vector<Due> advance(Book &book, std::time_t now);

// The earliest time something will be due, 0 if nothing is pending
std::time_t earliest(const Book &book);

// "1:02:03" or "02:03"
std::string format_duration(int seconds);

// The file of the alarms: $XDG_CONFIG_HOME/ede-alarms/alarms, else under ~/.config
std::string book_path(const std::string &home, const std::string &config_home);

Book load(const std::string &path);

// Reads, changes and writes the file while no other program of ours does. It is written only
// if something changed. False if it could not be read or written; the change is then lost.
bool update(const std::string &path, const std::function<void(Book &)> &change);

}
