// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
#include "LoginConfig.h"

#include <edelib/Db.h>

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <pwd.h>
#include <set>
#include <sstream>
#include <sys/stat.h>
#include <unistd.h>

namespace fs = std::filesystem;

static std::string trim(const std::string &s) {
	const auto a = s.find_first_not_of(" \t\r");
	if (a == std::string::npos)
		return "";
	return s.substr(a, s.find_last_not_of(" \t\r") - a + 1);
}

KeyValues parse_key_values(const std::string &text) {
	KeyValues kv;
	std::istringstream in(text);
	for (std::string line; std::getline(in, line);) {
		line = trim(line);
		const auto eq = line.find('=');
		if (line.empty() || line[0] == '#' || eq == std::string::npos)
			continue;
		kv[trim(line.substr(0, eq))] = trim(line.substr(eq + 1));
	}
	return kv;
}

KeyValues read_key_values(const std::string &path) {
	std::ifstream in(path);
	std::ostringstream all;
	all << in.rdbuf();
	return parse_key_values(all.str());
}

std::string write_key_values(const KeyValues &kv) {
	std::string out;
	for (const auto &[k, v] : kv)
		out += k + "=" + v + "\n";
	return out;
}

bool save_file(const std::string &path, const std::string &text, unsigned mode) {
	std::string tmp = path + ".XXXXXX";
	const int fd = mkstemp(tmp.data());
	if (fd < 0)
		return false;
	bool ok = write(fd, text.data(), text.size()) == static_cast<ssize_t>(text.size()) &&
	          fchmod(fd, mode) == 0 && fsync(fd) == 0;
	ok = close(fd) == 0 && ok;
	ok = ok && rename(tmp.c_str(), path.c_str()) == 0;
	if (!ok)
		unlink(tmp.c_str());
	return ok;
}

KeyValues read_config(const std::string &path) {
	KeyValues kv;
	edelib::Db db;
	if (db.open("", path))
		for (auto &[key, value] : db.list())
			kv[key] = value;
	return kv;
}

bool write_config(const std::string &path, const KeyValues &kv) {
	const std::string tmp = path + ".new";
	std::error_code ec;
	fs::create_directories(fs::path(path).parent_path(), ec);
	fs::remove(tmp, ec);
	edelib::Db db;
	bool ok = db.open("", tmp, true);
	for (const auto &[key, value] : kv)
		ok = ok && db.set(key, value);
	db.close();
	ok = ok && chmod(tmp.c_str(), 0644) == 0 && rename(tmp.c_str(), path.c_str()) == 0;
	if (!ok)
		fs::remove(tmp, ec);
	return ok;
}

std::string value_or(const KeyValues &kv, const std::string &key, const std::string &dflt) {
	const auto it = kv.find(key);
	return it == kv.end() ? dflt : it->second;
}

int int_value(const KeyValues &kv, const std::string &key, int dflt, int min, int max) {
	const std::string s = value_or(kv, key, "");
	int v = 0;
	const auto r = std::from_chars(s.data(), s.data() + s.size(), v);
	if (s.empty() || r.ec != std::errc() || r.ptr != s.data() + s.size())
		return dflt;
	return std::clamp(v, min, max);
}

bool flag(const KeyValues &kv, const std::string &key, bool dflt) {
	return int_value(kv, key, dflt ? 1 : 0, 0, 1) == 1;
}

std::vector<std::string> split_list(const std::string &s) {
	std::vector<std::string> out;
	std::istringstream in(s);
	for (std::string item; std::getline(in, item, ',');)
		if (item = trim(item); !item.empty())
			out.push_back(item);
	return out;
}

std::vector<std::string> login_users() {
	const KeyValues none;
	uid_t min = 1000, max = 60000;
	std::ifstream defs("/etc/login.defs");
	for (std::string line; std::getline(defs, line);) {
		std::istringstream words(line);
		std::string key;
		unsigned value = 0;
		if (words >> key >> value) {
			if (key == "UID_MIN")
				min = value;
			else if (key == "UID_MAX")
				max = value;
		}
	}

	std::vector<std::string> users;
	setpwent();
	while (const passwd *p = getpwent()) {
		const std::string shell = p->pw_shell ? p->pw_shell : "";
		if (p->pw_uid >= min && p->pw_uid <= max && !shell.ends_with("nologin") && !shell.ends_with("/false"))
			users.emplace_back(p->pw_name);
	}
	endpwent();
	std::sort(users.begin(), users.end());
	return users;
}

std::vector<Session> wayland_sessions() {
	std::vector<Session> sessions;
	std::set<std::string> seen;
	for (const char *dir : {"/usr/local/share/wayland-sessions", "/usr/share/wayland-sessions",
	                        EDE_BINDIR "/../share/wayland-sessions"}) {
		std::error_code ec;
		for (const auto &entry : fs::directory_iterator(dir, ec)) {
			if (entry.path().extension() != ".desktop")
				continue;
			Session s;
			s.id = entry.path().stem().string();
			bool main_group = false, hidden = false;
			std::ifstream in(entry.path());
			for (std::string line; std::getline(in, line);) {
				if (line.starts_with("["))
					main_group = line.starts_with("[Desktop Entry]");
				else if (!main_group)
					continue;
				else if (line.starts_with("Name="))
					s.name = line.substr(5);
				else if (line.starts_with("Exec="))
					s.exec = line.substr(5);
				else if (line == "Hidden=true" || line == "NoDisplay=true")
					hidden = true;
			}
			if (seen.insert(s.id).second && !hidden && !s.exec.empty()) {
				if (s.name.empty())
					s.name = s.id;
				sessions.push_back(s);
			}
		}
	}
	std::sort(sessions.begin(), sessions.end(),
	          [](const Session &a, const Session &b) { return a.name < b.name; });
	return sessions;
}

static std::string from_env(const char *name, const char *dflt) {
	const char *v = std::getenv(name);
	return v && *v ? v : dflt;
}

std::string installed_config_path() {
	return fs::path(EDE_GREETER_BINDIR "/../etc/ede/greeter.db").lexically_normal().string();
}

std::string config_path() {
	const std::string dflt = installed_config_path();
	return from_env("EDE_GREETER_CONF", dflt.c_str());
}
std::string state_path()  { return from_env("EDE_GREETER_STATE", LOGIN_STATE_FILE); }
