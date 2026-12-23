// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "color.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;
using namespace picker;

static int failures = 0;
#define CHECK(x) \
	do { \
		if (!(x)) { \
			std::printf("FAIL line %d: %s\n", __LINE__, #x); \
			failures++; \
		} \
	} while (0)

int main() {
	const Color orange{255, 128, 0};
	CHECK(hex(orange) == "#FF8000");
	CHECK(rgb(orange) == "rgb(255, 128, 0)");
	CHECK(hsl(orange) == "hsl(30, 100%, 50%)");
	CHECK(hsv(orange) == "hsv(30, 100%, 100%)");
	CHECK(hsl({0, 0, 0}) == "hsl(0, 0%, 0%)");
	CHECK(hsl({255, 255, 255}) == "hsl(0, 0%, 100%)");
	CHECK(hsv({0, 0, 0}) == "hsv(0, 0%, 0%)");
	CHECK(hsv({255, 0, 1}) == "hsv(0, 100%, 100%)");  // 359.8 is written as 0, not 360

	Color c;
	CHECK(parse("#ff8000", c) && c == orange);
	CHECK(parse(" FF8000 ", c) && c == orange);
	CHECK(parse("#F80", c) && c == (Color{255, 136, 0}));
	CHECK(parse("rgb(255, 128, 0)", c) && c == orange);
	CHECK(parse("255,128,0", c) && c == orange);
	for (const char *bad : {"", "#", "#ff80", "ff800g", "256,0,0", "1,2", "1,2,3,4", "rgb(1,2,3", "-1,2,3",
	                        "1,,2", "0001,2,3", "99999999999,0,0"})
		CHECK(!parse(bad, c));

	char pattern[] = "/tmp/ede-colorpicker-test-XXXXXX";
	const fs::path dir = mkdtemp(pattern);
	const std::string ppm = (dir / "p.ppm").string();
	auto put = [&](const std::string &data) { std::ofstream(ppm, std::ios::binary) << data; };

	// 2x2; the first pixel begins with the byte of a newline
	put(std::string("P6\n2 2\n255\n") + "\n\x02\x03\x04\x05\x06\x07\x08\x09\x0b\x0c\x0d");
	int w = 0, h = 0;
	CHECK(ppm_size(ppm, w, h) && w == 2 && h == 2);
	Picture p;
	CHECK(crop_ppm(ppm, 1, 1, 3, p) && p.width == 3);
	CHECK(p.at(0, 0) == (Color{10, 2, 3}) && p.at(1, 1) == (Color{11, 12, 13}));
	CHECK(p.at(2, 2) == Color{} && p.at(3, 0) == Color{} && p.at(-1, 0) == Color{});
	CHECK(crop_ppm(ppm, 0, 0, 3, p) && p.at(0, 0) == Color{} && p.at(1, 1) == (Color{10, 2, 3}));
	CHECK(!crop_ppm(ppm, 2, 0, 3, p));
	CHECK(!crop_ppm(ppm, 0, 0, 1000, p));
	for (const char *bad : {"P6", "P6\n99999999999 1\n255\nabc", "P5\n1 1\n255\nabc", "P6\n1 1\n65535\nabcdef",
	                        "P6\n4 4\n255\nabc"}) {
		put(bad);
		CHECK(!crop_ppm(ppm, 0, 0, 3, p));
	}
	CHECK(to_pixel(10, 100, 100) == 10);
	CHECK(to_pixel(10, 200, 100) == 21);
	CHECK(to_pixel(3, 150, 100) == 5);

	int x = 0, y = 0;
	CHECK(parse_point("-5,20 1x1", x, y) && x == -5 && y == 20);
	CHECK(!parse_point("5,20", x, y));
	CHECK(!parse_point("5,20 1x1; rm", x, y));

	std::vector<Color> recent;
	for (int i = 0; i < 20; i++) remember(recent, {static_cast<unsigned char>(i), 0, 0});
	CHECK(recent.size() == MAX_RECENT && recent.front().r == 19);
	remember(recent, recent[3]);
	CHECK(recent.size() == MAX_RECENT && recent.front().r == 16);

	CHECK(recent_file("/h", "") == "/h/.local/state/ede-colorpicker/recent");
	CHECK(recent_file("/h", "relative") == "/h/.local/state/ede-colorpicker/recent");
	CHECK(recent_file("/h", "/s") == "/s/ede-colorpicker/recent");

	const std::string file = (dir / "a/recent").string();
	CHECK(read_recent(file).empty());
	CHECK(write_recent(file, recent) && read_recent(file) == recent);
	std::ofstream(file) << "junk\n#010203\n#010203\n";
	CHECK(read_recent(file).size() == 1);
	std::ofstream(file) << std::string(100000, 'x');
	CHECK(read_recent(file).empty());
	fs::remove_all(dir);

	if (failures == 0) std::printf("ok\n");
	return failures == 0 ? 0 : 1;
}
