// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// A VNC session over libvncclient, with no window: the caller polls it from its own loop.

#ifndef EDE_REMOTE_VNC_H
#define EDE_REMOTE_VNC_H

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

struct _rfbClient;

namespace remote {

// X keysym of a character (what VNC sends for a key that writes it)
std::uint32_t keysym_of_char(std::uint32_t code_point);

// The classic VNC clipboard is Latin-1; characters outside it become '?'
std::string latin1_from_utf8(std::string_view text);
std::string utf8_from_latin1(std::string_view text);

class Vnc {
public:
	struct Handlers {
		// false: the user gave up
		std::function<bool(std::string &password)> password;
		std::function<bool(std::string &user, std::string &password)> credentials;
		std::function<void()> resized;
		std::function<void()> updated;
		std::function<void(const std::string &utf8)> clipboard;
	};

	explicit Vnc(Handlers handlers);
	Vnc(const Vnc &) = delete;
	Vnc &operator=(const Vnc &) = delete;
	~Vnc();

	// Blocks while it connects, with time limits
	bool connect(const std::string &host, int port);
	// Handles what has arrived; false once the connection is lost
	bool poll();
	int fd() const;

	// R, G, B, 255 per pixel
	const std::uint8_t *pixels() const { return pixels_.data(); }
	int width() const { return width_; }
	int height() const { return height_; }
	std::string name() const;

	void pointer(int x, int y, int buttons);
	void key(std::uint32_t keysym, bool down);
	void clipboard(std::string_view utf8);

	// The last error libvncclient reported
	static std::string last_error();

private:
	friend struct VncCalls;
	Handlers handlers_;
	_rfbClient *client_ = nullptr;
	std::vector<std::uint8_t> pixels_;
	int width_ = 0, height_ = 0;
	bool lost_ = false;
};

}

#endif
