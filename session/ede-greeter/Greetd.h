// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
// Client of the greetd IPC (greetd-ipc(7)): length-prefixed JSON over $GREETD_SOCK, read
// from the FLTK loop so that the delay of a failed password does not freeze the window.
#pragma once

#include <functional>
#include <string>
#include <vector>

class Greetd {
public:
	struct Reply {
		std::string type;          // success, error or auth_message
		std::string error_type;    // auth_error or error
		std::string message_type;  // visible, secret, info or error
		std::string text;          // description of the error or the prompt
	};
	using Handler = std::function<void(const Reply &)>;

	Greetd() = default;
	Greetd(const Greetd &) = delete;
	Greetd &operator=(const Greetd &) = delete;
	~Greetd();

	bool open(Handler handler);
	void create_session(const std::string &user);
	void respond(const std::string *response);  // nullptr for info and error messages
	void start_session(const std::vector<std::string> &cmd, const std::vector<std::string> &env);
	void cancel_session();

private:
	static void readable(int fd, void *self);
	void send(const std::string &json);
	void fail();

	int fd_ = -1;
	std::string buffer_;
	Handler handler_;
};
