// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "clip.h"

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

extern char **environ;

namespace keys {

namespace {

// runs a program with a pipe to its input (\p in) or from its output (\p out); -1 on failure
pid_t spawn(const std::vector<const char *> &args, int *in, int *out) {
	int fds[2];
	if (pipe2(fds, O_CLOEXEC) != 0) return -1;
	posix_spawn_file_actions_t actions;
	posix_spawn_file_actions_init(&actions);
	posix_spawn_file_actions_adddup2(&actions, in ? fds[0] : fds[1], in ? 0 : 1);
	if (in) posix_spawn_file_actions_addopen(&actions, 1, "/dev/null", O_WRONLY, 0);
	std::vector<char *> argv;
	for (const char *a : args) argv.push_back(const_cast<char *>(a));
	argv.push_back(nullptr);
	pid_t pid = -1;
	const int failed = posix_spawnp(&pid, argv[0], &actions, nullptr, argv.data(), environ);
	posix_spawn_file_actions_destroy(&actions);
	close(in ? fds[0] : fds[1]);
	if (failed) {
		close(in ? fds[1] : fds[0]);
		return -1;
	}
	*(in ? in : out) = in ? fds[1] : fds[0];
	return pid;
}

std::string help_of_wl_copy() {
	std::string text;
	int fd = -1;
	const pid_t pid = spawn({"wl-copy", "--help"}, nullptr, &fd);
	if (pid < 0) return text;
	char buffer[512];
	for (ssize_t n; (n = read(fd, buffer, sizeof(buffer))) > 0 || (n < 0 && errno == EINTR);)
		if (n > 0) text.append(buffer, static_cast<std::size_t>(n));
	close(fd);
	while (waitpid(pid, nullptr, 0) < 0 && errno == EINTR) {
	}
	return text;
}

const std::string &help() {
	static const std::string text = help_of_wl_copy();
	return text;
}

}  // namespace

bool Clipboard::available() { return !help().empty(); }

bool Clipboard::can_mark_sensitive() { return help().find("--sensitive") != std::string::npos; }

bool Clipboard::copy(const std::string &text, bool sensitive) {
	clear();
	// the input can end before all of it is read
	std::signal(SIGPIPE, SIG_IGN);
	std::vector<const char *> args = {"wl-copy", "--foreground", "--type", "text/plain;charset=utf-8"};
	if (sensitive && can_mark_sensitive()) args.push_back("--sensitive");
	int fd = -1;
	pid_ = spawn(args, &fd, nullptr);
	if (pid_ < 0) return false;
	bool ok = true;
	for (std::size_t done = 0; ok && done < text.size();) {
		const ssize_t n = write(fd, text.data() + done, text.size() - done);
		if (n > 0) done += static_cast<std::size_t>(n);
		else ok = n < 0 && errno == EINTR;
	}
	close(fd);
	if (!ok) clear();
	return ok;
}

bool Clipboard::holds() {
	if (pid_ < 0) return false;
	if (waitpid(pid_, nullptr, WNOHANG) == 0) return true;
	pid_ = -1;
	return false;
}

void Clipboard::clear() {
	if (!holds()) return;
	kill(pid_, SIGTERM);
	while (waitpid(pid_, nullptr, 0) < 0 && errno == EINTR) {
	}
	pid_ = -1;
}

}  // namespace keys
