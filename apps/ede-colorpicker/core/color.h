// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// What ede-colorpicker does without a window: write and read colours, read the picture that
// grim gives and keep the recent colours.

#pragma once

#include <string>
#include <vector>

namespace picker {

struct Color {
	unsigned char r = 0, g = 0, b = 0;
	bool operator==(const Color &) const = default;
};

std::string hex(Color c);  // "#FF8000"
std::string rgb(Color c);  // "rgb(255, 128, 0)"
std::string hsl(Color c);  // "hsl(30, 100%, 50%)"
std::string hsv(Color c);  // "hsv(30, 100%, 100%)"

// "#f80", "FF8000", "rgb(255, 128, 0)" or "255,128,0". False if it is none of them.
bool parse(const std::string &text, Color &out);

// A few pixels of a picture
struct Picture {
	int width = 0, height = 0;
	std::vector<Color> pixels;
	// black outside the picture
	Color at(int x, int y) const;
};

// The size of a binary PPM of 8 bits, as `grim -t ppm` writes it
bool ppm_size(const std::string &file, int &width, int &height);

// The `side` x `side` pixels of such a file around (x, y), which is the one in the middle.
// Only those are read. Black outside the picture.
bool crop_ppm(const std::string &file, int x, int y, int side, Picture &out);

// The pixel of a picture of the whole screen under the logical point (x, y): `pixels` and
// `logical` are the widths of the same picture at its own scale and at scale 1. The layout of
// the screens starts at 0,0 (ede-display-conf keeps it so).
int to_pixel(int point, int pixels, int logical);

// "X,Y WxH" of a point, as `slurp -p` writes it
bool parse_point(const std::string &text, int &x, int &y);

// The most recent first, without repeats, at most MAX_RECENT
constexpr std::size_t MAX_RECENT = 16;
void remember(std::vector<Color> &recent, Color c);
std::vector<Color> read_recent(const std::string &file);
bool write_recent(const std::string &file, const std::vector<Color> &recent);

// ede-colorpicker/recent in XDG_STATE_HOME, else in ~/.local/state
std::string recent_file(const std::string &home, const std::string &state_home);

}  // namespace picker
