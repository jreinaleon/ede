// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
#include <edelib/Nls.h>
#include "Greetd.h"

#include <FL/Fl.H>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <nlohmann/json.hpp>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

using nlohmann::json;

static constexpr uint32_t MAX_REPLY = 64 * 1024;

Greetd::~Greetd() {
	if (fd_ >= 0) {
		Fl::remove_fd(fd_);
		close(fd_);
	}
}

bool Greetd::open(Handler handler) {
	const char *path = std::getenv("GREETD_SOCK");
	sockaddr_un addr{};
	addr.sun_family = AF_UNIX;
	if (!path || std::strlen(path) >= sizeof(addr.sun_path))
		return false;
	std::strcpy(addr.sun_path, path);
	fd_ = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
	if (fd_ < 0 || connect(fd_, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) != 0) {
		if (fd_ >= 0)
			close(fd_);
		fd_ = -1;
		return false;
	}
	handler_ = std::move(handler);
	Fl::add_fd(fd_, FL_READ, readable, this);
	return true;
}

void Greetd::fail() {
	if (fd_ >= 0) {
		Fl::remove_fd(fd_);
		close(fd_);
		fd_ = -1;
	}
	handler_({"error", "error", "", _("greetd does not answer")});
}

void Greetd::send(const std::string &body) {
	if (fd_ < 0)
		return;
	const uint32_t size = static_cast<uint32_t>(body.size());
	std::string msg(reinterpret_cast<const char *>(&size), sizeof(size));
	msg += body;
	for (size_t done = 0; done < msg.size();) {
		const ssize_t n = ::send(fd_, msg.data() + done, msg.size() - done, MSG_NOSIGNAL);
		if (n <= 0) {
			fail();
			break;
		}
		done += static_cast<size_t>(n);
	}
	explicit_bzero(msg.data(), msg.size());
}

void Greetd::create_session(const std::string &user) {
	send(json{{"type", "create_session"}, {"username", user}}.dump());
}

void Greetd::respond(const std::string *response) {
	json j{{"type", "post_auth_message_response"}};
	if (response)
		j["response"] = *response;
	std::string body = j.dump(-1, ' ', false, json::error_handler_t::replace);
	send(body);
	explicit_bzero(body.data(), body.size());
}

void Greetd::start_session(const std::vector<std::string> &cmd, const std::vector<std::string> &env) {
	send(json{{"type", "start_session"}, {"cmd", cmd}, {"env", env}}.dump());
}

void Greetd::cancel_session() {
	send(json{{"type", "cancel_session"}}.dump());
}

void Greetd::readable(int fd, void *self) {
	Greetd *g = static_cast<Greetd *>(self);
	char chunk[4096];
	const ssize_t n = read(fd, chunk, sizeof(chunk));
	if (n <= 0)
		return g->fail();
	g->buffer_.append(chunk, static_cast<size_t>(n));

	uint32_t size = 0;
	while (g->buffer_.size() >= sizeof(size)) {
		std::memcpy(&size, g->buffer_.data(), sizeof(size));
		if (size > MAX_REPLY)
			return g->fail();
		if (g->buffer_.size() < sizeof(size) + size)
			return;
		const json j = json::parse(g->buffer_.substr(sizeof(size), size), nullptr, false);
		g->buffer_.erase(0, sizeof(size) + size);
		if (!j.is_object())
			return g->fail();
		auto text = [&j](const char *key) {
			const auto it = j.find(key);
			return it != j.end() && it->is_string() ? it->get<std::string>() : std::string();
		};
		Reply r;
		r.type = text("type");
		r.error_type = text("error_type");
		r.message_type = text("auth_message_type");
		r.text = r.type == "error" ? text("description") : text("auth_message");
		g->handler_(r);
		if (g->fd_ < 0)
			return;
	}
}
