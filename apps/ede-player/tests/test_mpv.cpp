// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Drives a real mpv with no video and no sound output (skipped without mpv).

#include "mpv.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <thread>
#include <unistd.h>

static int failed = 0;
#define CHECK(c) \
	do { \
		if (!(c)) { \
			std::printf("FAIL line %d: %s\n", __LINE__, #c); \
			failed++; \
		} \
	} while (0)

int main() {
	using player::media_address;
	CHECK(player::clock_text(5) == "0:05" && player::clock_text(3723) == "1:02:03" && player::clock_text(-1) == "0:00");
	CHECK(media_address("https://example.org/a.webm") == "https://example.org/a.webm");
	CHECK(media_address("/a/b/../c.mkv") == "/a/c.mkv");
	CHECK(media_address("x.mkv")[0] == '/');

	if (std::system("command -v mpv >/dev/null") != 0) return failed ? 1 : 77;

	char dir[] = "/tmp/ede-player-test.XXXXXX";
	CHECK(mkdtemp(dir));
	// two seconds of silence
	const std::string wav = std::string(dir) + "/a \"quoted\" name.wav";
	{
		std::ofstream f(wav, std::ios::binary);
		auto le = [&](unsigned v, int n) { for (int i = 0; i < n; i++) f.put(char((v >> (8 * i)) & 0xff)); };
		f << "RIFF"; le(36 + 32000, 4); f << "WAVEfmt "; le(16, 4); le(1, 2); le(1, 2); le(8000, 4); le(16000, 4);
		le(2, 2); le(16, 2); f << "data"; le(32000, 4);
		for (int i = 0; i < 32000; i++) f.put(0);
	}

	player::Mpv mpv;
	CHECK(mpv.start(std::string(dir) + "/s", {"--no-config", "--ao=null", "--vo=null"}));
	for (int i = 0; i < 100 && !mpv.connect(); i++) std::this_thread::sleep_for(std::chrono::milliseconds(50));
	CHECK(mpv.connected());
	CHECK(mpv.observe("duration"));
	CHECK(mpv.command({"loadfile", wav, "replace"}));
	double duration = 0;
	for (int i = 0; i < 100 && duration == 0; i++) {
		std::this_thread::sleep_for(std::chrono::milliseconds(50));
		CHECK(mpv.read([&](const nlohmann::json &j) {
			if (j.value("event", "") == "property-change" && j.value("name", "") == "duration" && j.contains("data") &&
			    j["data"].is_number())
				duration = j["data"].get<double>();
		}));
	}
	CHECK(duration > 1.9 && duration < 2.1);
	CHECK(mpv.running());
	mpv.stop();
	CHECK(!mpv.running() && !mpv.connected());
	CHECK(!mpv.command({"quit"}));

	unlink(wav.c_str());
	rmdir(dir);
	std::printf("%s\n", failed ? "FAILED" : "OK");
	return failed != 0;
}
