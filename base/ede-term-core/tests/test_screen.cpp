// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Pty.h"
#include "Scheme.h"
#include "Screen.h"

#include <poll.h>

#include <cstdio>
#include <string>

using namespace edeterm;

static int failures = 0;

static void check(const std::string &got, const std::string &want, const char *what) {
	if (got == want) return;
	failures++;
	std::fprintf(stderr, "FAIL %s: got [%s] want [%s]\n", what, got.c_str(), want.c_str());
}

static void check(bool ok, const char *what) { check(std::string(ok ? "yes" : "no"), "yes", what); }

static void put(Screen &s, const std::string &text) { s.write(text.data(), text.size()); }

static std::string row(const Screen &s, int r) {
	const long long n = s.top_line() + r;
	return s.text({n, 0}, {n, s.cols()});
}

int main(int argc, char **argv) {
	{
		Screen s(5, 20, 100);
		put(s, "abcdefghijklmnopqrstuvwxy\r\nshort\r\n");
		check(row(s, 0), "abcdefghijklmnopqrst", "wrap 1");
		check(row(s, 1), "uvwxy", "wrap 2");
		check(s.all_text(), "abcdefghijklmnopqrstuvwxy\nshort", "wrapped lines are one");
		s.resize(5, 10);
		check(row(s, 0), "abcdefghij", "narrower 1");
		check(row(s, 2), "uvwxy", "narrower 3");
		check(row(s, 3), "short", "narrower hard line");
		check(s.cursor_row() == 4 && s.cursor_col() == 0, "cursor after narrower");
		s.resize(5, 40);
		check(row(s, 0), "abcdefghijklmnopqrstuvwxy", "wider joins");
		check(row(s, 1), "short", "wider hard line");
		// many sizes in a row: nothing is repeated or lost
		for (int c = 3; c < 60; c += 7) s.resize(3 + c % 9, c);
		for (int c = 60; c > 2; c -= 5) s.resize(2 + c % 7, c);
		s.resize(5, 40);
		check(s.all_text(), "abcdefghijklmnopqrstuvwxy\nshort", "many sizes");
	}
	{
		// the cursor keeps its place in the line being typed
		Screen s(4, 10, 100);
		put(s, "$ 0123456789ab");
		s.resize(4, 20);
		check(s.cursor_row() == 0 && s.cursor_col() == 14, "cursor wider");
		s.resize(4, 5);
		check(s.cursor_row() == 2 && s.cursor_col() == 4, "cursor narrower");
		put(s, "Z");
		check(s.all_text(), "$ 0123456789abZ", "typing after a resize");
	}
	{
		// the line a shell will write again is left blank, the cursor as far below its start
		Screen s(5, 10, 100);
		put(s, "out\r\n$ 0123456789ab");
		s.resize(5, 6, true);
		check(s.all_text(), "out", "prompt left to the shell");
		check(s.cursor_row() == 2 && s.cursor_col() == 0, "cursor for the shell");
	}
	{
		Screen s(3, 10, 4);
		for (int i = 0; i < 20; i++) put(s, "line " + std::to_string(i) + "\r\n");
		check(s.top_line() - s.first_line() == 4, "scrollback limit");
		check(s.all_text(), "line 14\nline 15\nline 16\nline 17\nline 18\nline 19", "scrollback text");
		put(s, "\033[3J");
		check(s.top_line() == s.first_line(), "erase scrollback");
	}
	{
		Screen s(3, 10, 10);
		put(s, "main\033[?1049h\033[Hother");
		check(s.alt_screen(), "alternate screen");
		s.resize(5, 30);
		put(s, "\033[?1049l");
		check(row(s, 0), "main", "back from the alternate screen");
	}
	{
		Screen s(3, 10, 10);
		put(s, "a\xe4\xb8\xad" "b e\xcc\x81");
		check(row(s, 0), "a\xe4\xb8\xad" "b e\xcc\x81", "wide and combining");
		s.resize(3, 2);
		check(s.all_text(), "a\xe4\xb8\xad" "b e\xcc\x81", "wide character at the edge");
		put(s, "\033[1;31;48;2;1;2;3mx");
	}
	{
		// what made libvterm loop for ever
		Screen s(3, 10, 10);
		put(s, "\033[5b");
		put(s, "a\xc2\x85\033[3b\033");
		put(s, "[b\033c\033[2b");
		Screen t(3, 10, 10);
		put(t, "x\033[3");
		put(t, "b");
		check(row(t, 0), "xxxx", "repeat still works");
	}
	{
		// a scroll region below a screen made shorter crashed libvterm
		Screen s(20, 10, 10);
		put(s, "\033[12;18r");
		s.resize(3, 10);
		for (int i = 0; i < 10; i++) put(s, "x\r\n");
		put(s, "\0337");
		s.resize(30, 10);
		put(s, "\033[30;1H\0337");
		s.resize(3, 10);
		put(s, "\0338abcdefghijklmnop\r\nq");
		check(!s.all_text().empty(), "shrunk screen");
	}
	{
		Screen s(3, 40, 10);
		std::string out;
		s.on_output = [&](std::string_view b) { out += b; };
		s.paste("a\nb\r\nc\033[201~");
		check(out, "a\rb\rc[201~", "paste without control characters");
		out.clear();
		put(s, "\033[?2004h");
		s.paste("x");
		check(out, "\033[200~x\033[201~", "bracketed paste");
		put(s, "\033]0;my title\007");
		check(s.title(), "my title", "title");
	}
	{
		const Scheme s = parse_scheme("name=N\nbackground=#102030\ncolor1=#abcdef\nbad=#zz\ncolor99=#000000\n", "i");
		check(s.name == "N" && s.background == 0x102030 && s.colors[1] == 0xabcdef, "scheme");
		check(s.indexed(231) == 0xffffff && s.indexed(232) == 0x080808, "256 colours");
		check(argc < 2 || load_schemes({argv[1]}).size() == 5, "installed schemes");
	}
	{
		Pty p;
		std::string error;
		check(p.start({"/bin/sh", "-c", "printf 'hi %s' \"$TERM\"; exit 3"}, "/", 24, 80, error), "start");
		Screen s(24, 80, 10);
		std::optional<int> status;
		for (int i = 0; i < 500; i++) {
			pollfd fd{p.fd(), POLLIN, 0};
			poll(&fd, 1, 10);
			char buf[256];
			const long n = p.read(buf, sizeof buf);
			if (n > 0) s.write(buf, size_t(n));
			if (!status) status = p.wait();
			if (status && n <= 0) break;
		}
		check(status && *status == 3, "exit status");
		check(s.all_text(), "hi xterm-256color", "output of a program");
	}
	{
		Pty p;
		std::string error;
		check(p.start({"/bin/sh", "-c", "sleep 100"}, "", 24, 80, error), "start sleep");
		p.close();
		check(p.pid() < 0, "close ends the program");
	}
	if (!failures) std::puts("all ok");
	return failures ? 1 : 0;
}
