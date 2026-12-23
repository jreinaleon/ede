// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "chars.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

#define CHECK(c)                                                              \
	do {                                                                      \
		if (!(c)) {                                                           \
			std::fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #c); \
			std::exit(1);                                                     \
		}                                                                     \
	} while (0)

namespace fs = std::filesystem;
using charmap::utf8;

static void write(const fs::path &file, const std::string &text) {
	fs::create_directories(file.parent_path());
	std::ofstream(file) << text;
}

int main() {
	char tmpl[] = "/tmp/ede-charmap-XXXXXX";
	CHECK(mkdtemp(tmpl));
	const fs::path dir = tmpl;

	write(dir / "UnicodeData.txt",
	      "0000;<control>;Cc;0;BN;;;;;N;NULL;;;;\n"
	      "0020;SPACE;Zs;0;WS;;;;;N;;;;;\n"
	      "0041;LATIN CAPITAL LETTER A;Lu;0;L;;;;;N;;;;0061;\n"
	      "0301;COMBINING ACUTE ACCENT;Mn;230;NSM;;;;;N;;;;;\n"
	      "261D;WHITE UP POINTING INDEX;So;0;ON;;;;;N;;;;;\n"
	      "4E00;<CJK Ideograph, First>;Lo;0;L;;;;;N;;;;;\n"
	      "4E02;<CJK Ideograph, Last>;Lo;0;L;;;;;N;;;;;\n"
	      "E000;<Private Use, First>;Co;0;L;;;;;N;;;;;\n"
	      "F8FF;<Private Use, Last>;Co;0;L;;;;;N;;;;;\n"
	      "1F603;SMILING FACE WITH OPEN MOUTH;So;0;ON;;;;;N;;;;;\n"
	      "garbage line\n"
	      "ZZZZ;BAD;Lu;0;L;;;;;N;;;;;\n");
	write(dir / "Blocks.txt",
	      "# comment\n0000..007F; Basic Latin\n4E00..9FFF; CJK Unified Ideographs\n"
	      "E000..F8FF; Private Use Area\nbad..; x\n");
	write(dir / "emoji/emoji-test.txt",
	      "# group: Smileys & Emotion\n"
	      "1F603 ; fully-qualified # x E0.6 grinning face with big eyes\n"
	      "# group: People & Body\n"
	      "261D FE0F ; fully-qualified # x E0.6 index pointing up\n"
	      "261D      ; unqualified     # x E0.6 index pointing up\n"
	      "261D 1F3FD ; fully-qualified # x E1.0 index pointing up: medium skin tone\n"
	      "1F468 200D 1F469 ; fully-qualified # x E1.0 couple\n");
	write(dir / "cldr/annotations/es.xml",
	      "<?xml version=\"1.0\"?><ldml><annotations>"
	      "<annotation cp=\"\xF0\x9F\x98\x83\">cara | sonrisa</annotation>"
	      "<annotation cp=\"\xF0\x9F\x98\x83\" type=\"tts\">cara sonriendo con ojos grandes</annotation>"
	      "<annotation cp=\"\xE2\x98\x9D\" type=\"tts\">dedo \xC3\xADndice hacia arriba</annotation>"
	      "</annotations></ldml>");

	charmap::Database db;
	CHECK(!db.load((dir / "none").string(), "", {}));
	CHECK(db.load(dir.string(), (dir / "cldr").string(), {"es_ES", "es", "../../etc"}));

	// two groups of emoji, then the blocks that have characters
	const auto &cats = db.categories();
	CHECK(cats.size() == 4);
	CHECK(cats[0].emoji && cats[0].name == "Smileys & Emotion" && cats[0].items.size() == 1);
	CHECK(cats[1].items.size() == 2);  // the toned one is not listed by itself
	CHECK(!cats[2].emoji && cats[2].name == "Basic Latin");
	CHECK(db.items(cats[2], {}).size() == 2);  // no controls
	CHECK(db.items(cats[3], {}).size() == 3);  // a range
	CHECK(db.items(cats[2], [](char32_t cp) { return cp == U'A'; }).size() == 1);

	const std::string face = utf8(0x1F603), up = utf8(0x261D) + utf8(0xFE0F);
	CHECK(db.name(face) == "cara sonriendo con ojos grandes");
	CHECK(db.unicode_name(face) == "SMILING FACE WITH OPEN MOUTH");
	CHECK(db.name(up) == "dedo \xC3\xADndice hacia arriba");  // CLDR leaves FE0F out
	CHECK(db.name("A") == "LATIN CAPITAL LETTER A");
	CHECK(db.name(utf8(0x4E01)) == "CJK Ideograph U+4E01");
	CHECK(db.general_category(utf8(0x0301)) == "Mn");
	CHECK(db.general_category(utf8(0x0378)).empty());

	CHECK(db.toned(up, 2) == utf8(0x261D) + utf8(0x1F3FD));
	CHECK(db.toned(up, 0) == up);
	CHECK(db.toned(up, -1) == up && db.toned(up, 9) == up);
	CHECK(db.toned(face, 2) == face);

	CHECK(db.search("sonrisa", {}, 10) == std::vector<std::string>{face});
	CHECK(db.search("indice ARRIBA", {}, 10) == std::vector<std::string>{up});
	CHECK(db.search("capital letter", {}, 10) == std::vector<std::string>{"A"});
	CHECK(db.search("U+0041", {}, 10).front() == "A");
	CHECK(db.search("4e01", {}, 10).front() == utf8(0x4E01));
	CHECK(db.search(face, {}, 10) == std::vector<std::string>{face});
	CHECK(db.search("a", {}, 1).size() == 1);
	CHECK(db.search("  ", {}, 10).empty() && db.search("nothing here", {}, 10).empty());
	CHECK(db.search("sonrisa", [](char32_t) { return false; }, 10).empty());

	CHECK(charmap::code_text(up) == "U+261D U+FE0F");
	CHECK(charmap::bytes_text("A") == "41");
	CHECK(charmap::html_text(face) == "&#x1F603;");
	CHECK(charmap::fold("Ca\xC3\x91\xC3\x93N \xC3\x97") == "canon \xC3\x97");
	CHECK(charmap::code_points("\xC0\xAF\xFF") == U"\uFFFD\uFFFD\uFFFD");
	CHECK(charmap::code_points("\xE2\x98") == U"\uFFFD\uFFFD");
	// every code point goes and comes back
	for (char32_t cp = 0; cp <= 0x10FFFF; cp++) {
		if (cp >= 0xD800 && cp <= 0xDFFF) continue;
		CHECK(charmap::code_points(utf8(cp)) == std::u32string(1, cp));
	}
	CHECK(charmap::drawable(up, [](char32_t cp) { return cp == 0x261D; }));

	const std::string file = (dir / "data/ede/recent").string();
	CHECK(charmap::read_recent(file, 3).empty());
	std::vector<std::string> recent;
	for (const char *c : {"a", "b", "c", "b", "d"}) charmap::add_recent(recent, c, 3);
	CHECK((recent == std::vector<std::string>{"d", "b", "c"}));
	CHECK(charmap::write_recent(file, recent));
	CHECK(charmap::read_recent(file, 3) == recent);
	write(file, "\n\xFF\n" + std::string(100, 'x') + "\nz\n");
	CHECK(charmap::read_recent(file, 3) == std::vector<std::string>{"z"});

	fs::remove_all(dir);
	std::puts("ok");
	return 0;
}
