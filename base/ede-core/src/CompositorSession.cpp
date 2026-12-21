/*
 * Helpers for the EDE compositor session
 * Copyright (c) 2026 edelib authors. LGPL-2+.
 */

#include <edelib/CompositorSession.h>
#include <edelib/Db.h>
#include <edelib/Util.h>

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>
#include <filesystem>
#include <fstream>
#include <list>
#include <vector>

namespace edelib {

/* The package database may not be installed (a build tree, a test): then there are no defaults,
   only what the user has set. */
static bool open_db(Db &db, bool writable) {
	std::string package = Db::package_path();
	struct stat st;
	if(stat(package.c_str(), &st) != 0) package.clear();
	return db.open(package, Db::user_path(), writable);
}

/* Safeguard: how long to wait for one reply. */
static const int REPLY_TIMEOUT_S = 3;

std::string compositor_socket_path(void) {
	const char *runtime = getenv("XDG_RUNTIME_DIR");
	const char *display = getenv("WAYLAND_DISPLAY");
	if(!runtime || !display || runtime[0] != '/' || !*display || strchr(display, '/'))
		return std::string();
	return std::string(runtime) + "/ede-compositor-" + display + ".sock";
}

bool compositor_session(void) {
	std::string path = compositor_socket_path();
	struct stat st;
	return !path.empty() && stat(path.c_str(), &st) == 0 && S_ISSOCK(st.st_mode);
}

bool compositor_command(const std::string &line, std::string *reply) {
	if(reply) reply->clear();

	for(unsigned char c : line)
		if(c < 0x20 || c == 0x7f) return false;

	std::string path = compositor_socket_path();
	sockaddr_un address;
	memset(&address, 0, sizeof(address));
	address.sun_family = AF_UNIX;
	if(path.empty() || path.size() >= sizeof(address.sun_path)) return false;
	memcpy(address.sun_path, path.c_str(), path.size() + 1);

	int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
	if(fd < 0) return false;

	timeval timeout = {REPLY_TIMEOUT_S, 0};
	setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
	setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));

	bool ok = false;
	if(connect(fd, (sockaddr *)&address, sizeof(address)) == 0) {
		std::string out = line + "\n";
		size_t sent = 0;
		while(sent < out.size()) {
			ssize_t n = send(fd, out.data() + sent, out.size() - sent, MSG_NOSIGNAL);
			if(n <= 0) break;
			sent += (size_t)n;
		}

		std::string in;
		if(sent == out.size()) {
			while(in.find('\n') == std::string::npos) {
				char buf[256];
				ssize_t n = read(fd, buf, sizeof(buf));
				if(n <= 0) break;
				in.append(buf, (size_t)n);
			}
		}
		size_t nl = in.find('\n');
		if(nl != std::string::npos) {
			in.erase(nl);
			if(reply) *reply = in;
			ok = (in == "ok");
		}
	}
	close(fd);
	return ok;
}

/* VALUE of NAME=VALUE or NAME="VALUE" (shell syntax of /etc/default/keyboard) */
static bool shell_assignment(const std::string &line, const char *name, std::string &value) {
	size_t i = line.find_first_not_of(" \t");
	size_t len = strlen(name);
	if(i == std::string::npos || line.compare(i, len, name) != 0 || line.size() <= i + len || line[i + len] != '=')
		return false;

	std::string v = line.substr(i + len + 1);
	size_t e = v.find_last_not_of(" \t\r");
	v = (e == std::string::npos) ? "" : v.substr(0, e + 1);
	if(v.size() >= 2 && (v[0] == '"' || v[0] == '\'') && v.back() == v[0])
		v = v.substr(1, v.size() - 2);
	value = v;
	return true;
}

SystemKeyboard system_keyboard(const char *path) {
	SystemKeyboard k;
	std::ifstream in(path ? path : "/etc/default/keyboard");
	std::string line, v;

	while(std::getline(in, line)) {
		if(shell_assignment(line, "XKBMODEL", v)) k.model = v;
		else if(shell_assignment(line, "XKBLAYOUT", v)) k.layout = v;
		else if(shell_assignment(line, "XKBVARIANT", v)) k.variant = v;
		else if(shell_assignment(line, "XKBOPTIONS", v)) k.options = v;
	}

	/* a system that has no such file may still export the variables */
	if(k.layout.empty()) {
		const char *e;
		if((e = getenv("XKB_DEFAULT_MODEL"))) k.model = e;
		if((e = getenv("XKB_DEFAULT_LAYOUT"))) k.layout = e;
		if((e = getenv("XKB_DEFAULT_VARIANT"))) k.variant = e;
		if((e = getenv("XKB_DEFAULT_OPTIONS"))) k.options = e;
	}
	return k;
}

std::string compositor_setting(std::string_view key, std::string_view fallback) {
	Db db;
	if(open_db(db, false)) {
		std::optional<std::string> v = db.get(key);
		if(v) return *v;
	}

	if(key == "keyboard.layout" || key == "keyboard.variant" || key == "keyboard.options") {
		SystemKeyboard k = system_keyboard();
		const std::string &s = (key == "keyboard.layout") ? k.layout : (key == "keyboard.variant") ? k.variant : k.options;
		if(!s.empty() || key != "keyboard.layout") return s;
	}
	return std::string(fallback);
}

bool compositor_setting_set(std::string_view key, std::string_view value) {
	Db db;
	if(!open_db(db, true) || !db.set(key, value)) return false;
	db.close();

	if(!compositor_session()) return true;
	return compositor_command("set " + std::string(key) + (value.empty() ? "" : " " + std::string(value)));
}

bool compositor_binding_set(std::string_view combo, std::string_view action, std::string_view arg) {
	/* what a line of the IPC cannot carry is refused before anything is saved */
	for(std::string_view t : {combo, action, arg})
		for(unsigned char c : t)
			if(c < 0x20 || c == 0x7f) return false;
	if(combo.empty() || action.empty()) return false;

	/* the compositor first: it knows the combos and the actions, so a bad one is not saved */
	if(compositor_session() && !compositor_command("bind " + std::string(combo) + " " + std::string(action) +
	   (arg.empty() ? "" : " " + std::string(arg))))
		return false;

	Db db;
	return open_db(db, true) && db.bind(combo, action, arg);
}

bool compositor_binding_remove(std::string_view combo) {
	for(unsigned char c : combo)
		if(c < 0x20 || c == 0x7f) return false;
	if(combo.empty()) return false;

	Db db;
	if(!open_db(db, true) || !db.unbind(combo)) return false;
	db.close();

	return !compositor_session() || compositor_command("unbind " + std::string(combo));
}

/* the sizes an Xcursor file has images of (format: Xcursor(3)); empty if it is not one */
static std::set<int> xcursor_sizes(const std::string &path) {
	std::set<int> sizes;
	std::ifstream f(path, std::ios::binary);

	/* all numbers are 32 bit little endian */
	auto number = [&f]() {
		unsigned char b[4] = {0, 0, 0, 0};
		f.read((char *)b, 4);
		return (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
	};

	char magic[4] = {0};
	f.read(magic, 4);
	if(!f || memcmp(magic, "Xcur", 4) != 0) return sizes;

	number(); /* header size */
	number(); /* version */
	uint32_t entries = number();
	for(uint32_t i = 0; i < entries && i < 4096 && f; i++) {
		uint32_t type = number(), size = number();
		number(); /* position */
		if(f && type == 0xfffd0002u && size >= 8 && size <= 128)
			sizes.insert((int)size);
	}
	return sizes;
}

/* where cursor themes are looked for, the user's first */
static std::vector<std::string> cursor_roots() {
	std::list<std::string> dirs;
	system_data_dirs(dirs);
	dirs.push_front(user_data_dir());

	std::vector<std::string> roots;
	const char *home = getenv("HOME");
	if(home) roots.push_back(std::string(home) + "/.icons");
	for(const std::string &d : dirs) roots.push_back(d + "/icons");
	return roots;
}

/* the theme that <theme> takes its cursors from according to its index.theme, or "" */
static std::string inherited_theme(const std::vector<std::string> &roots, const std::string &theme) {
	for(const std::string &r : roots) {
		std::ifstream index(r + "/" + theme + "/index.theme");
		std::string line;
		while(std::getline(index, line))
			if(line.compare(0, 9, "Inherits=") == 0)
				return line.substr(9, line.find_first_of(",;", 9) - 9);
	}
	return "";
}

/* the sizes of the arrow of a cursor theme, or of the theme it inherits from */
static std::set<int> theme_sizes(const std::string &theme, int depth) {
	std::vector<std::string> roots = cursor_roots();

	for(const std::string &r : roots) {
		for(const char *name : { "/cursors/left_ptr", "/cursors/default" }) {
			std::set<int> sizes = xcursor_sizes(r + "/" + theme + name);
			if(!sizes.empty()) return sizes;
		}
	}

	std::string parent = depth < 4 ? inherited_theme(roots, theme) : "";
	return parent.empty() ? std::set<int>() : theme_sizes(parent, depth + 1);
}

std::string cursor_theme_default() {
	std::vector<std::string> roots = cursor_roots();
	std::string theme = "default";

	for(int depth = 0; depth < 5 && !theme.empty(); depth++) {
		for(const std::string &r : roots) {
			std::error_code ec;
			if(std::filesystem::is_directory(r + "/" + theme + "/cursors", ec)) return theme;
		}
		theme = inherited_theme(roots, theme);
	}
	return "";
}

std::set<int> cursor_theme_sizes(std::string_view theme) {
	return theme_sizes(theme.empty() ? std::string("default") : std::string(theme), 0);
}

}
