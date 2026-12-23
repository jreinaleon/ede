// SPDX-License-Identifier: GPL-2.0-or-later
// See ipc_parse.h.

#include "ipc_parse.h"

#include <string.h>

static bool is_control(unsigned char c)
{
	return c < 0x20 || c == 0x7f;
}

// Keys are lower case except for the name of an output inside them (`output.eDP-1.scale`);
// output names are also taken with this set.
static bool name_char_key(unsigned char c)
{
	return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
		c == '_' || c == '.' || c == '-';
}

static bool name_char_combo(unsigned char c)
{
	return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
		c == '_' || c == '+';
}

static bool name_char_action(unsigned char c)
{
	return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-';
}

// A cursor over the line: `p` .. `end`.
struct scan {
	const char *p;
	const char *end;
};

static void skip_spaces(struct scan *s)
{
	while (s->p < s->end && *s->p == ' ') {
		s->p++;
	}
}

// Takes the next word (up to a space) into `out`, checking its characters and its length.
static const char *take_word(struct scan *s, char *out, size_t max, bool (*valid)(unsigned char),
	const char *what_missing, const char *what_bad)
{
	skip_spaces(s);
	const char *start = s->p;
	while (s->p < s->end && *s->p != ' ') {
		if (!valid((unsigned char)*s->p)) {
			return what_bad;
		}
		s->p++;
	}
	size_t length = (size_t)(s->p - start);
	if (length == 0) {
		return what_missing;
	}
	if (length > max) {
		return what_bad;
	}
	memcpy(out, start, length);
	out[length] = '\0';
	return nullptr;
}

// The rest of the line, without spaces at either end.
static const char *take_rest(struct scan *s, char *out, size_t max)
{
	skip_spaces(s);
	const char *end = s->end;
	while (end > s->p && end[-1] == ' ') {
		end--;
	}
	size_t length = (size_t)(end - s->p);
	if (length > max) {
		return "text too long";
	}
	memcpy(out, s->p, length);
	out[length] = '\0';
	s->p = s->end;
	return nullptr;
}

const char *ipc_parse_line(const char *line, size_t len, struct ipc_command *command)
{
	*command = (struct ipc_command){};
	if (len > IPC_LINE_MAX) {
		return "line too long";
	}
	for (size_t i = 0; i < len; i++) {
		if (is_control((unsigned char)line[i])) {
			return "control character";
		}
	}

	struct scan s = {line, line + len};
	char word[16]; // the longest command is output-remove
	skip_spaces(&s);
	const char *start = s.p;
	while (s.p < s.end && *s.p != ' ') {
		s.p++;
	}
	size_t word_length = (size_t)(s.p - start);
	if (word_length == 0) {
		return "empty command";
	}
	if (word_length >= sizeof(word)) {
		return "unknown command";
	}
	memcpy(word, start, word_length);
	word[word_length] = '\0';

	const char *reason = nullptr;
	if (strcmp(word, "set") == 0) {
		command->type = IPC_SET;
		reason = take_word(&s, command->name, IPC_NAME_MAX, name_char_key, "missing key", "bad key");
		if (reason == nullptr) {
			reason = take_rest(&s, command->text, IPC_TEXT_MAX);
		}
	} else if (strcmp(word, "bind") == 0) {
		command->type = IPC_BIND;
		reason = take_word(&s, command->name, IPC_NAME_MAX, name_char_combo, "missing combo", "bad combo");
		if (reason == nullptr) {
			reason = take_word(&s, command->action, IPC_ACTION_MAX, name_char_action,
				"missing action", "bad action");
		}
		if (reason == nullptr) {
			reason = take_rest(&s, command->text, IPC_TEXT_MAX);
		}
	} else if (strcmp(word, "unbind") == 0) {
		command->type = IPC_UNBIND;
		reason = take_word(&s, command->name, IPC_NAME_MAX, name_char_combo, "missing combo", "bad combo");
		if (reason == nullptr) {
			skip_spaces(&s);
			if (s.p != s.end) {
				reason = "unexpected text";
			}
		}
	} else if (strcmp(word, "output-remove") == 0) {
		command->type = IPC_OUTPUT_REMOVE;
		reason = take_word(&s, command->name, IPC_NAME_MAX, name_char_key, "missing output", "bad output");
		if (reason == nullptr) {
			skip_spaces(&s);
			if (s.p != s.end) {
				reason = "unexpected text";
			}
		}
	} else if (strcmp(word, "windows") == 0) {
		command->type = IPC_WINDOWS;
		skip_spaces(&s);
		if (s.p != s.end) {
			reason = "unexpected text";
		}
	} else if (strcmp(word, "ready") == 0 || strcmp(word, "exit") == 0 || strcmp(word, "output-add") == 0) {
		command->type = word[0] == 'r' ? IPC_READY : word[0] == 'e' ? IPC_EXIT : IPC_OUTPUT_ADD;
		skip_spaces(&s);
		if (s.p != s.end) {
			reason = "unexpected text";
		}
	} else {
		reason = "unknown command";
	}
	if (reason != nullptr) {
		*command = (struct ipc_command){};
	}
	return reason;
}

void ipc_framer_feed(struct ipc_framer *framer, const char *data, size_t size,
	ipc_line_fn callback, void *user)
{
	for (size_t i = 0; i < size; i++) {
		char c = data[i];
		if (c == '\n') {
			bool keep_going;
			if (framer->discarding) {
				keep_going = callback(user, nullptr, 0);
			} else {
				size_t length = framer->length;
				if (length > 0 && framer->buffer[length - 1] == '\r') {
					length--;
				}
				keep_going = length > IPC_LINE_MAX ? callback(user, nullptr, 0)
					: callback(user, framer->buffer, length);
			}
			framer->length = 0;
			framer->discarding = false;
			if (!keep_going) {
				return;
			}
		} else if (!framer->discarding) {
			if (framer->length >= IPC_LINE_MAX + 1) {
				// Not even a line of the maximum size plus its "\r" fits: too long.
				framer->discarding = true;
				framer->length = 0;
			} else {
				framer->buffer[framer->length++] = c;
			}
		}
	}
}

int ipc_split_args(char *text, char **argv, int max)
{
	int count = 0;
	char *r = text;
	char *w = text;
	argv[0] = nullptr;
	for (;;) {
		while (*r == ' ') {
			r++;
		}
		if (*r == '\0') {
			break;
		}
		if (count >= max) {
			argv[0] = nullptr;
			return -1;
		}
		argv[count++] = w;
		while (*r != '\0' && *r != ' ') {
			if (*r == '"' || *r == '\'') {
				char quote = *r++;
				while (*r != '\0' && *r != quote) {
					*w++ = *r++;
				}
				if (*r == '\0') {
					argv[0] = nullptr;
					return -1;
				}
				r++;
			} else {
				*w++ = *r++;
			}
		}
		bool at_end = *r == '\0';
		*w++ = '\0';
		if (at_end) {
			break;
		}
		r++;
	}
	argv[count] = nullptr;
	return count;
}
