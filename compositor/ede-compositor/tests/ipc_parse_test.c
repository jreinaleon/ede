// SPDX-License-Identifier: GPL-2.0-or-later
// Unit tests and a fuzz smoke test of the IPC parser (ipc_parse.c).
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/ipc_parse.h"

int ede_fuzz_one(const uint8_t *data, size_t size);

static int failures;

#define CHECK(condition) \
	do { \
		if (!(condition)) { \
			fprintf(stderr, "%s:%d: FAIL: %s\n", __FILE__, __LINE__, #condition); \
			failures++; \
		} \
	} while (0)

static const char *parse(const char *text, struct ipc_command *command)
{
	return ipc_parse_line(text, strlen(text), command);
}

static void test_commands(void)
{
	struct ipc_command c;
	CHECK(parse("set keyboard.layout es", &c) == nullptr);
	CHECK(c.type == IPC_SET && strcmp(c.name, "keyboard.layout") == 0 && strcmp(c.text, "es") == 0);
	CHECK(parse("set  keyboard.options   grp:alt_shift_toggle,ctrl:nocaps  ", &c) == nullptr);
	CHECK(strcmp(c.text, "grp:alt_shift_toggle,ctrl:nocaps") == 0);
	CHECK(parse("set keyboard.variant", &c) == nullptr && c.text[0] == '\0'); // empty value
	CHECK(parse("bind Ctrl+Alt+F1 switch-vt 1", &c) == nullptr);
	CHECK(c.type == IPC_BIND && strcmp(c.name, "Ctrl+Alt+F1") == 0 && strcmp(c.action, "switch-vt") == 0 &&
		strcmp(c.text, "1") == 0);
	CHECK(parse("bind Super+T exec foot --title \"a b\"", &c) == nullptr);
	CHECK(strcmp(c.text, "foot --title \"a b\"") == 0);
	CHECK(parse("bind Alt+Button1 move-window", &c) == nullptr && c.text[0] == '\0');
	CHECK(parse("unbind Alt+Button1", &c) == nullptr && c.type == IPC_UNBIND);
	CHECK(parse("ready", &c) == nullptr && c.type == IPC_READY);
	CHECK(parse("exit", &c) == nullptr && c.type == IPC_EXIT);
	CHECK(parse("set output.eDP-1.scale 2", &c) == nullptr && strcmp(c.name, "output.eDP-1.scale") == 0);
	CHECK(parse("output-add", &c) == nullptr && c.type == IPC_OUTPUT_ADD);
	CHECK(parse("output-remove HEADLESS-2", &c) == nullptr && c.type == IPC_OUTPUT_REMOVE &&
		strcmp(c.name, "HEADLESS-2") == 0);
}

static void test_rejections(void)
{
	struct ipc_command c;
	CHECK(parse("", &c) != nullptr);
	CHECK(parse("   ", &c) != nullptr);
	CHECK(parse("nope", &c) != nullptr);
	CHECK(parse("reallylongcommandname", &c) != nullptr);
	CHECK(parse("set", &c) != nullptr);
	CHECK(parse("set keyboard/layout es", &c) != nullptr);         // a character a key cannot have
	CHECK(parse("set key;rm x", &c) != nullptr);
	CHECK(parse("bind Ctrl+Alt+F1", &c) != nullptr);               // no action
	CHECK(parse("bind Ctrl+Alt+F1 Exec", &c) != nullptr);          // upper case in an action
	CHECK(parse("bind Ctrl-F1 exit", &c) != nullptr);              // '-' is not in a combo
	CHECK(parse("unbind", &c) != nullptr);
	CHECK(parse("unbind a b", &c) != nullptr);
	CHECK(parse("ready now", &c) != nullptr);
	CHECK(parse("windows", &c) == nullptr && c.type == IPC_WINDOWS);
	CHECK(parse("windows all", &c) != nullptr);
	CHECK(parse("output-add 1", &c) != nullptr);
	CHECK(parse("output-remove", &c) != nullptr);
	CHECK(parse("output-remove a b", &c) != nullptr);
	CHECK(parse("output-remove a;b", &c) != nullptr);
	CHECK(parse("exit 1", &c) != nullptr);
	CHECK(ipc_parse_line("set a b\x01", 8, &c) != nullptr);          // control byte
	CHECK(ipc_parse_line("set a\0b", 7, &c) != nullptr);             // NUL inside the line
	CHECK(ipc_parse_line("set a\tb", 7, &c) != nullptr);             // tab
	CHECK(c.type == IPC_SET && c.name[0] == '\0');                    // a failure leaves it clean

	char big[IPC_LINE_MAX + 2];
	memset(big, 'x', sizeof(big));
	memcpy(big, "set a ", 6);
	CHECK(ipc_parse_line(big, IPC_LINE_MAX, &c) == nullptr);        // a line of the maximum size is fine
	CHECK(ipc_parse_line(big, IPC_LINE_MAX + 1, &c) != nullptr);    // line too long
	memset(big, 'k', sizeof(big));
	memcpy(big, "set ", 4);
	CHECK(ipc_parse_line(big, 4 + IPC_NAME_MAX + 1, &c) != nullptr); // key too long
	CHECK(ipc_parse_line(big, 4 + IPC_NAME_MAX, &c) == nullptr);     // key at the limit
}

struct collected {
	int count;
	int too_long;
	char first[64];
	bool stop_after_first;
};

static bool collect(void *user, const char *line, size_t length)
{
	struct collected *c = user;
	if (c->count == 0 && line != nullptr && length < sizeof(c->first)) {
		memcpy(c->first, line, length);
		c->first[length] = '\0';
	}
	c->count++;
	if (line == nullptr) {
		c->too_long++;
	}
	return !c->stop_after_first;
}

static void test_framer(void)
{
	struct ipc_framer f = {};
	struct collected c = {};
	ipc_framer_feed(&f, "ready\nset a b\r\nex", 17, collect, &c);
	CHECK(c.count == 2 && strcmp(c.first, "ready") == 0);
	ipc_framer_feed(&f, "it\n\n", 4, collect, &c);                  // a line cut in two reads, then an empty one
	CHECK(c.count == 4);

	// a line of exactly the maximum size passes, one byte more is dropped whole
	static char line[IPC_LINE_MAX + 8];
	memset(line, 'a', sizeof(line));
	f = (struct ipc_framer){};
	c = (struct collected){};
	ipc_framer_feed(&f, line, IPC_LINE_MAX, collect, &c);
	ipc_framer_feed(&f, "\n", 1, collect, &c);
	CHECK(c.count == 1 && c.too_long == 0);
	c = (struct collected){};
	ipc_framer_feed(&f, line, IPC_LINE_MAX + 1, collect, &c);
	ipc_framer_feed(&f, "\nready\n", 7, collect, &c);
	CHECK(c.count == 2 && c.too_long == 1);                         // and the next line is fine
	c = (struct collected){};
	ipc_framer_feed(&f, line, sizeof(line), collect, &c);           // never a newline
	ipc_framer_feed(&f, line, sizeof(line), collect, &c);
	CHECK(c.count == 0);
	ipc_framer_feed(&f, "\nready\n", 7, collect, &c);
	CHECK(c.count == 2 && c.too_long == 1);

	// the callback can stop the feeding
	f = (struct ipc_framer){};
	c = (struct collected){.stop_after_first = true};
	ipc_framer_feed(&f, "exit\nready\n", 11, collect, &c);
	CHECK(c.count == 1);
}

static void test_split(void)
{
	char *argv[IPC_ARGS_MAX + 1];
	char a[] = "foot --title \"a b\" 'c d'e  f";
	CHECK(ipc_split_args(a, argv, IPC_ARGS_MAX) == 5);
	CHECK(strcmp(argv[0], "foot") == 0 && strcmp(argv[2], "a b") == 0 && strcmp(argv[3], "c de") == 0 &&
		strcmp(argv[4], "f") == 0 && argv[5] == nullptr);
	char b[] = "";
	CHECK(ipc_split_args(b, argv, IPC_ARGS_MAX) == 0 && argv[0] == nullptr);
	char c[] = "foot \"open";
	CHECK(ipc_split_args(c, argv, IPC_ARGS_MAX) == -1);
	char d[] = "a \"\" b";
	CHECK(ipc_split_args(d, argv, IPC_ARGS_MAX) == 3 && argv[1][0] == '\0');
	char e[] = "a b c";
	CHECK(ipc_split_args(e, argv, 2) == -1);
	char f[] = "$HOME `x` ;|&";                                      // no expansions: words as they come
	CHECK(ipc_split_args(f, argv, IPC_ARGS_MAX) == 3 && strcmp(argv[0], "$HOME") == 0);
}

// Fixed seed: the same inputs on every run. Random bytes, and mutations of valid lines.
static uint64_t rng_state = 0x9e3779b97f4a7c15ULL;

static uint32_t rng(void)
{
	rng_state = rng_state * 6364136223846793005ULL + 1442695040888963407ULL;
	return (uint32_t)(rng_state >> 33);
}

static void test_fuzz_smoke(void)
{
	static const char *seeds[] = {
		"set keyboard.layout es\n", "bind Ctrl+Alt+F1 switch-vt 1\n", "bind Super+T exec foot --title \"a b\"\n",
		"unbind Alt+Button1\n", "ready\n", "exit\n", "set a \x01\n", "bind \"\"\"\n",
	};
	uint8_t data[2048];
	for (int round = 0; round < 20000; round++) {
		size_t size = 0;
		if (round % 2 == 0) {
			size = rng() % sizeof(data);
			for (size_t i = 0; i < size; i++) {
				data[i] = (uint8_t)rng();
			}
		} else {
			// glue some seeds, flip bytes, sometimes make a line far too long
			while (size < 600) {
				const char *s = seeds[rng() % (sizeof(seeds) / sizeof(seeds[0]))];
				size_t n = strlen(s);
				memcpy(data + size, s, n);
				size += n;
			}
			for (int flips = (int)(rng() % 8); flips > 0; flips--) {
				data[rng() % size] = (uint8_t)rng();
			}
			if (rng() % 16 == 0) {
				size_t extra = IPC_LINE_MAX + rng() % 200;
				if (size + extra < sizeof(data)) {
					memset(data + size, 'z', extra);
					size += extra;
				}
			}
		}
		ede_fuzz_one(data, size);
	}
}

int main(void)
{
	test_commands();
	test_rejections();
	test_framer();
	test_split();
	test_fuzz_smoke();
	if (failures == 0) {
		puts("ok");
	}
	return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
