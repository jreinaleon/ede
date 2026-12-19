// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Tests of Theme.cpp, without FLTK. Run with: theme_test <dir with the installed themes>
#include "../Theme.h"

#include <stdio.h>

static int failures;
#define CHECK(c) do { if(!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); failures++; } } while(0)

int main(int argc, char **argv) {
	Theme t;
	t.id = t.name = "x";
	CHECK(theme_parse("# comment\n[Theme]\nName = My theme \nScheme=gtk+\n\n[Colors]\nText=#e6e6e6\nbad line\n=novalue\n", t));
	CHECK(t.name == "My theme");
	CHECK(t.get("Theme/Scheme") == "gtk+");
	CHECK(t.get("Colors/Text") == "#e6e6e6");
	CHECK(t.get("Colors/Missing").empty());

	Theme e;
	CHECK(!theme_parse("# only a comment\nKey=outside a group\n", e));

	unsigned char r = 0, g = 0, b = 0;
	CHECK(theme_parse_color("#2f5d8a", r, g, b) && r == 0x2f && g == 0x5d && b == 0x8a);
	CHECK(!theme_parse_color("2f5d8a", r, g, b));
	CHECK(!theme_parse_color("#2f5d8", r, g, b));
	CHECK(!theme_parse_color("#2f5dzz", r, g, b));

	if(argc > 1) {
		std::vector<Theme> v = theme_find({"/nonexistent", argv[1]});
		CHECK(v.size() == 2);
		if(v.size() == 2) {
			CHECK(v[0].name == "Default Dark" && v[1].name == "Default Light");
			CHECK(v[1].get("Theme/Scheme") == "gtk+");
			CHECK(theme_parse_color(v[0].get("Frame/ActiveBackground"), r, g, b));
		}
	}

	printf(failures ? "theme_test: %d failure(s)\n" : "theme_test: OK\n", failures);
	return failures != 0;
}
