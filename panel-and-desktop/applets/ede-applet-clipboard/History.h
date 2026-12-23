// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * The clipboard history of cliphist, without the widgets: reading its list, the text of a menu
 * entry, running programs and the two watchers that record what is copied.
 */
#ifndef EDE_CLIPBOARD_HISTORY_H
#define EDE_CLIPBOARD_HISTORY_H

#include <chrono>
#include <string>
#include <string_view>
#include <sys/types.h>
#include <vector>

namespace edclip {

struct Entry {
	std::string id;          /* what `cliphist decode` takes */
	std::string preview;     /* one line of text; empty for a picture */
	std::string image;       /* format of a picture ("png"...), empty for text */
	std::string size;        /* of a picture: "12 KiB" */
	std::string dimensions;  /* of a picture: "640x480" */
};

/* the output of `cliphist list` (newest first), at most `max` entries */
std::vector<Entry> parse_list(std::string_view output, size_t max);

/* valid UTF-8 without control characters, at most `chars` characters ("..." when it is cut) */
std::string shorten(std::string_view text, size_t chars);

/* doubles '&' and '@', which FLTK reads as markup */
std::string escape_label(std::string_view text);

/* true if `name` is a program of the PATH */
bool in_path(const char *name);

/*
 * Runs a program with no shell. `input` goes to its stdin. With `output`, its stdout is collected
 * (else discarded: wl-copy leaves a child behind that would keep a pipe open). False if it did
 * not start, failed, wrote more than 64 MiB or did not end in time (it is then killed).
 */
bool run(const std::vector<std::string> &args, std::string_view input = {},
         std::string *output = nullptr,
         std::chrono::milliseconds timeout = std::chrono::seconds(3));

/* a program that runs as long as this object: it also dies if this process dies */
class Child {
	pid_t pid = -1;
public:
	Child() = default;
	Child(const Child &) = delete;
	Child &operator=(const Child &) = delete;
	~Child() { stop(); }
	bool start(const std::vector<std::string> &args);
	bool running(); /* reaps it if it ended */
	void stop();
};

}
#endif
