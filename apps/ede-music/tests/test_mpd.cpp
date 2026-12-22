// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Runs a real own server (skipped without mpd) over a folder with two generated songs.

#include "mpd.h"
#include "server.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <thread>

static int failed = 0;
#define CHECK(c) \
	do { \
		if (!(c)) { \
			std::printf("FAIL line %d: %s\n", __LINE__, #c); \
			failed++; \
		} \
	} while (0)

// one second of silence as a WAV file
static void wav(const std::string &path) {
	std::ofstream f(path, std::ios::binary);
	auto le = [&](unsigned v, int n) { for (int i = 0; i < n; i++) f.put(char((v >> (8 * i)) & 0xff)); };
	f << "RIFF"; le(36 + 16000, 4); f << "WAVEfmt "; le(16, 4); le(1, 2); le(1, 2); le(8000, 4); le(16000, 4); le(2, 2);
	le(16, 2); f << "data"; le(16000, 4);
	for (int i = 0; i < 16000; i++) f.put(0);
}

int main() {
	CHECK(mpd::quote("a \"b\" \\c") == "\"a \\\"b\\\" \\\\c\"");
	CHECK(mpd::quote("a\nstop").empty());
	const mpd::Pairs p = {{"file", "a"}, {"Title", "A"}, {"file", "b"}};
	const auto r = mpd::records(p, {"file"});
	CHECK(r.size() == 2 && mpd::value(r[0], "Title") == "A" && mpd::value(r[1], "Title").empty());

	if (std::system("command -v mpd >/dev/null") != 0) return failed ? 1 : 77;

	char root[] = "/tmp/ede-music-test.XXXXXX";
	CHECK(mkdtemp(root));
	const std::string base = root;
	setenv("XDG_DATA_HOME", (base + "/data").c_str(), 1);
	setenv("XDG_RUNTIME_DIR", root, 1);
	setenv("XDG_CONFIG_HOME", (base + "/config").c_str(), 1);
	setenv("HOME", root, 1);
	CHECK(music::default_music_folder() == base + "/Music");
	std::filesystem::create_directories(base + "/config");
	std::ofstream(base + "/config/user-dirs.dirs") << "XDG_MUSIC_DIR=\"$HOME/My \"\n";
	CHECK(music::default_music_folder() == base + "/My ");

	const std::string folder = base + "/My \"Music\"";
	std::filesystem::create_directories(folder + "/Album one");
	wav(folder + "/Album one/first.wav");
	wav(folder + "/second song.wav");

	std::string error;
	CHECK(!music::write_config("relative", error));
	CHECK(music::start_server(folder, error));
	if (!error.empty()) std::printf("%s\n", error.c_str());
	mpd::Client c;
	for (int i = 0; i < 50 && !c.connect(music::socket_path()); i++) std::this_thread::sleep_for(std::chrono::milliseconds(100));
	CHECK(c.connected());
	CHECK(c.command("update"));
	mpd::Pairs out;
	for (int i = 0; i < 100; i++) {
		CHECK(c.command("status", &out));
		if (mpd::value(out, "updating_db").empty()) break;
		std::this_thread::sleep_for(std::chrono::milliseconds(100));
	}
	CHECK(c.command("lsinfo \"\"", &out));
	CHECK(mpd::records(out, {"file", "directory"}).size() == 2);
	CHECK(c.command("add " + mpd::quote("Album one")));
	CHECK(c.command("add " + mpd::quote("second song.wav")));
	CHECK(c.command("playlistinfo", &out));
	CHECK(mpd::records(out, {"file"}).size() == 2);
	CHECK(c.command("save " + mpd::quote("my list")));
	CHECK(c.command("listplaylists", &out));
	CHECK(mpd::value(out, "playlist") == "my list");
	CHECK(!c.command("add \"nothing\"") && c.connected() && !c.error().empty());
	CHECK(c.command("ping"));
	c.close();
	CHECK(music::stop_server(error));
	CHECK(!c.connect(music::socket_path()));
	std::filesystem::remove_all(base);
	std::printf("%s\n", failed ? "FAILED" : "OK");
	return failed != 0;
}
