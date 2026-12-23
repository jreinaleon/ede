// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// ede-alarms: alarms and timers. The window edits them; "--watch", started by the session,
// waits for them and starts "--ring" for each one that is due.

#include <edelib/Nls.h>
#include <config.h>

#include "alarms.h"
#include "programs.h"

#include <edelib/ClockFormat.h>
#include <edelib/Db.h>
#include <edelib/Ede.h>

#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <cstring>

std::string the_book() {
	const char *home = std::getenv("HOME");
	const char *config = std::getenv("XDG_CONFIG_HOME");
	return alarms::book_path(home ? home : "", config ? config : "");
}

bool clock_24h() {
	static const bool h24 = [] {
		edelib::Db db;
		return db.open_default() ? edelib::clock_24_hours(db) : edelib::clock_locale_24_hours();
	}();
	return h24;
}

std::string clock_time(std::time_t when) {
	std::tm local{};
	localtime_r(&when, &local);
	char text[64];
	if (std::strftime(text, sizeof(text), edelib::clock_time_format(clock_24h(), false), &local) == 0) return {};
	return text;
}

namespace {

template <typename T> bool number(const char *text, T &out) {
	const char *end = text + std::strlen(text);
	const auto result = std::from_chars(text, end, out);
	return result.ec == std::errc() && result.ptr == end && end != text;
}

void usage() {
	std::printf("%s\n", _("Usage: ede-alarms [--watch]"));
	std::printf("%s\n", _("Alarms and timers. With --watch it stays in the background and rings them;"));
	std::printf("%s\n", _("the session starts it."));
}

}

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-alarms");

	if (argc == 1) return run_window(argc, argv);
	if (argc == 2 && std::strcmp(argv[1], "--watch") == 0) return run_watch();
	// used by --watch: --ring alarm|timer ID WHEN [missed]
	if ((argc == 5 || argc == 6) && std::strcmp(argv[1], "--ring") == 0) {
		const bool timer = std::strcmp(argv[2], "timer") == 0;
		unsigned id = 0;
		long long when = 0;
		if ((timer || std::strcmp(argv[2], "alarm") == 0) && number(argv[3], id) && number(argv[4], when))
			return run_ring(timer, id, std::time_t(when), argc == 6 && std::strcmp(argv[5], "missed") == 0);
	}
	usage();
	return argc == 2 && std::strcmp(argv[1], "--help") == 0 ? 0 : 1;
}
