// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The protocol of the Music Player Daemon, over a local or TCP socket. Every call ends within
// a time limit, so a server that stops answering cannot hang the program.
#ifndef EDE_MUSIC_MPD_H
#define EDE_MUSIC_MPD_H

#include <string>
#include <utility>
#include <vector>

namespace mpd {

using Pairs = std::vector<std::pair<std::string, std::string>>;

// The pairs of one answer cut into records: a new one starts at any of the given keys
std::vector<Pairs> records(const Pairs &pairs, const std::vector<std::string> &starts);
std::string value(const Pairs &pairs, const std::string &key);
// An argument of a command, between quotes and escaped; empty if it cannot be sent (line break)
std::string quote(const std::string &arg);

class Client {
public:
	~Client() { close(); }
	// address: an absolute path (local socket) or "host" or "host:port". password may be empty.
	bool connect(const std::string &address, const std::string &password = {});
	void close();
	bool connected() const { return fd_ >= 0; }
	// Sends one command; the pairs of the answer go to out. False on an error of the server
	// (the connection stays) or of the connection (closed).
	bool command(const std::string &line, Pairs *out = nullptr);
	const std::string &error() const { return error_; }

private:
	bool read_line(std::string &line);
	bool fail(const std::string &what);
	int fd_ = -1;
	std::string buffer_, error_;
};

}  // namespace mpd

#endif
