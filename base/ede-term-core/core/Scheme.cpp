// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Scheme.h"

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace edeterm {

uint32_t Scheme::indexed(unsigned n) const {
	if (n < 16) return colors[n];
	if (n < 232) {
		n -= 16;
		auto part = [](unsigned v) -> uint32_t { return v ? 55 + 40 * v : 0; };
		return part(n / 36) << 16 | part(n / 6 % 6) << 8 | part(n % 6);
	}
	const uint32_t grey = 8 + 10 * (std::min(n, 255u) - 232);
	return grey << 16 | grey << 8 | grey;
}

Scheme parse_scheme(std::string_view text, std::string id) {
	Scheme s;
	s.id = s.name = std::move(id);
	std::istringstream in{std::string(text)};
	for (std::string line; std::getline(in, line);) {
		if (line.empty() || line[0] == '#') continue;
		const auto eq = line.find('=');
		if (eq == std::string::npos) continue;
		const std::string key = line.substr(0, eq);
		std::string value = line.substr(eq + 1);
		while (!value.empty() && (value.back() == '\r' || value.back() == ' ')) value.pop_back();
		if (key == "name") {
			if (!value.empty() && value.size() <= 64) s.name = value;
			continue;
		}
		uint32_t rgb = 0;
		if (value.size() != 7 || value[0] != '#') continue;
		const auto [end, ec] = std::from_chars(value.data() + 1, value.data() + 7, rgb, 16);
		if (ec != std::errc() || end != value.data() + 7) continue;
		if (key == "background") s.background = rgb;
		else if (key == "foreground") s.foreground = rgb;
		else if (key == "cursor") s.cursor = rgb;
		else if (key == "selection") s.selection = rgb;
		else if (key.starts_with("color")) {
			unsigned n = 16;
			std::from_chars(key.data() + 5, key.data() + key.size(), n);
			if (n < 16) s.colors[n] = rgb;
		}
	}
	return s;
}

std::vector<Scheme> load_schemes(const std::vector<std::string> &dirs) {
	std::vector<Scheme> out;
	for (const auto &dir : dirs) {
		std::error_code ec;
		for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
			const fs::path &p = it->path();
			if (p.extension() != ".scheme" || !it->is_regular_file(ec)) continue;
			if (it->file_size(ec) > 16384) continue;
			const std::string id = p.stem().string();
			if (std::ranges::any_of(out, [&](const Scheme &s) { return s.id == id; })) continue;
			std::ifstream in(p);
			std::ostringstream text;
			text << in.rdbuf();
			out.push_back(parse_scheme(text.str(), id));
		}
	}
	std::ranges::sort(out, {}, &Scheme::name);
	return out;
}

std::vector<std::string> scheme_dirs() {
	std::vector<std::string> dirs;
	const char *data = std::getenv("XDG_DATA_HOME");
	const char *home = std::getenv("HOME");
	if (data && *data == '/') dirs.push_back(std::string(data) + "/ede/terminal/schemes");
	else if (home && *home) dirs.push_back(std::string(home) + "/.local/share/ede/terminal/schemes");
	dirs.emplace_back(EDE_TERM_SCHEMES_DIR);
	return dirs;
}

Scheme find_scheme(const std::string &id) {
	for (auto &s : load_schemes(scheme_dirs()))
		if (s.id == id) return s;
	return {};
}

}  // namespace edeterm
