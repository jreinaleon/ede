// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "mpv.h"

#include <cerrno>
#include <cmath>
#include <csignal>
#include <fcntl.h>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <poll.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

namespace player {
namespace {
constexpr std::size_t kMaxLine = 8u * 1024 * 1024;  // safeguard
}

bool Mpv::start(const std::string &socket_path, const std::vector<std::string> &extra) {
	stop();
	path_ = socket_path;
	unlink(path_.c_str());
	std::vector<std::string> args = {"mpv",
	                                 "--idle=yes",
	                                 "--no-terminal",
	                                 "--keep-open=yes",
	                                 "--save-position-on-quit=no",
	                                 "--wayland-app-id=ede-player",
	                                 "--input-ipc-server=" + path_};
	args.insert(args.end(), extra.begin(), extra.end());
	std::vector<char *> argv;
	for (std::string &a : args) argv.push_back(a.data());
	argv.push_back(nullptr);
	// fork and not posix_spawn: mpv is told to end if this program dies in any way
	int report[2];
	if (pipe2(report, O_CLOEXEC) != 0) {
		error_ = std::strerror(errno);
		return false;
	}
	const pid_t parent = getpid();
	pid_ = fork();
	if (pid_ == 0) {
		prctl(PR_SET_PDEATHSIG, SIGTERM);
		if (getppid() == parent) execvp("mpv", argv.data());
		const int err = errno;
		[[maybe_unused]] const ssize_t n = write(report[1], &err, sizeof err);
		_exit(127);
	}
	const int fork_error = errno;
	close(report[1]);
	int err = 0;
	const ssize_t n = pid_ > 0 ? ::read(report[0], &err, sizeof err) : 0;
	close(report[0]);
	if (pid_ < 0 || n == ssize_t(sizeof err)) {
		error_ = std::strerror(pid_ < 0 ? fork_error : err);
		if (pid_ > 0) waitpid(pid_, nullptr, 0);
		pid_ = -1;
		return false;
	}
	return true;
}

bool Mpv::connect() {
	if (fd_ >= 0) return true;
	sockaddr_un un{};
	un.sun_family = AF_UNIX;
	if (path_.empty() || path_.size() >= sizeof un.sun_path) return false;
	std::memcpy(un.sun_path, path_.c_str(), path_.size());
	const int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
	if (fd < 0) return false;
	if (::connect(fd, reinterpret_cast<sockaddr *>(&un), sizeof un) != 0) {
		error_ = std::strerror(errno);
		::close(fd);
		return false;
	}
	fd_ = fd;
	return true;
}

void Mpv::drop() {
	if (fd_ >= 0) ::close(fd_);
	fd_ = -1;
	buffer_.clear();
}

bool Mpv::running() {
	if (pid_ <= 0) return false;
	int status = 0;
	if (waitpid(pid_, &status, WNOHANG) == 0) return true;
	pid_ = -1;
	return false;
}

void Mpv::stop() {
	if (fd_ >= 0) command({"quit"});
	// half a second to leave by itself, then told to, then made to
	for (int i = 0; i < 150 && running(); i++) {
		if (i == 50 && pid_ > 0) kill(pid_, SIGTERM);
		if (i == 100 && pid_ > 0) kill(pid_, SIGKILL);
		const timespec ten_ms{0, 10000000};
		nanosleep(&ten_ms, nullptr);
	}
	drop();
	if (!path_.empty()) unlink(path_.c_str());
}

bool Mpv::command(const nlohmann::json &words) {
	if (fd_ < 0) return false;
	// file names that are not UTF-8 are sent with replacement characters instead of throwing
	const std::string line =
	    nlohmann::json{{"command", words}}.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace) + "\n";
	for (std::size_t done = 0; done < line.size();) {
		const ssize_t n = send(fd_, line.data() + done, line.size() - done, MSG_NOSIGNAL | MSG_DONTWAIT);
		if (n >= 0) {
			done += std::size_t(n);
			continue;
		}
		pollfd p{fd_, POLLOUT, 0};
		if (errno == EINTR || (errno == EAGAIN && poll(&p, 1, 1000) > 0)) continue;
		error_ = std::strerror(errno);
		drop();
		return false;
	}
	return true;
}

bool Mpv::set(const std::string &property, const nlohmann::json &value) {
	return command({"set_property", property, value});
}

bool Mpv::observe(const std::string &property) { return command({"observe_property", 1, property}); }

bool Mpv::read(const std::function<void(const nlohmann::json &)> &on_message) {
	if (fd_ < 0) return false;
	char chunk[16384];
	for (;;) {
		const ssize_t n = recv(fd_, chunk, sizeof chunk, MSG_DONTWAIT);
		if (n > 0) {
			buffer_.append(chunk, std::size_t(n));
			if (buffer_.size() > kMaxLine) break;
			continue;
		}
		if (n < 0 && errno == EINTR) continue;
		if (n < 0 && errno == EAGAIN) {
			break;
		}
		drop();
		return false;
	}
	std::size_t nl;
	while ((nl = buffer_.find('\n')) != std::string::npos) {
		const std::string line = buffer_.substr(0, nl);
		buffer_.erase(0, nl + 1);
		const nlohmann::json j = nlohmann::json::parse(line, nullptr, false);
		if (j.is_object()) on_message(j);
		if (fd_ < 0) return false;  // the handler ended the connection
	}
	if (buffer_.size() > kMaxLine) buffer_.clear();
	return true;
}

std::string clock_text(double seconds) {
	const long s = seconds > 0 && seconds < 1e9 ? long(std::floor(seconds)) : 0;
	char buf[32];
	if (s >= 3600) std::snprintf(buf, sizeof buf, "%ld:%02ld:%02ld", s / 3600, s / 60 % 60, s % 60);
	else std::snprintf(buf, sizeof buf, "%ld:%02ld", s / 60, s % 60);
	return buf;
}

std::string media_address(const std::string &argument) {
	const std::size_t colon = argument.find("://");
	if (colon != std::string::npos && colon > 1 && argument.find('/') > colon) return argument;
	std::error_code ec;
	const std::string full = std::filesystem::absolute(argument, ec).lexically_normal().string();
	return ec ? argument : full;
}

}  // namespace player
