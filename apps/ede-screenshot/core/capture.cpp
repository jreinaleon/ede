// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "capture.h"

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <spawn.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

namespace shot {

namespace {

// Safeguard: no program run here says more than this
constexpr std::size_t MAX_OUTPUT = 64 * 1024;

// The input as a file in memory: nothing blocks, whatever its size and the child's reading
int memory_file(const std::string &text) {
	const int fd = memfd_create("ede-screenshot", MFD_CLOEXEC);
	if (fd < 0) return -1;
	if (write(fd, text.data(), text.size()) != ssize_t(text.size()) || lseek(fd, 0, SEEK_SET) != 0) {
		close(fd);
		return -1;
	}
	return fd;
}

}  // namespace

Child::~Child() { stop(); }

void Child::stop() {
	if (pid_ > 0) {
		kill(pid_, SIGKILL);
		while (waitpid(pid_, nullptr, 0) < 0 && errno == EINTR) {}
		pid_ = -1;
	}
	for (int *fd : {&out_fd_, &err_fd_})
		if (*fd >= 0) {
			close(*fd);
			*fd = -1;
		}
}

void Child::interrupt() {
	if (pid_ > 0) kill(pid_, SIGINT);
}

bool Child::start(const std::vector<std::string> &argv, const std::string &input,
                  const std::string &input_file, bool capture) {
	stop();
	out_.clear();
	err_.clear();
	ok_ = false;
	if (argv.empty()) return false;

	const int in = input_file.empty() ? memory_file(input) : open(input_file.c_str(), O_RDONLY | O_CLOEXEC);
	if (in < 0) return false;
	int out[2] = {-1, -1}, err[2] = {-1, -1};
	if (capture && (pipe2(out, O_CLOEXEC) != 0 || pipe2(err, O_CLOEXEC) != 0)) {
		for (int fd : {in, out[0], out[1], err[0], err[1]})
			if (fd >= 0) close(fd);
		return false;
	}

	posix_spawn_file_actions_t actions;
	posix_spawn_file_actions_init(&actions);
	posix_spawn_file_actions_adddup2(&actions, in, 0);
	if (capture) {
		posix_spawn_file_actions_adddup2(&actions, out[1], 1);
		posix_spawn_file_actions_adddup2(&actions, err[1], 2);
	} else {
		posix_spawn_file_actions_addopen(&actions, 1, "/dev/null", O_WRONLY, 0);
		posix_spawn_file_actions_addopen(&actions, 2, "/dev/null", O_WRONLY, 0);
	}
	std::vector<char *> args;
	for (const std::string &a : argv) args.push_back(const_cast<char *>(a.c_str()));
	args.push_back(nullptr);
	pid_t pid = -1;
	const int rc = posix_spawnp(&pid, args[0], &actions, nullptr, args.data(), environ);
	posix_spawn_file_actions_destroy(&actions);
	close(in);
	if (capture) {
		close(out[1]);
		close(err[1]);
		fcntl(out[0], F_SETFL, O_NONBLOCK);
		fcntl(err[0], F_SETFL, O_NONBLOCK);
		out_fd_ = out[0];
		err_fd_ = err[0];
	}
	if (rc != 0) {
		stop();
		return false;
	}
	pid_ = pid;
	return true;
}

void Child::drain(int &fd, std::string &into) {
	char buf[4096];
	while (fd >= 0) {
		const ssize_t n = read(fd, buf, sizeof(buf));
		if (n > 0) {
			into.append(buf, std::size_t(n));
			// the end is what matters: a failing program says why last
			if (into.size() > MAX_OUTPUT) into.erase(0, into.size() - MAX_OUTPUT);
		} else if (n < 0 && errno == EINTR) {
			continue;
		} else {
			if (n == 0 || errno != EAGAIN) {
				close(fd);
				fd = -1;
			}
			return;
		}
	}
}

bool Child::poll() {
	if (pid_ <= 0) return true;
	drain(out_fd_, out_);
	drain(err_fd_, err_);
	int status = 0;
	const pid_t got = waitpid(pid_, &status, WNOHANG);
	if (got == 0) return false;
	ok_ = got == pid_ && WIFEXITED(status) && WEXITSTATUS(status) == 0;
	drain(out_fd_, out_);
	drain(err_fd_, err_);
	pid_ = -1;
	stop();  // closes the pipes
	return true;
}

bool have_program(const std::string &name) {
	const char *path = std::getenv("PATH");
	const std::string dirs = path ? path : "";
	for (std::size_t pos = 0; pos < dirs.size();) {
		std::size_t end = dirs.find(':', pos);
		if (end == std::string::npos) end = dirs.size();
		if (end > pos && access((dirs.substr(pos, end - pos) + "/" + name).c_str(), X_OK) == 0) return true;
		pos = end + 1;
	}
	return false;
}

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
