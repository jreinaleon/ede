/*
 * ede-compositor-apply [--package FILE] [--user FILE]
 *
 * The applier: reads the configuration database (edelib::Db), sends it to the compositor
 * through its IPC socket (keyboard and output settings, and bindings) and ends with `ready`, then exits.
 * The compositor starts it (--applier) and waits for `ready` before turning the input on.
 *
 * If the database cannot be read it still says `ready`, so the compositor goes on with its
 * safeguards at once instead of waiting for its timeout. Exit status: 0 all applied,
 * 1 something was refused or could not be read, 2 no connection to the compositor.
 *
 * Copyright (c) 2026 EDE authors. GPL-2+.
 */
#include <edelib/CompositorSession.h>
#include <edelib/Db.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>
#include <string>
#include <string_view>
#include <utility>

namespace {

// Safeguard: how long to wait for one reply.
constexpr int REPLY_TIMEOUT_S = 3;

class Ipc {
public:
	~Ipc() { if(fd_ >= 0) close(fd_); }

	bool connect_to(const std::string& path) {
		sockaddr_un address{};
		address.sun_family = AF_UNIX;
		if(path.size() >= sizeof(address.sun_path))
			return false;
		memcpy(address.sun_path, path.c_str(), path.size() + 1);
		fd_ = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
		if(fd_ < 0)
			return false;
		timeval timeout{REPLY_TIMEOUT_S, 0};
		setsockopt(fd_, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
		setsockopt(fd_, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
		return ::connect(fd_, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0;
	}

	// Sends one line and returns the reply line ("" if the connection failed).
	std::string ask(const std::string& line) {
		std::string out = line + "\n";
		for(size_t sent = 0; sent < out.size();) {
			ssize_t n = send(fd_, out.data() + sent, out.size() - sent, MSG_NOSIGNAL);
			if(n <= 0)
				return std::string();
			sent += static_cast<size_t>(n);
		}
		std::string reply;
		for(;;) {
			size_t nl = pending_.find('\n');
			if(nl != std::string::npos) {
				reply = pending_.substr(0, nl);
				pending_.erase(0, nl + 1);
				return reply;
			}
			char buffer[256];
			ssize_t n = read(fd_, buffer, sizeof(buffer));
			if(n <= 0)
				return std::string();
			pending_.append(buffer, static_cast<size_t>(n));
		}
	}

private:
	int fd_ = -1;
	std::string pending_;
};

// What the protocol cannot carry: a line break would start another command.
bool clean(std::string_view text) {
	for(unsigned char c : text)
		if(c < 0x20 || c == 0x7f)
			return false;
	return true;
}

// Returns false when the compositor refused the line (or the connection is gone).
bool send_line(Ipc& ipc, const std::string& line, bool& connected) {
	std::string reply = ipc.ask(line);
	if(reply.empty()) {
		connected = false;
		return false;
	}
	if(reply != "ok") {
		fprintf(stderr, "ede-compositor-apply: '%s': %s\n", line.c_str(), reply.c_str());
		return false;
	}
	return true;
}

}

int main(int argc, char** argv)
{
	std::string package = edelib::Db::package_path();
	std::string user = edelib::Db::user_path();
	for(int i = 1; i < argc; i++) {
		if(strcmp(argv[i], "--package") == 0 && i + 1 < argc)
			package = argv[++i];
		else if(strcmp(argv[i], "--user") == 0 && i + 1 < argc)
			user = argv[++i];
		else {
			fprintf(stderr, "usage: %s [--package FILE] [--user FILE]\n", argv[0]);
			return 2;
		}
	}

	const char* runtime = getenv("XDG_RUNTIME_DIR");
	const char* display = getenv("WAYLAND_DISPLAY");
	if(!runtime || !display || runtime[0] != '/') {
		fprintf(stderr, "ede-compositor-apply: XDG_RUNTIME_DIR and WAYLAND_DISPLAY are needed\n");
		return 2;
	}
	Ipc ipc;
	if(!ipc.connect_to(std::string(runtime) + "/ede-compositor-" + display + ".sock")) {
		perror("ede-compositor-apply: cannot connect to the compositor");
		return 2;
	}

	int status = 0;
	bool connected = true;
	edelib::Db db;
	if(!db.open(package, user, false)) {
		fprintf(stderr, "ede-compositor-apply: %s\n", db.error().c_str());
		status = 1;
	} else {
		// The keyboard layout, variant and options go one by one: the compositor may refuse the
		// first of a pair that is only valid together, and the last one makes it right.
		// Settings of the compositor: the keyboard, the outputs (output.NAME.scale), the window
		// frames (decoration.*), where windows open (window.*), mice and touchpads (pointer.*, touchpad.*)
		// the cursor (cursor.*), the workspaces (workspace.*: names and the notice on a switch) and
		// the screen magnifier (magnifier.*).
		// Layout, variant and options have no package default: without the user's own value the
		// keyboard of the system (/etc/default/keyboard) is used, so a Spanish system types Spanish.
		edelib::SystemKeyboard system = edelib::system_keyboard();
		auto keyboard = db.list("keyboard.");
		for(auto [key, system_value] : {std::pair<const char*, std::string>{"keyboard.layout", system.layout},
		                                {"keyboard.variant", system.variant}, {"keyboard.options", system.options}}) {
			bool have = false;
			for(const auto& item : keyboard)
				have = have || item.first == key;
			if(!have && !system_value.empty())
				keyboard.emplace_back(key, system_value);
		}
		for(const char* prefix : {"keyboard.", "pointer.", "touchpad.", "cursor.", "output.", "decoration.",
		                           "window.", "workspace.", "magnifier."}) {
			auto items = std::string_view(prefix) == "keyboard." ? keyboard : db.list(prefix);
			for(const auto& [key, value] : items) {
				if(!clean(key) || !clean(value)) {
					fprintf(stderr, "ede-compositor-apply: '%s' has control characters: skipped\n", key.c_str());
					status = 1;
				} else if(!send_line(ipc, "set " + key + " " + value, connected) && !connected) {
					return 2;
				}
			}
		}
		for(const auto& b : db.bindings()) {
			if(!clean(b.combo) || !clean(b.action) || !clean(b.arg)) {
				fprintf(stderr, "ede-compositor-apply: binding '%s' has control characters: skipped\n", b.combo.c_str());
				status = 1;
			} else if(!send_line(ipc, "bind " + b.combo + " " + b.action + (b.arg.empty() ? "" : " " + b.arg), connected)) {
				if(!connected)
					return 2;
				status = 1;
			}
		}
	}

	if(!send_line(ipc, "ready", connected))
		return 2;
	return status;
}
