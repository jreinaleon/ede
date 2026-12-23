// SPDX-License-Identifier: GPL-2.0-or-later
// IPC text protocol (docs/08-compositor.md, section 6): line framing, command parser and
// the splitter of `exec` arguments. Pure C with no wlroots or wayland, so that it can be
// tested and fuzzed on its own. Everything that arrives here is untrusted.
#pragma once

#include <stdbool.h>
#include <stddef.h>

// A line has at most this many bytes without its newline; longer ones are dropped whole.
constexpr size_t IPC_LINE_MAX = 1024;
constexpr size_t IPC_NAME_MAX = 128;   // setting key or key combination
constexpr size_t IPC_ACTION_MAX = 64;
constexpr size_t IPC_TEXT_MAX = 1024;  // setting value or action argument
constexpr int IPC_ARGS_MAX = 32;       // words of an `exec` argument

enum ipc_type {
	IPC_SET,    // set KEY [VALUE]
	IPC_BIND,   // bind COMBO ACTION [ARG]
	IPC_UNBIND, // unbind COMBO
	IPC_READY,  // ready
	IPC_WINDOWS, // windows (the rectangles of the windows on screen)
	IPC_EXIT,   // exit
	IPC_OUTPUT_ADD,    // output-add (tests only: a headless output comes)
	IPC_OUTPUT_REMOVE, // output-remove NAME (tests only: it goes)
};

struct ipc_command {
	enum ipc_type type;
	char name[IPC_NAME_MAX + 1];     // key (set), combo (bind, unbind) or output name
	char action[IPC_ACTION_MAX + 1]; // bind
	char text[IPC_TEXT_MAX + 1];     // value (set) or argument (bind)
};

// Parses one line (no newline; not necessarily NUL-terminated). Returns nullptr and fills
// `command`, or the reason to send back after `error `. Never reads outside `line[0..len)`.
const char *ipc_parse_line(const char *line, size_t len, struct ipc_command *command);

// Cuts a byte stream into lines. Feed it whatever `read` returned.
struct ipc_framer {
	char buffer[IPC_LINE_MAX + 1]; // room for the "\r" of a line of the maximum size
	size_t length;
	bool discarding; // the current line was too long: skip it up to its newline
};

// Called once per line. `line` is nullptr when the line was too long (and was dropped).
// Return false to stop feeding (the connection is being closed).
typedef bool (*ipc_line_fn)(void *user, const char *line, size_t length);

void ipc_framer_feed(struct ipc_framer *framer, const char *data, size_t size,
	ipc_line_fn callback, void *user);

// Splits `text` (NUL-terminated, modified in place) into words for execvp: spaces separate,
// "..." and '...' group, no escapes, no expansions. `argv` needs room for `max` + 1 pointers;
// the list ends with nullptr. Returns the number of words, or -1 for an unclosed quote or
// too many words.
int ipc_split_args(char *text, char **argv, int max);
