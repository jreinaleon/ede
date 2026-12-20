// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Tests of Theme.cpp, without FLTK. Run with: theme_test <dir with the installed themes>
#include "../Theme.h"

#include <stdio.h>
#include <stdlib.h>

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
		CHECK(v.size() >= 2);

		bool light = false, dark = false;
		static const char *colors[] = {"Colors/Background", "Colors/TextBackground", "Colors/Text",
		                               "Frame/ActiveBackground", "Frame/ActiveText",
		                               "Frame/InactiveBackground", "Frame/InactiveText"};
		static const char *schemes[] = {"none", "base", "plastic", "gtk+", "gleam", "oxy"};

		for(const Theme &t : v) {
			if(t.id == "default-light") light = true;
			if(t.id == "default-dark") dark = true;

			// every theme of ede-data: a name, a known style and all its colours well written
			CHECK(!t.get("Theme/Name").empty());
			bool known = false;
			for(const char *sc : schemes) known = known || t.get("Theme/Scheme") == sc;
			if(!known) printf("  %s: unknown style '%s'\n", t.id.c_str(), t.get("Theme/Scheme").c_str());
			CHECK(known);

			// the numbers are optional, but when they are there they must be inside what the tool accepts
			static const struct { const char *key; long lo, hi; } numbers[] = {
				{"Theme/FontSize", 8, 24}, {"Frame/TitleHeight", 16, 64}, {"Cursor/Size", 8, 128}};
			for(const auto &n : numbers) {
				const std::string &v = t.get(n.key);
				if(v.empty()) continue;
				char *end = nullptr;
				long x = strtol(v.c_str(), &end, 10);
				bool ok = *end == '\0' && x >= n.lo && x <= n.hi;
				if(!ok) printf("  %s: bad number %s='%s'\n", t.id.c_str(), n.key, v.c_str());
				CHECK(ok);
			}

			for(const char *k : colors) {
				bool ok = theme_parse_color(t.get(k), r, g, b);
				if(!ok) printf("  %s: bad colour %s='%s'\n", t.id.c_str(), k, t.get(k).c_str());
				CHECK(ok);
			}
		}
		CHECK(light && dark);
	}

	printf(failures ? "theme_test: %d failure(s)\n" : "theme_test: OK\n", failures);
	return failures != 0;
}
