// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "server.h"

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

namespace music {
namespace fs = std::filesystem;
namespace {

std::string env(const char *name) {
	const char *v = std::getenv(name);
	return v ? v : "";
}

// A value of the configuration file, between quotes
std::string quoted(const std::string &s) {
	std::string out = "\"";
	for (char c : s) {
		if (c == '"' || c == '\\') out += '\\';
		out += c;
	}
	return out + "\"";
}

bool run(const char *const argv[], std::string &error) {
	pid_t pid = 0;
	const int rc = posix_spawnp(&pid, argv[0], nullptr, nullptr, const_cast<char *const *>(argv), environ);
	if (rc != 0) {
		error = std::strerror(rc);
		return false;
	}
	int status = 0;
	while (waitpid(pid, &status, 0) < 0)
		if (errno != EINTR) return true;  // reaped elsewhere
	if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
		error = argv[0] + std::string(": exit ") + std::to_string(WIFEXITED(status) ? WEXITSTATUS(status) : -1);
		return false;
	}
	return true;
}

}  // namespace

std::string data_dir() {
	const std::string x = env("XDG_DATA_HOME");
	return (x.empty() || x[0] != '/' ? env("HOME") + "/.local/share" : x) + "/ede/music";
}

std::string socket_path() {
	const std::string run = env("XDG_RUNTIME_DIR");
	return (run.empty() ? data_dir() : run) + "/ede-mpd.sock";
}

std::string default_music_folder() {
	const std::string home = env("HOME");
	std::string config = env("XDG_CONFIG_HOME");
	if (config.empty()) config = home + "/.config";
	std::ifstream in(config + "/user-dirs.dirs");
	std::string line;
	while (std::getline(in, line)) {
		const std::string key = "XDG_MUSIC_DIR=\"";
		if (line.rfind(key, 0) != 0) continue;
		const std::size_t end = line.find('"', key.size());
		if (end == std::string::npos) break;
		std::string v = line.substr(key.size(), end - key.size());
		if (v.rfind("$HOME", 0) == 0) v = home + v.substr(5);
		if (!v.empty() && v[0] == '/' && v != home && v != home + "/") return v;
	}
	return home + "/Music";
}

bool write_config(const std::string &folder, std::string &error) {
	if (folder.empty() || folder[0] != '/' || folder.find_first_of("\r\n") != std::string::npos) {
		error = std::strerror(EINVAL);
		return false;
	}
	const std::string dir = data_dir();
	std::error_code ec;
	fs::create_directories(dir + "/playlists", ec);
	if (ec) {
		error = ec.message();
		return false;
	}
	chmod(dir.c_str(), 0700);
	// the sound system that is there
	const std::string run = env("XDG_RUNTIME_DIR");
	std::string output = "alsa";
	if (!run.empty() && fs::exists(run + "/pipewire-0", ec)) output = "pipewire";
	else if (!run.empty() && fs::exists(run + "/pulse/native", ec)) output = "pulse";
	std::ofstream out(dir + "/mpd.conf", std::ios::trunc);
	out << "# Written by ede-music: change it from its Settings window.\n"
	    << "music_directory " << quoted(folder) << "\n"
	    << "playlist_directory " << quoted(dir + "/playlists") << "\n"
	    << "db_file " << quoted(dir + "/database") << "\n"
	    << "state_file " << quoted(dir + "/state") << "\n"
	    << "sticker_file " << quoted(dir + "/stickers") << "\n"
	    << "pid_file " << quoted(dir + "/pid") << "\n"
	    << "log_file " << quoted(dir + "/log") << "\n"
	    << "bind_to_address " << quoted(socket_path()) << "\n"
	    << "auto_update \"yes\"\n"
	    << "restore_paused \"yes\"\n"
	    << "audio_output {\n\ttype \"" << output << "\"\n\tname \"ede-music\"\n\tmixer_type \"software\"\n}\n";
	out.close();
	if (!out) {
		error = std::strerror(errno);
		return false;
	}
	return true;
}

bool start_server(const std::string &folder, std::string &error) {
	if (!write_config(folder, error)) return false;
	const std::string conf = data_dir() + "/mpd.conf";
	const char *const argv[] = {"mpd", conf.c_str(), nullptr};
	return run(argv, error);
}

bool stop_server(std::string &error) {
	const std::string conf = data_dir() + "/mpd.conf";
	const char *const argv[] = {"mpd", "--kill", conf.c_str(), nullptr};
	return run(argv, error);
}

}  // namespace music
