// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Theme.h"

#include <filesystem>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <set>
#include <sstream>

static std::string trim(const std::string &s) {
	size_t a = s.find_first_not_of(" \t\r");
	if(a == std::string::npos) return "";
	size_t b = s.find_last_not_of(" \t\r");
	return s.substr(a, b - a + 1);
}

const std::string &Theme::get(const std::string &key) const {
	static const std::string empty;
	auto it = values.find(key);
	return it == values.end() ? empty : it->second;
}

bool theme_parse(const std::string &text, Theme &t) {
	std::istringstream in(text);
	std::string line, group;
	bool any = false;

	while(std::getline(in, line)) {
		line = trim(line);
		if(line.empty() || line[0] == '#') continue;

		if(line[0] == '[') {
			size_t e = line.find(']');
			if(e == std::string::npos) continue;
			group = trim(line.substr(1, e - 1));
			continue;
		}

		size_t eq = line.find('=');
		if(eq == std::string::npos || group.empty()) continue;

		std::string key = trim(line.substr(0, eq)), val = trim(line.substr(eq + 1));
		if(key.empty()) continue;

		t.values[group + "/" + key] = val;
		any = true;
	}

	const std::string &n = t.get("Theme/Name");
	if(!n.empty()) t.name = n;
	return any;
}

bool theme_parse_color(const std::string &s, unsigned char &r, unsigned char &g, unsigned char &b) {
	if(s.size() != 7 || s[0] != '#') return false;
	for(size_t i = 1; i < 7; i++)
		if(!isxdigit((unsigned char)s[i])) return false;

	unsigned int rr, gg, bb;
	if(sscanf(s.c_str() + 1, "%2x%2x%2x", &rr, &gg, &bb) != 3) return false;
	r = (unsigned char)rr; g = (unsigned char)gg; b = (unsigned char)bb;
	return true;
}

std::vector<Theme> theme_find(const std::vector<std::string> &theme_dirs) {
	std::vector<Theme> found;
	std::set<std::string> seen;

	for(const std::string &dir : theme_dirs) {
		std::error_code ec; /* a missing or unreadable directory has no themes */
		for(const auto &entry : std::filesystem::directory_iterator(dir, ec)) {
			const std::string name = entry.path().filename().string();
			if(name[0] == '.' || seen.count(name)) continue;

			std::ifstream f(dir + "/" + name + "/theme.conf");
			if(!f) continue;

			std::stringstream ss;
			ss << f.rdbuf();

			Theme t;
			t.id = t.name = name;
			if(!theme_parse(ss.str(), t)) continue;

			seen.insert(t.id);
			found.push_back(std::move(t));
		}
	}

	std::sort(found.begin(), found.end(), [](const Theme &a, const Theme &b) { return a.name < b.name; });
	return found;
}
