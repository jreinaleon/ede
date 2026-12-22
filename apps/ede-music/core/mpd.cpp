// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "mpd.h"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace mpd {
namespace {
// Safeguards, not settings
constexpr int kTimeoutMs = 4000;
constexpr std::size_t kMaxAnswer = 32u * 1024 * 1024;

bool wait_for(int fd, short events) {
	pollfd p{fd, events, 0};
	int r;
	do r = poll(&p, 1, kTimeoutMs);
	while (r < 0 && errno == EINTR);
	return r > 0;
}

// connect() that gives up after the time limit
bool connect_within(int fd, const sockaddr *addr, socklen_t len) {
	fcntl(fd, F_SETFL, O_NONBLOCK);
	if (::connect(fd, addr, len) == 0) return true;
	if (errno != EINPROGRESS || !wait_for(fd, POLLOUT)) return false;
	int err = 0;
	socklen_t n = sizeof err;
	getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &n);
	errno = err;
	return err == 0;
}
}  // namespace

std::vector<Pairs> records(const Pairs &pairs, const std::vector<std::string> &starts) {
	std::vector<Pairs> out;
	for (const auto &p : pairs) {
		if (std::find(starts.begin(), starts.end(), p.first) != starts.end()) out.emplace_back();
		if (!out.empty()) out.back().push_back(p);
	}
	return out;
}

std::string value(const Pairs &pairs, const std::string &key) {
	for (const auto &p : pairs)
		if (p.first == key) return p.second;
	return {};
}

std::string quote(const std::string &arg) {
	if (arg.find_first_of("\r\n") != std::string::npos) return {};
	std::string out = "\"";
	for (char c : arg) {
		if (c == '"' || c == '\\') out += '\\';
		out += c;
	}
	return out + "\"";
}

void Client::close() {
	if (fd_ >= 0) ::close(fd_);
	fd_ = -1;
	buffer_.clear();
}

bool Client::fail(const std::string &what) {
	error_ = what;
	close();
	return false;
}

bool Client::connect(const std::string &address, const std::string &password) {
	close();
	error_.clear();
	if (!address.empty() && address[0] == '/') {
		sockaddr_un un{};
		un.sun_family = AF_UNIX;
		if (address.size() >= sizeof un.sun_path) return fail(std::strerror(ENAMETOOLONG));
		std::memcpy(un.sun_path, address.c_str(), address.size());
		fd_ = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
		if (fd_ < 0 || !connect_within(fd_, reinterpret_cast<sockaddr *>(&un), sizeof un)) return fail(std::strerror(errno));
	} else {
		std::string host = address, port = "6600";
		const std::size_t colon = address.rfind(':');
		if (colon != std::string::npos && address.find(':') == colon) {
			host = address.substr(0, colon);
			port = address.substr(colon + 1);
		}
		addrinfo hints{}, *list = nullptr;
		hints.ai_socktype = SOCK_STREAM;
		const int rc = getaddrinfo(host.c_str(), port.c_str(), &hints, &list);
		if (rc != 0) return fail(gai_strerror(rc));
		for (addrinfo *a = list; a; a = a->ai_next) {
			fd_ = socket(a->ai_family, a->ai_socktype | SOCK_CLOEXEC, a->ai_protocol);
			if (fd_ >= 0 && connect_within(fd_, a->ai_addr, a->ai_addrlen)) break;
			close();
		}
		freeaddrinfo(list);
		if (fd_ < 0) return fail(std::strerror(ECONNREFUSED));
	}
	std::string hello;
	if (!read_line(hello)) return false;
	if (hello.rfind("OK MPD ", 0) != 0) return fail("not an MPD server");
	if (!password.empty() && !command("password " + quote(password))) return false;
	return true;
}

bool Client::read_line(std::string &line) {
	for (;;) {
		const std::size_t nl = buffer_.find('\n');
		if (nl != std::string::npos) {
			line = buffer_.substr(0, nl);
			buffer_.erase(0, nl + 1);
			return true;
		}
		if (buffer_.size() > kMaxAnswer) return fail(std::strerror(EMSGSIZE));
		if (!wait_for(fd_, POLLIN)) return fail(std::strerror(ETIMEDOUT));
		char chunk[8192];
		const ssize_t n = recv(fd_, chunk, sizeof chunk, 0);
		if (n == 0) return fail(std::strerror(ECONNRESET));
		if (n < 0) {
			if (errno == EINTR || errno == EAGAIN) continue;
			return fail(std::strerror(errno));
		}
		buffer_.append(chunk, std::size_t(n));
	}
}

bool Client::command(const std::string &line, Pairs *out) {
	if (out) out->clear();
	if (fd_ < 0) return false;
	error_.clear();
	const std::string data = line + "\n";
	for (std::size_t done = 0; done < data.size();) {
		const ssize_t n = send(fd_, data.data() + done, data.size() - done, MSG_NOSIGNAL);
		if (n >= 0) done += std::size_t(n);
		else if (errno != EINTR && (errno != EAGAIN || !wait_for(fd_, POLLOUT))) return fail(std::strerror(errno));
	}
	std::size_t total = 0;
	std::string answer;
	while (read_line(answer)) {
		if (answer == "OK") return true;
		if (answer.rfind("ACK ", 0) == 0) {
			const std::size_t brace = answer.find("} ");
			error_ = brace == std::string::npos ? answer : answer.substr(brace + 2);
			return false;
		}
		total += answer.size();
		if (total > kMaxAnswer) return fail(std::strerror(EMSGSIZE));
		const std::size_t sep = answer.find(": ");
		if (out && sep != std::string::npos) out->emplace_back(answer.substr(0, sep), answer.substr(sep + 2));
	}
	return false;
}

}  // namespace mpd
