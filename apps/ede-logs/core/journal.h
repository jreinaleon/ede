// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// What the journal of systemd says, read through journalctl -o json. No window here: the
// arguments and the parser are plain functions and the reader only runs a program, so all of
// it is tested by itself.

#ifndef EDE_LOGS_JOURNAL_H
#define EDE_LOGS_JOURNAL_H

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <sys/types.h>
#include <utility>
#include <vector>

namespace logs {

enum class Boot { Current, Previous, All };
enum class Source { All, System, User, Kernel };

struct Query {
	Boot boot = Boot::Current;
	Source source = Source::All;
	int priority = 7;     // the least important level shown: 3 errors, 4 warnings, 7 all
	std::string program;  // only this one (SYSLOG_IDENTIFIER); empty: all
	std::string search;   // text in the message, upper and lower case alike
	bool follow = false;
	long limit = 5000;    // the newest messages asked for
	// Not 0: everything written since this time, in microseconds, and then what arrives (with
	// follow). The search is left to matches(): journalctl 255 shows nothing when it follows
	// and searches at once.
	std::int64_t since = 0;
};

struct Entry {
	std::int64_t time = 0;   // microseconds since 1970
	int priority = 6;        // 0 emergency ... 7 debug
	std::string program;     // who wrote it
	std::string identifier;  // SYSLOG_IDENTIFIER, to filter by program; may be empty
	std::string message;     // one or more lines, safe to draw
	std::string raw;         // the line of journalctl, for the details
	std::string cursor;      // the name of the entry in the journal
};

// The arguments of journalctl for a query (without the name of the program)
std::vector<std::string> arguments(const Query &query);

// Whether the message has the text, upper and lower case alike
bool matches(std::string_view message, std::string_view search);

// The text as a regular expression that matches itself
std::string escape_regex(std::string_view text);

// Text from outside made safe: valid UTF-8, no terminal colours nor other control characters
// (line breaks and tabs stay)
std::string printable(std::string_view text);

// One line of the output; nothing if it is not an entry
std::optional<Entry> parse_entry(std::string_view line);

// Every field of the line, in alphabetical order
std::vector<std::pair<std::string, std::string>> fields(std::string_view line);

// A program running, read without blocking. No shell: the arguments go as they are.
class Reader {
public:
	Reader() = default;
	Reader(const Reader &) = delete;
	Reader &operator=(const Reader &) = delete;
	~Reader() { stop(); }

	// false: it could not be started, errno says why
	bool start(const std::string &program, const std::vector<std::string> &args);
	void stop();

	int out() const { return out_; }  // -1 once closed
	int err() const { return err_; }

	// The complete lines that have arrived, at most some hundreds of KiB at a time.
	// false: the output has ended.
	bool read_lines(std::vector<std::string> &lines);
	// What it said on the error output so far (its first KiBs)
	const std::string &errors();
	// After the end: the exit status, or -1. Waits for the program.
	int finish();

private:
	int out_ = -1, err_ = -1;
	pid_t pid_ = -1;
	std::string partial_, errors_;
	bool skipping_ = false;  // inside a line too long to keep
};

}  // namespace logs

#endif
