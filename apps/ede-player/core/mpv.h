// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// An mpv started by the program and driven through its JSON IPC. Nothing here blocks for long:
// commands are written to the socket and the answers are read when they arrive.
#ifndef EDE_PLAYER_MPV_H
#define EDE_PLAYER_MPV_H

#include <nlohmann/json.hpp>

#include <functional>
#include <string>
#include <sys/types.h>
#include <vector>

namespace player {

class Mpv {
public:
	~Mpv() { stop(); }

	// Starts mpv (no shell). extra: more options, for the tests. False with error() set.
	bool start(const std::string &socket_path, const std::vector<std::string> &extra = {});
	// The socket appears some time after the start: true once connected.
	bool connect();
	// Ends mpv and forgets it
	void stop();

	bool running();  // false once the process has ended
	bool connected() const { return fd_ >= 0; }
	int fd() const { return fd_; }

	// ["command", "argument", ...]
	bool command(const nlohmann::json &words);
	bool set(const std::string &property, const nlohmann::json &value);
	bool observe(const std::string &property);

	// Reads what has arrived and calls on_message for every JSON object. False: connection lost.
	bool read(const std::function<void(const nlohmann::json &)> &on_message);

	const std::string &error() const { return error_; }

private:
	void drop();
	int fd_ = -1;
	pid_t pid_ = -1;
	std::string path_, buffer_, error_;
};

// "1:02:03" or "2:03"
std::string clock_text(double seconds);
// What is opened: a path (made absolute) or an address with a scheme, left as it is
std::string media_address(const std::string &argument);

}  // namespace player

#endif
