// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Saved connections, addresses and what is given to FreeRDP. No window, no network.

#ifndef EDE_REMOTE_CONNECTION_H
#define EDE_REMOTE_CONNECTION_H

#include <string>
#include <string_view>
#include <vector>

namespace remote {

enum class Protocol { RDP, VNC };

struct Connection {
	std::string name;
	Protocol protocol = Protocol::RDP;
	std::string address;  // as written: host, host:port, [v6]:port, host:display (VNC)
	std::string user, domain;
	bool full_screen = false;
	bool clipboard = true;
	bool share_home = false;  // RDP: the home folder as a drive of the other computer
	bool sound = true;        // RDP
	bool view_only = false;   // VNC
};

struct Target {
	std::string host;
	int port = 0;
};

// False if the address is not one: empty, with spaces or control characters, or a bad port.
// VNC: "host:N" with N below 100 is display N (port 5900+N); "host::N" is always a port.
bool parse_address(std::string_view address, Protocol protocol, Target &out);

// "vnc://host:port" or "rdp://user@host:port" (a password in it is dropped)
bool parse_url(std::string_view url, Connection &out);

// No control characters: nothing typed can add a line to a file or an argument
bool clean(std::string_view text);
bool valid(const Connection &c);

std::string write_connections(const std::vector<Connection> &list);
// Entries that are not valid are left out
std::vector<Connection> read_connections(std::string_view text);

// The file, readable only by its owner; written aside and renamed
bool save_file(const std::string &path, const std::vector<Connection> &list);
std::vector<Connection> load_file(const std::string &path);

// The arguments of FreeRDP, one per line, for "/args-from:fd:N": the password is never on a
// command line. Empty if the connection or the password can't be passed.
std::string rdp_arguments(const Connection &c, const std::string &password, const std::string &home,
                          int width, int height);

// What went wrong according to FreeRDP's output
enum class RdpError { NONE, LOGON, UNREACHABLE, CERTIFICATE, OTHER };
RdpError rdp_error(std::string_view output);

}

#endif
