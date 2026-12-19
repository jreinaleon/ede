/*
 * Helpers for the labwc Wayland session
 * Copyright (c) 2026 edelib authors
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this library. If not, see <http://www.gnu.org/licenses/>.
 */

#include <edelib/LabwcSession.h>
#include <edelib/CompositorSession.h>
#include <edelib/Util.h>
#include <filesystem>

#include <stdlib.h>
#include <signal.h>
#include <string.h>
#include <stdio.h>
#include <fstream>
#include <sstream>
#include <vector>

namespace edelib {

bool wayland_session(void) {
	const char *wl = getenv("WAYLAND_DISPLAY");
	return wl && *wl;
}

std::string labwc_environment_path(void) {
	return user_config_dir() + "/labwc/environment";
}

/* "NAME=value" or "NAME = value"; comments and blank lines are kept untouched */
static bool line_is(const std::string &line, const char *name, std::string *value) {
	size_t i = line.find_first_not_of(" \t");
	if(i == std::string::npos || line[i] == '#') return false;

	size_t len = strlen(name);
	if(line.compare(i, len, name) != 0) return false;

	size_t eq = line.find_first_not_of(" \t", i + len);
	if(eq == std::string::npos || line[eq] != '=') return false;

	if(value) {
		std::string v = line.substr(eq + 1);
		size_t b = v.find_first_not_of(" \t");
		size_t e = v.find_last_not_of(" \t\r");
		*value = (b == std::string::npos) ? "" : v.substr(b, e - b + 1);
	}
	return true;
}

bool labwc_environment_get(const char *name, std::string &value) {
	std::ifstream in(labwc_environment_path());
	if(!in) return false;

	std::string line, v;
	bool found = false;
	while(std::getline(in, line)) {
		/* the last assignment wins, as in a shell */
		if(line_is(line, name, &v)) {
			value = v;
			found = true;
		}
	}
	return found;
}

bool labwc_environment_set(const char *name, const char *value) {
	std::string path = labwc_environment_path();
	std::vector<std::string> lines;
	bool replaced = false;

	{
		std::ifstream in(path);
		std::string line;
		while(std::getline(in, line)) {
			if(line_is(line, name, NULL)) {
				if(replaced) continue; /* drop duplicates */
				line = std::string(name) + "=" + value;
				replaced = true;
			}
			lines.push_back(line);
		}
	}

	if(!replaced)
		lines.push_back(std::string(name) + "=" + value);

	std::string dir = user_config_dir() + "/labwc";
	std::error_code ec;
	std::filesystem::create_directories(dir, ec);

	std::string tmp = path + ".tmp";
	{
		std::ofstream out(tmp, std::ios::trunc);
		if(!out) return false;
		for(const std::string &l : lines)
			out << l << '\n';
		if(!out) return false;
	}
	return rename(tmp.c_str(), path.c_str()) == 0;
}

bool labwc_reconfigure(void) {
	const char *pid = getenv("LABWC_PID");
	if(!pid || !*pid) return false;

	char *end = NULL;
	long p = strtol(pid, &end, 10);
	if(!end || *end || p <= 1) return false;

	return kill((pid_t)p, SIGHUP) == 0;
}

std::string session_keyboard_layout(void) {
	std::string layout;
	if(compositor_session()) {
		layout = compositor_setting("keyboard.layout");
	} else if(!labwc_environment_get("XKB_DEFAULT_LAYOUT", layout)) {
		const char *env = getenv("XKB_DEFAULT_LAYOUT");
		if(env) layout = env;
	}

	size_t comma = layout.find(',');
	if(comma != std::string::npos) layout.erase(comma);
	return layout;
}

}
