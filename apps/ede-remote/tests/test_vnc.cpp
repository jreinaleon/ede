// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// The client against a VNC server of libvncserver with a password, in another thread.

#include "vnc.h"

#include <rfb/rfb.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <thread>
#include <vector>

namespace {

std::atomic<std::uint32_t> last_key{0};
std::atomic<int> pointer_x{-1}, pointer_buttons{0};

void on_key(rfbBool down, rfbKeySym key, rfbClientPtr) {
	if (down) last_key = key;
}

void on_pointer(int buttons, int x, int, rfbClientPtr) {
	pointer_x = x;
	pointer_buttons = buttons;
}

}

int main() {
	constexpr int W = 320, H = 200;
	std::vector<char> frame(W * H * 4, 0);
	for (int i = 0; i < W * H; ++i) frame[std::size_t(i) * 4] = char(200);  // red

	rfbLogEnable(0);
	rfbScreenInfoPtr server = rfbGetScreen(nullptr, nullptr, W, H, 8, 3, 4);
	server->frameBuffer = frame.data();
	server->listenInterface = htonl(INADDR_LOOPBACK);
	server->ipv6port = -1;
	server->autoPort = TRUE;
	server->kbdAddEvent = on_key;
	server->ptrAddEvent = on_pointer;
	static char secret[] = "secret";
	static char *passwords[] = {secret, nullptr};
	server->authPasswdData = passwords;
	server->passwordCheck = rfbCheckPasswordByList;
	rfbInitServer(server);
	std::atomic<bool> stop{false};
	std::thread thread([&] {
		while (!stop) rfbProcessEvents(server, 10000);
	});

	int failures = 0;
	const auto check = [&failures](bool ok, const char *what) {
		if (!ok) {
			std::printf("failed: %s\n", what);
			++failures;
		}
	};
	const auto until = [](auto done) {
		for (int i = 0; i < 500 && !done(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
		return done();
	};

	{
		bool updated = false;
		remote::Vnc::Handlers handlers;
		handlers.password = [](std::string &p) {
			p = "wrong";
			return true;
		};
		remote::Vnc refused(handlers);
		check(!refused.connect("127.0.0.1", server->port), "a wrong password is refused");

		handlers.password = [](std::string &p) {
			p = "secret";
			return true;
		};
		handlers.updated = [&updated] { updated = true; };
		remote::Vnc vnc(handlers);
		check(vnc.connect("127.0.0.1", server->port), "connects");
		check(vnc.width() == W && vnc.height() == H, "size");
		// away from the corner, where the server draws its cursor
		constexpr std::size_t at = (100 * W + 100) * 4;
		check(until([&] { return vnc.poll() && updated && vnc.pixels()[at] != 0; }), "a picture arrives");
		const std::uint8_t *p = vnc.pixels();
		check(p && p[at] == 200 && p[at + 1] == 0 && p[at + 2] == 0 && p[at + 3] == 255, "colours as R, G, B, 255");
		vnc.key(0xf1, true);
		check(until([] { return last_key == 0xf1u; }), "a key arrives");
		vnc.pointer(5000, 10, 1);
		check(until([] { return pointer_buttons == 1; }) && pointer_x == W - 1, "the pointer stays inside");
		vnc.clipboard("caf\xc3\xa9");
	}
	{
		remote::Vnc nobody({});
		check(!nobody.connect("127.0.0.1", 1), "nothing listens there");
	}

	stop = true;
	thread.join();
	rfbShutdownServer(server, TRUE);
	rfbScreenCleanup(server);
	return failures ? 1 : 0;
}
