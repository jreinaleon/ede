// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "job.h"

#include <cerrno>
#include <csignal>
#include <cstring>
#include <filesystem>

#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

namespace fs = std::filesystem;

namespace arc {
namespace {

constexpr size_t MAX_OUTPUT = 64 * 1024 * 1024, MAX_ERRORS = 64 * 1024;

// a pipe that closes itself
struct Pipe {
	edelib::UniqueFd read, write;
	bool open() {
		int fd[2];
		if (pipe2(fd, O_CLOEXEC) != 0) return false;
		read.reset(fd[0]);
		write.reset(fd[1]);
		return true;
	}
};

}  // namespace

Job::~Job() { cancel(); }

bool Job::start(const Command &command) {
	if (running() || command.argv.empty() || command.argv[0].empty()) return false;
	gathered = Result();
	Pipe in_pipe, out_pipe, err_pipe;
	if (!in_pipe.open() || !out_pipe.open() || !err_pipe.open()) return false;
	posix_spawn_file_actions_t actions;
	posix_spawn_file_actions_init(&actions);
	posix_spawn_file_actions_adddup2(&actions, in_pipe.read.get(), 0);
	posix_spawn_file_actions_adddup2(&actions, out_pipe.write.get(), 1);
	posix_spawn_file_actions_adddup2(&actions, err_pipe.write.get(), 2);
	if (!command.directory.empty()) posix_spawn_file_actions_addchdir_np(&actions, command.directory.c_str());
	// its own session: no terminal to ask anything on, and cancel stops its children too
	posix_spawnattr_t attr;
	posix_spawnattr_init(&attr);
	sigset_t defaults;
	sigemptyset(&defaults);
	sigaddset(&defaults, SIGPIPE);
	posix_spawnattr_setsigdefault(&attr, &defaults);
	posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETSID | POSIX_SPAWN_SETSIGDEF);

	// UTF-8 names and dates that do not depend on the language
	std::vector<std::string> env;
	for (char **e = environ; *e; e++)
		if (std::strncmp(*e, "LC_", 3) != 0 && std::strncmp(*e, "LANG", 4) != 0) env.emplace_back(*e);
	env.emplace_back("LC_ALL=C.UTF-8");
	std::vector<std::string> args = command.argv;
	std::vector<char *> argv, envp;
	for (std::string &a : args) argv.push_back(a.data());
	for (std::string &e : env) envp.push_back(e.data());
	argv.push_back(nullptr);
	envp.push_back(nullptr);

	signal(SIGPIPE, SIG_IGN);
	pid_t child = -1;
	const int error = posix_spawn(&child, argv[0], &actions, &attr, argv.data(), envp.data());
	posix_spawn_file_actions_destroy(&actions);
	posix_spawnattr_destroy(&attr);
	// the child's ends are the child's alone
	in_pipe.read.reset();
	out_pipe.write.reset();
	err_pipe.write.reset();
	if (error != 0) return false;
	// a password is far smaller than the pipe
	size_t done = 0;
	while (done < command.input.size()) {
		const ssize_t n = write(in_pipe.write.get(), command.input.data() + done, command.input.size() - done);
		if (n <= 0) break;
		done += static_cast<size_t>(n);
	}
	in_pipe.write.reset();
	pid = child;
	out = std::move(out_pipe.read);
	err = std::move(err_pipe.read);
	fcntl(out.get(), F_SETFL, O_NONBLOCK);
	fcntl(err.get(), F_SETFL, O_NONBLOCK);
	return true;
}

void Job::drain(edelib::UniqueFd &fd, std::string &into, size_t limit) {
	char buffer[65536];
	while (fd) {
		const ssize_t n = read(fd.get(), buffer, sizeof(buffer));
		if (n > 0) {
			if (into.size() + static_cast<size_t>(n) <= limit) into.append(buffer, static_cast<size_t>(n));
			else if (&into == &gathered.output) gathered.too_long = true;
		} else if (n < 0 && errno == EINTR) {
			continue;
		} else {
			if (n == 0 || errno != EAGAIN) fd.reset();
			return;
		}
		// without a tty bsdtar asks for a passphrase again and again, for ever
		if (&into == &gathered.errors && into.find("Enter passphrase") != std::string::npos) {
			gathered.needs_password = true;
			kill_all();
			return;
		}
		if (gathered.too_long) {
			kill_all();
			return;
		}
	}
}

void Job::kill_all() {
	if (pid > 0) kill(-pid, SIGKILL);
}

bool Job::poll(Result &result) {
	if (pid <= 0) return false;
	drain(err, gathered.errors, MAX_ERRORS);
	drain(out, gathered.output, MAX_OUTPUT);
	// both pipes closed: it has ended or is about to
	if (out || err) return false;
	int status = 0;
	const pid_t got = waitpid(pid, &status, WNOHANG);
	if (got == 0) return false;
	pid = -1;
	gathered.ok = got > 0 && WIFEXITED(status) && WEXITSTATUS(status) == 0 && !gathered.too_long;
	if (!gathered.ok) {
		for (const char *sign : {"Wrong password", "Enter password", "Cannot open encrypted", "Passphrase required",
		                         "Incorrect passphrase"})
			if (gathered.errors.find(sign) != std::string::npos || gathered.output.find(sign) != std::string::npos)
				gathered.needs_password = true;
	}
	result = std::move(gathered);
	gathered = Result();
	return true;
}

void Job::cancel() {
	if (pid <= 0) return;
	kill_all();
	int status = 0;
	while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
	pid = -1;
	out.reset();
	err.reset();
}

Result run(const Command &command) {
	Job job;
	Result result;
	if (!job.start(command)) return result;
	while (!job.poll(result)) {
		pollfd fds[2] = {{job.output_fd(), POLLIN, 0}, {job.error_fd(), POLLIN, 0}};
		::poll(fds, 2, 20);
	}
	return result;
}

// ---- moving into place ----

namespace {

bool taken(const fs::path &p) {
	std::error_code ec;
	return fs::symlink_status(p, ec).type() != fs::file_type::not_found;
}

bool real_folder(const fs::path &p) {
	std::error_code ec;
	return fs::symlink_status(p, ec).type() == fs::file_type::directory;
}

fs::path free_name(const fs::path &p, bool folder) {
	const std::string stem = folder ? p.filename().string() : p.stem().string();
	const std::string ext = folder ? std::string() : p.extension().string();
	for (int i = 2; i < 10000; i++) {
		fs::path next = p.parent_path() / (stem + " (" + std::to_string(i) + ")" + ext);
		if (!taken(next)) return next;
	}
	return {};
}

// the names are read first: the folder changes while they are moved
std::vector<fs::path> children(const fs::path &folder) {
	std::vector<fs::path> ret;
	std::error_code ec;
	for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) ret.push_back(it->path());
	return ret;
}

void writable(const fs::path &folder) {
	std::error_code ec;
	fs::permissions(folder, fs::perms::owner_all, fs::perm_options::add, ec);
}

void scan(const fs::path &from, const fs::path &to, std::vector<std::string> &found) {
	writable(from);
	for (const fs::path &p : children(from)) {
		const fs::path target = to / p.filename();
		if (!taken(target)) continue;
		if (real_folder(p) && real_folder(target)) scan(p, target, found);
		else found.push_back(target.string());
	}
}

void move_into(const fs::path &from, const fs::path &to, Existing existing, std::vector<std::string> &failed) {
	writable(from);
	for (const fs::path &p : children(from)) {
		fs::path target = to / p.filename();
		const bool folder = real_folder(p);
		std::error_code ec;
		if (taken(target)) {
			if (folder && real_folder(target)) {
				move_into(p, target, existing, failed);
				continue;
			}
			// a folder is never removed to put something else in its place
			if (existing == Existing::KEEP_BOTH || folder || real_folder(target)) target = free_name(target, folder);
		}
		if (target.empty()) ec = std::make_error_code(std::errc::file_exists);
		else fs::rename(p, target, ec);
		if (ec) failed.push_back((to / p.filename()).string());
	}
}

}  // namespace

std::vector<std::string> conflicts(const std::string &from, const std::string &to) {
	std::vector<std::string> ret;
	scan(from, to, ret);
	return ret;
}

std::vector<std::string> merge(const std::string &from, const std::string &to, Existing existing) {
	std::vector<std::string> failed;
	move_into(from, to, existing, failed);
	return failed;
}

void remove_tree(const std::string &path) {
	std::error_code ec;
	if (!real_folder(path)) return;
	auto open_up = [](auto &&self, const fs::path &folder) -> void {
		writable(folder);
		for (const fs::path &p : children(folder))
			if (real_folder(p)) self(self, p);
	};
	open_up(open_up, path);
	fs::remove_all(path, ec);
}

}  // namespace arc
