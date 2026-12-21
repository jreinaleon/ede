// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
// What the greeter, ede-login-conf and ede-login-admin share: the settings database, the accounts that can log in and the Wayland sessions that can be started.
#pragma once

#include <map>
#include <string>
#include <utility>
#include <vector>

// the wallpapers of the installed greeter
#define EDE_WALLPAPERS EDE_GREETER_BINDIR "/../share/wallpapers"
#define LOGIN_STATE_FILE  "/var/lib/greetd/ede-greeter.state"

using KeyValues = std::map<std::string, std::string>;

// The colours of the login screen and their values when the settings say nothing
inline constexpr std::pair<const char *, const char *> LOGIN_COLORS[] = {
	{"background_color", "#2e3b4e"},
	{"card_color", "#f6f7f9"},
	{"text_color", "#1f252e"},
	{"accent_color", "#2f6fb0"},
};

struct Session {
	std::string id;    // file name without .desktop
	std::string name;
	std::string exec;
};

KeyValues   parse_key_values(const std::string &text);
KeyValues   read_key_values(const std::string &path);
std::string write_key_values(const KeyValues &kv);
bool        save_file(const std::string &path, const std::string &text, unsigned mode);

std::string value_or(const KeyValues &kv, const std::string &key, const std::string &dflt);
int         int_value(const KeyValues &kv, const std::string &key, int dflt, int min, int max);
bool        flag(const KeyValues &kv, const std::string &key, bool dflt);
std::vector<std::string> split_list(const std::string &s);

// Regular accounts with a login shell, sorted by name
std::vector<std::string> login_users();
// Wayland sessions; the first directory that has a file name wins
std::vector<Session>     wayland_sessions();

// The settings are a database of their own (docs/databases.md): <greeter prefix>/etc/ede/greeter.db
std::string installed_config_path();
KeyValues   read_config(const std::string &path);
// Writes a new database and puts it in place of the old one
bool        write_config(const std::string &path, const KeyValues &kv);

// EDE_GREETER_CONF / EDE_GREETER_STATE replace the paths (tests of the greeter only;
// ede-login-admin always writes installed_config_path())
std::string config_path();
std::string state_path();
