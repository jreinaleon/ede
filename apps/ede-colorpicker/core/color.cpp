// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "color.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>

namespace picker {

namespace {

// Safeguards: no text of a colour and no picture of the screens is bigger
constexpr std::size_t MAX_TEXT = 64;
constexpr int MAX_SIDE = 65535;
constexpr int MAX_CROP = 128;

struct Hue {
	double hue, max, min;
};

Hue hue_of(Color c) {
	const double r = c.r / 255.0, g = c.g / 255.0, b = c.b / 255.0;
	const double max = std::max({r, g, b}), min = std::min({r, g, b}), d = max - min;
	double h = 0;
	if (d > 0) {
		if (max == r) h = (g - b) / d;
		else if (max == g) h = (b - r) / d + 2;
		else h = (r - g) / d + 4;
		h *= 60;
		if (h < 0) h += 360;
	}
	return {h, max, min};
}

std::string triple(const char *name, double hue, double s, double v) {
	char text[40];
	std::snprintf(text, sizeof(text), "%s(%ld, %ld%%, %ld%%)", name, std::lround(hue) % 360,
	              std::lround(s * 100), std::lround(v * 100));
	return text;
}

int digit(char c) {
	if (c >= '0' && c <= '9') return c - '0';
	c = char(std::tolower(static_cast<unsigned char>(c)));
	return c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

bool parse_hex(const std::string &t, Color &out) {
	if (t.size() != 3 && t.size() != 6) return false;
	int v[6];
	for (std::size_t i = 0; i < t.size(); i++)
		if ((v[i] = digit(t[i])) < 0) return false;
	if (t.size() == 3)
		out = {static_cast<unsigned char>(v[0] * 17), static_cast<unsigned char>(v[1] * 17),
		       static_cast<unsigned char>(v[2] * 17)};
	else
		out = {static_cast<unsigned char>(v[0] * 16 + v[1]), static_cast<unsigned char>(v[2] * 16 + v[3]),
		       static_cast<unsigned char>(v[4] * 16 + v[5])};
	return true;
}

// Reads "P6 width height 255" and leaves the file at the first pixel
bool ppm_header(std::istream &in, int &width, int &height) {
	auto number = [&](int limit) {
		while (std::isspace(in.peek())) in.get();
		int v = 0;
		bool any = false;
		while (std::isdigit(in.peek()) && v <= limit) {
			v = v * 10 + (in.get() - '0');
			any = true;
		}
		return any && v <= limit ? v : -1;
	};
	if (in.get() != 'P' || in.get() != '6') return false;
	width = number(MAX_SIDE);
	height = number(MAX_SIDE);
	const int max = number(255);
	// one blank ends the header; the bytes after it may look like blanks too
	return width > 0 && height > 0 && max == 255 && std::isspace(in.get());
}

}  // namespace

std::string hex(Color c) {
	char text[8];
	std::snprintf(text, sizeof(text), "#%02X%02X%02X", c.r, c.g, c.b);
	return text;
}

std::string rgb(Color c) {
	char text[24];
	std::snprintf(text, sizeof(text), "rgb(%d, %d, %d)", c.r, c.g, c.b);
	return text;
}

std::string hsl(Color c) {
	const Hue h = hue_of(c);
	const double l = (h.max + h.min) / 2, d = h.max - h.min;
	const double s = d > 0 ? d / (1 - std::fabs(2 * l - 1)) : 0;
	return triple("hsl", h.hue, s, l);
}

std::string hsv(Color c) {
	const Hue h = hue_of(c);
	return triple("hsv", h.hue, h.max > 0 ? (h.max - h.min) / h.max : 0, h.max);
}

bool parse(const std::string &text, Color &out) {
	if (text.size() > MAX_TEXT) return false;
	std::string t;
	for (char c : text)
		if (!std::isspace(static_cast<unsigned char>(c))) t += char(std::tolower(static_cast<unsigned char>(c)));
	if (!t.empty() && t[0] == '#') return parse_hex(t.substr(1), out);
	if (t.find(',') == std::string::npos) return parse_hex(t, out);
	if (t.starts_with("rgb(") && t.ends_with(")")) t = t.substr(4, t.size() - 5);
	int v[3] = {}, n = 0, digits = 0;
	for (char c : t) {
		if (c >= '0' && c <= '9') {
			v[n] = v[n] * 10 + (c - '0');
			if (++digits > 3 || v[n] > 255) return false;
		} else if (c == ',' && digits > 0 && n < 2) {
			n++;
			digits = 0;
		} else
			return false;
	}
	if (n != 2 || digits == 0) return false;
	out = {static_cast<unsigned char>(v[0]), static_cast<unsigned char>(v[1]), static_cast<unsigned char>(v[2])};
	return true;
}

Color Picture::at(int x, int y) const {
	if (x < 0 || y < 0 || x >= width || y >= height) return {};
	return pixels[std::size_t(y) * std::size_t(width) + std::size_t(x)];
}

bool ppm_size(const std::string &file, int &width, int &height) {
	std::ifstream in(file, std::ios::binary);
	return in && ppm_header(in, width, height);
}

bool crop_ppm(const std::string &file, int x, int y, int side, Picture &out) {
	std::ifstream in(file, std::ios::binary);
	int width = 0, height = 0;
	if (side <= 0 || side > MAX_CROP || !in || !ppm_header(in, width, height)) return false;
	if (x < 0 || y < 0 || x >= width || y >= height) return false;
	const std::streamoff start = in.tellg();
	out.width = out.height = side;
	out.pixels.assign(std::size_t(side) * std::size_t(side), {});
	const int left = x - side / 2, top = y - side / 2;
	const int from = std::max(left, 0), to = std::min(left + side, width);
	char row_bytes[3 * MAX_CROP];
	for (int row = std::max(top, 0); row < std::min(top + side, height); row++) {
		in.seekg(start + (std::streamoff(row) * width + from) * 3);
		if (!in.read(row_bytes, std::streamsize(to - from) * 3)) return false;
		for (int col = from; col < to; col++) {
			const char *p = row_bytes + 3 * (col - from);
			out.pixels[std::size_t((row - top) * side + (col - left))] = {static_cast<unsigned char>(p[0]),
			    static_cast<unsigned char>(p[1]), static_cast<unsigned char>(p[2])};
		}
	}
	return true;
}

int to_pixel(int point, int pixels, int logical) {
	if (logical <= 0) return point;
	// the middle of the logical pixel
	return int((std::int64_t(point) * 2 + 1) * pixels / (std::int64_t(logical) * 2));
}

bool parse_point(const std::string &text, int &x, int &y) {
	int w = 0, h = 0, used = 0;
	if (text.size() > MAX_TEXT || text.find_first_not_of("0123456789-, x") != std::string::npos) return false;
	if (std::sscanf(text.c_str(), "%6d,%6d %6dx%6d%n", &x, &y, &w, &h, &used) != 4) return false;
	return std::size_t(used) == text.size() && w > 0 && h > 0;
}

void remember(std::vector<Color> &recent, Color c) {
	std::erase(recent, c);
	recent.insert(recent.begin(), c);
	if (recent.size() > MAX_RECENT) recent.resize(MAX_RECENT);
}

std::vector<Color> read_recent(const std::string &file) {
	std::vector<Color> found;
	std::ifstream in(file);
	// a line that is not a colour is skipped; a huge file is not read to its end
	char line[MAX_TEXT];
	for (std::size_t i = 0; i < 4 * MAX_RECENT && found.size() < MAX_RECENT && in.getline(line, sizeof(line)); i++) {
		Color c;
		if (parse(line, c) && std::find(found.begin(), found.end(), c) == found.end()) found.push_back(c);
	}
	return found;
}

bool write_recent(const std::string &file, const std::vector<Color> &recent) {
	namespace fs = std::filesystem;
	std::error_code ec;
	fs::create_directories(fs::path(file).parent_path(), ec);
	const std::string temporary = file + ".new";
	std::ofstream out(temporary, std::ios::trunc);
	for (const Color &c : recent) out << hex(c) << '\n';
	out.close();
	if (!out) return false;
	fs::rename(temporary, file, ec);
	return !ec;
}

std::string recent_file(const std::string &home, const std::string &state_home) {
	const bool absolute = !state_home.empty() && state_home[0] == '/';
	return (absolute ? state_home : home + "/.local/state") + "/ede-colorpicker/recent";
}

}  // namespace picker
