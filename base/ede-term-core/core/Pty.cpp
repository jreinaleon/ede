// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Pty.h"

#include <fcntl.h>
#include <pty.h>
#include <pwd.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

#include <cerrno>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>

namespace edeterm {

std::string user_shell() {
	const char *env = std::getenv("SHELL");
	if (env && *env && access(env, X_OK) == 0) return env;
	const passwd *pw = getpwuid(getuid());
	if (pw && pw->pw_shell && access(pw->pw_shell, X_OK) == 0) return pw->pw_shell;
	return "/bin/sh";
}

bool Pty::start(const std::vector<std::string> &argv, const std::string &cwd, int rows, int cols,
                std::string &error) {
	close();
	std::vector<std::string> args = argv.empty() ? std::vector<std::string>{user_shell()} : argv;
	std::vector<char *> c_args;
	for (auto &a : args) c_args.push_back(a.data());
	c_args.push_back(nullptr);

	winsize size{};
	size.ws_row = (unsigned short)rows;
	size.ws_col = (unsigned short)cols;
	const pid_t pid = forkpty(&fd_, nullptr, nullptr, &size);
	if (pid < 0) {
		error = std::strerror(errno);
		fd_ = -1;
		return false;
	}
	if (pid == 0) {
		closefrom(3);
		for (int s = 1; s < NSIG; s++) signal(s, SIG_DFL);
		sigset_t none;
		sigemptyset(&none);
		sigprocmask(SIG_SETMASK, &none, nullptr);
		termios t;
		if (tcgetattr(0, &t) == 0) {
			t.c_iflag |= IUTF8;
			tcsetattr(0, TCSANOW, &t);
		}
		setenv("TERM", "xterm-256color", 1);
		setenv("COLORTERM", "truecolor", 1);
		unsetenv("LINES");
		unsetenv("COLUMNS");
		if (!cwd.empty() && chdir(cwd.c_str()) != 0) {
			std::fprintf(stderr, "%s: %s\r\n", cwd.c_str(), std::strerror(errno));
			_exit(126);
		}
		execvp(c_args[0], c_args.data());
		std::fprintf(stderr, "%s: %s\r\n", c_args[0], std::strerror(errno));
		_exit(127);
	}
	pid_ = pid;
	fcntl(fd_, F_SETFL, fcntl(fd_, F_GETFL) | O_NONBLOCK);
	fcntl(fd_, F_SETFD, FD_CLOEXEC);
	return true;
}

void Pty::resize(int rows, int cols) {
	if (fd_ < 0) return;
	winsize size{};
	size.ws_row = (unsigned short)rows;
	size.ws_col = (unsigned short)cols;
	ioctl(fd_, TIOCSWINSZ, &size);
}

long Pty::read(char *data, size_t size) {
	if (fd_ < 0) return -1;
	const ssize_t n = ::read(fd_, data, size);
	if (n > 0) return n;
	return n < 0 && (errno == EAGAIN || errno == EINTR) ? 0 : -1;
}

long Pty::write(const char *data, size_t size) {
	if (fd_ < 0) return -1;
	const ssize_t n = ::write(fd_, data, size);
	if (n >= 0) return n;
	return errno == EAGAIN || errno == EINTR ? 0 : -1;
}

std::optional<int> Pty::wait() {
	if (pid_ <= 0) return std::nullopt;
	int status = 0;
	const pid_t got = waitpid(pid_, &status, WNOHANG);
	if (got == 0 || (got < 0 && errno == EINTR)) return std::nullopt;
	pid_ = -1;
	if (got < 0) return 0;  // somebody else collected it
	return WIFSIGNALED(status) ? 128 + WTERMSIG(status) : WEXITSTATUS(status);
}

void Pty::close() {
	if (pid_ > 0) {
		const pid_t front = fd_ >= 0 ? tcgetpgrp(fd_) : -1;
		if (front > 1 && front != pid_) kill(-front, SIGHUP);
		kill(-pid_, SIGHUP);
	}
	if (fd_ >= 0) ::close(fd_);
	fd_ = -1;
	if (pid_ > 0) {
		// give it a moment to leave, then insist
		for (int i = 0; i < 20 && !wait(); i++) usleep(10000);
		if (pid_ > 0) {
			kill(-pid_, SIGKILL);
			waitpid(pid_, nullptr, 0);
			pid_ = -1;
		}
	}
}

std::string Pty::foreground() const {
	if (fd_ < 0 || pid_ <= 0) return {};
	const pid_t front = tcgetpgrp(fd_);
	if (front <= 1 || front == pid_) return {};
	std::ifstream in("/proc/" + std::to_string(front) + "/comm");
	std::string name;
	std::getline(in, name);
	return name;
}

bool Pty::at_prompt() const {
	if (fd_ < 0 || pid_ <= 0 || tcgetpgrp(fd_) != pid_) return false;
	std::ifstream in("/proc/" + std::to_string(pid_) + "/comm");
	std::string name;
	std::getline(in, name);
	return name == "bash" || name == "zsh" || name == "fish";
}

std::string Pty::cwd() const {
	if (fd_ < 0 || pid_ <= 0) return {};
	const pid_t front = tcgetpgrp(fd_);
	for (pid_t p : {front, pid_}) {
		if (p <= 1) continue;
		char path[PATH_MAX];
		const ssize_t n = readlink(("/proc/" + std::to_string(p) + "/cwd").c_str(), path, sizeof path);
		if (n > 0 && n < ssize_t(sizeof path)) return std::string(path, n);
	}
	return {};
}

}  // namespace edeterm
