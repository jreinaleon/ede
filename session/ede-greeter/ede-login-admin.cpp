// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
// ede-login-admin apply: the only part of the login that runs as root (ede-login-conf calls
// it through pkexec). It reads key=value lines from stdin, checks every one and writes
// greeter.db and /etc/greetd/config.toml; then it enables or disables greetd.
#include <edelib/Ede.h> /* config.h: PREFIX */
#include <edelib/Nls.h>
#include "LoginConfig.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <pwd.h>
#include <grp.h>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>


extern char **environ;
namespace fs = std::filesystem;

#define GREETD_CONFIG "/etc/greetd/config.toml"

static int die(const std::string &why) {
	std::fprintf(stderr, _("ede-login-admin: %s\n"), why.c_str());
	return 1;
}

static std::string toml(const std::string &s) {
	std::string out = "\"";
	for (const char c : s) {
		if (static_cast<unsigned char>(c) < 0x20)
			continue;
		if (c == '"' || c == '\\')
			out += '\\';
		out += c;
	}
	return out + "\"";
}

// Read the picture with the rights of the user who asked, so that root cannot be used to
// publish a file that the user cannot read.
static bool read_as_caller(const std::string &path, std::string &data) {
	const char *id = std::getenv("PKEXEC_UID");
	const passwd *p = id ? getpwuid(static_cast<uid_t>(std::strtoul(id, nullptr, 10))) : nullptr;
	if (geteuid() == 0 && p && p->pw_uid != 0 &&
	    (initgroups(p->pw_name, p->pw_gid) != 0 || setegid(p->pw_gid) != 0 || seteuid(p->pw_uid) != 0))
		return false;
	const int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NONBLOCK);
	struct stat st{};
	bool ok = fd >= 0 && fstat(fd, &st) == 0 && S_ISREG(st.st_mode) && st.st_size < 20 * 1024 * 1024;
	if (ok) {
		data.resize(static_cast<size_t>(st.st_size));
		ok = read(fd, data.data(), data.size()) == st.st_size;
	}
	if (fd >= 0)
		close(fd);
	if (seteuid(0) != 0 || setegid(0) != 0)
		return false;
	const gid_t root = 0;
	setgroups(1, &root);
	return ok;
}

static bool is_picture(const std::string &d) {
	return d.starts_with("\x89PNG") || d.starts_with("\xff\xd8\xff") || d.starts_with("<?xml") ||
	       d.starts_with("<svg");
}

// Whether _greetd can open the file: readable by everybody, in folders everybody can enter
static bool readable_by_all(const std::string &path) {
	std::error_code ec;
	const fs::path real = fs::canonical(path, ec);
	struct stat st{};
	if (ec || stat(real.c_str(), &st) != 0 || !S_ISREG(st.st_mode) || !(st.st_mode & S_IROTH))
		return false;
	for (fs::path dir = real.parent_path(); dir != dir.root_path(); dir = dir.parent_path())
		if (stat(dir.c_str(), &st) != 0 || !(st.st_mode & S_IXOTH))
			return false;
	return true;
}

static bool systemctl(const char *verb) {
	const char *argv[] = {"/usr/bin/systemctl", verb, "greetd.service", nullptr};
	pid_t pid = 0;
	int status = 0;
	return posix_spawn(&pid, argv[0], nullptr, nullptr, const_cast<char **>(argv), environ) == 0 &&
	       waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

int main(int argc, char **argv) {
	if (argc == 2 && std::string(argv[1]) == "--version") {
		std::puts("ede-login-admin " EDE_PROGRAM_VERSION);
		return 0;
	}
	/* the messages reach ede-login-conf, so they use its translations */
	edelib::nls_support_init("ede-login-conf", PREFIX "/share/locale");
	if (argc != 2 || std::string(argv[1]) != "apply")
		return die(_("usage: ede-login-admin apply < settings"));
	if (geteuid() != 0)
		return die(_("it must run as root"));
	umask(022);

	const std::string input{std::istreambuf_iterator<char>(std::cin), {}};
	const KeyValues in = parse_key_values(input);
	const std::vector<std::string> users = login_users();
	const std::vector<Session> sessions = wayland_sessions();
	auto known_user = [&](const std::string &u) {
		return std::find(users.begin(), users.end(), u) != users.end();
	};
	auto session = [&](const std::string &id) -> const Session * {
		for (const Session &s : sessions)
			if (s.id == id)
				return &s;
		return nullptr;
	};

	KeyValues out;
	for (const auto &[key, dflt] : LOGIN_COLORS) {
		const std::string color = value_or(in, key, dflt);
		if (color.size() != 7 || color[0] != '#' ||
		    !std::all_of(color.begin() + 1, color.end(), [](unsigned char c) { return std::isxdigit(c); }))
			return die(_("bad colour: ") + std::string(key));
		out[key] = color;
	}
	out["darken"] = std::to_string(int_value(in, "darken", 28, 0, 90));
	for (const char *key : {"show_clock", "show_avatar", "show_session", "show_keyboard", "show_suspend",
	                        "remember_user", "show_user_list"})
		out[key] = flag(in, key, true) ? "1" : "0";
	out["font_size"] = std::to_string(int_value(in, "font_size", 14, 10, 24));

	std::string hidden;
	for (const std::string &u : split_list(value_or(in, "hidden_users", "")))
		if (known_user(u))
			hidden += (hidden.empty() ? "" : ",") + u;
	out["hidden_users"] = hidden;

	std::string layouts;
	for (const std::string &l : split_list(value_or(in, "keyboard_layouts", ""))) {
		if (l.size() > 16 || !std::all_of(l.begin(), l.end(), [](unsigned char c) { return std::isalnum(c) || c == '_'; }))
			return die(_("bad keyboard layout: ") + l);
		layouts += (layouts.empty() ? "" : ",") + l;
	}
	out["keyboard_layouts"] = layouts;

	const Session *dflt = session(value_or(in, "default_session", "ede"));
	if (!dflt)
		return die(_("unknown default session"));
	out["default_session"] = dflt->id;

	const bool autologin = flag(in, "autologin", false);
	const std::string auto_user = value_or(in, "autologin_user", "");
	if (autologin && !known_user(auto_user))
		return die(_("unknown autologin user"));
	out["autologin"] = autologin ? "1" : "0";
	out["autologin_user"] = autologin ? auto_user : "";

	std::error_code ec;
	const std::string image = value_or(in, "background_image", "");
	out["background_image"] = "";
	if (!image.empty()) {
		std::string ext = fs::path(image).extension().string();
		std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return std::tolower(c); });
		if (ext != ".png" && ext != ".jpg" && ext != ".jpeg" && ext != ".svg")
			return die(_("the picture must be PNG, JPEG or SVG"));
		// A picture the greeter can read stays where it is (a system wallpaper); any other
		// one is copied to the wallpapers of the installed greeter.
		if (readable_by_all(image)) {
			out["background_image"] = image;
		} else {
			std::string data;
			if (!read_as_caller(image, data) || !is_picture(data))
				return die(_("cannot use the picture ") + image);
			const std::string folder = fs::path(EDE_WALLPAPERS).lexically_normal().string();
			fs::create_directories(folder, ec);
			const fs::path name = fs::path(image);
			std::string target;
			// another picture with the same name is not overwritten
			for (int i = 1;; i++) {
				const std::string suffix = i == 1 ? "" : "-" + std::to_string(i);
				target = folder + "/" + name.stem().string() + suffix +
				         name.extension().string();
				if (!fs::exists(target, ec))
					break;
				std::ifstream old(target, std::ios::binary);
				if (std::string(std::istreambuf_iterator<char>(old), {}) == data)
					break;
			}
			if (!save_file(target, data, 0644))
				return die(_("cannot write ") + target);
			out["background_image"] = target;
		}
	}

	if (!write_config(installed_config_path(), out))
		return die(_("cannot write ") + installed_config_path());

	// the configuration of greetd that was there before the first change is kept
	fs::copy_file(GREETD_CONFIG, GREETD_CONFIG ".orig", fs::copy_options::skip_existing, ec);
	std::string greetd = "# Written by ede-login-admin (EDE, \"Login screen\"). Original: config.toml.orig\n"
	                     "[terminal]\nvt = 7\n\n[default_session]\ncommand = " +
	                     toml(EDE_GREETER_BINDIR "/ede-greeter-session") + "\nuser = \"_greetd\"\n";
	if (autologin)
		greetd += "\n[initial_session]\ncommand = " + toml(dflt->exec) + "\nuser = " + toml(auto_user) + "\n";
	if (!save_file(GREETD_CONFIG, greetd, 0644))
		return die("cannot write " GREETD_CONFIG);

	// takes effect at the next boot: restarting greetd now would end the running session
	if (!systemctl(flag(in, "enabled", true) ? "enable" : "disable"))
		return die(_("systemctl failed"));
	return 0;
}
