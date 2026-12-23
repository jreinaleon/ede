// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "record.h"

#include "capture.h"

#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <filesystem>
#include <sys/file.h>
#include <unistd.h>

namespace shot {

std::string even_geometry(const std::string &text) {
	int x = 0, y = 0, w = 0, h = 0;
	if (!valid_geometry(text) || std::sscanf(text.c_str(), "%d,%d %dx%d", &x, &y, &w, &h) != 4) return {};
	w -= w % 2;
	h -= h % 2;
	if (w <= 0 || h <= 0) return {};
	return std::to_string(x) + "," + std::to_string(y) + " " + std::to_string(w) + "x" + std::to_string(h);
}

std::vector<std::string> recorder_command(const std::string &file, const std::string &geometry,
                                          bool sound, const std::string &source) {
	// yuv420p: what every player reads. -D: frames even if nothing moves, or a still screen
	// would give a video shorter than the time recorded
	std::vector<std::string> argv;
	argv.reserve(10);  // also keeps GCC 13 from a false -Warray-bounds
	argv.insert(argv.end(), {"wf-recorder", "-D", "-x", "yuv420p", "-f", file});
	if (!geometry.empty()) {
		argv.push_back("-g");
		argv.push_back(geometry);
	}
	if (sound) argv.push_back(source.empty() ? "-a" : "--audio=" + source);
	return argv;
}

std::string video_path(const std::string &dir, std::time_t when) {
	std::tm tm{};
	localtime_r(&when, &tm);
	char text[64];
	if (std::strftime(text, sizeof(text), "Recording_%Y-%m-%d_%H-%M-%S", &tm) == 0) text[0] = '\0';
	const std::string base = dir + "/" + (text[0] ? text : "Recording");
	std::string path = base + ".mp4";
	std::error_code ec;
	for (int n = 2; std::filesystem::exists(path, ec); n++) path = base + "_" + std::to_string(n) + ".mp4";
	return path;
}

std::string elapsed(long seconds) {
	if (seconds < 0) seconds = 0;
	char text[32];
	if (seconds >= 3600)
		std::snprintf(text, sizeof(text), "%ld:%02ld:%02ld", seconds / 3600, seconds / 60 % 60, seconds % 60);
	else
		std::snprintf(text, sizeof(text), "%ld:%02ld", seconds / 60, seconds % 60);
	return text;
}

int lock_recording(const std::string &path) {
	const int fd = open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
	if (fd < 0) return -1;
	const std::string pid = std::to_string(getpid()) + "\n";
	if (flock(fd, LOCK_EX | LOCK_NB) != 0 || ftruncate(fd, 0) != 0 ||
	    write(fd, pid.data(), pid.size()) != ssize_t(pid.size())) {
		close(fd);
		return -1;
	}
	return fd;
}

pid_t recording_process(const std::string &path) {
	const int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
	if (fd < 0) return 0;
	pid_t pid = 0;
	if (flock(fd, LOCK_SH | LOCK_NB) != 0) {
		char text[32] = {};
		if (read(fd, text, sizeof(text) - 1) > 0) {
			const long n = std::strtol(text, nullptr, 10);
			// never 0, 1 or a negative: kill() would reach more than one process
			if (n > 1) pid = pid_t(n);
		}
	}
	close(fd);
	return pid;
}

}  // namespace shot
