// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "capture.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <unistd.h>

namespace shot {

bool valid_geometry(const std::string &text) {
	int x = 0, y = 0, w = 0, h = 0, used = 0;
	if (text.find_first_not_of("0123456789-, x") != std::string::npos) return false;
	if (std::sscanf(text.c_str(), "%d,%d %dx%d%n", &x, &y, &w, &h, &used) != 4) return false;
	return std::size_t(used) == text.size() && w > 0 && h > 0;
}

bool parse_windows(const std::string &reply, std::vector<std::string> &rectangles) {
	rectangles.clear();
	if (reply == "ok") return true;
	if (reply.rfind("ok ", 0) != 0) return false;
	for (std::size_t pos = 3; pos < reply.size();) {
		std::size_t end = reply.find(';', pos);
		if (end == std::string::npos) end = reply.size();
		const std::string one = reply.substr(pos, end - pos);
		if (!valid_geometry(one)) return false;
		rectangles.push_back(one);
		pos = end + 1;
	}
	return true;
}

std::string file_name(std::time_t when) {
	std::tm tm{};
	localtime_r(&when, &tm);
	char text[64];
	if (std::strftime(text, sizeof(text), "Screenshot_%Y-%m-%d_%H-%M-%S.png", &tm) == 0) return "Screenshot.png";
	return text;
}

namespace {

std::string user_dir(const std::string &variable, const std::string &name, const std::string &home,
                     const std::string &config_home) {
	namespace fs = std::filesystem;
	std::error_code ec;
	std::ifstream dirs((config_home.empty() ? home + "/.config" : config_home) + "/user-dirs.dirs");
	for (std::string line; std::getline(dirs, line);) {
		const std::string key = variable + "=\"";
		if (line.rfind(key, 0) != 0) continue;
		const std::size_t end = line.find('"', key.size());
		if (end == std::string::npos) continue;
		std::string dir = line.substr(key.size(), end - key.size());
		if (dir.rfind("$HOME", 0) == 0) dir = home + dir.substr(5);
		if (!dir.empty() && dir[0] == '/' && fs::is_directory(dir, ec)) return dir;
	}
	if (fs::is_directory(home + "/" + name, ec)) return home + "/" + name;
	return home;
}

}  // namespace

std::string pictures_dir(const std::string &home, const std::string &config_home) {
	return user_dir("XDG_PICTURES_DIR", "Pictures", home, config_home);
}

std::string videos_dir(const std::string &home, const std::string &config_home) {
	return user_dir("XDG_VIDEOS_DIR", "Videos", home, config_home);
}

std::string last_line(const std::string &text) {
	const std::size_t end = text.find_last_not_of(" \r\n\t");
	if (end == std::string::npos) return {};
	const std::size_t start = text.rfind('\n', end);
	const std::size_t from = start == std::string::npos ? 0 : start + 1;
	return text.substr(from, end + 1 - from);
}

}  // namespace shot
