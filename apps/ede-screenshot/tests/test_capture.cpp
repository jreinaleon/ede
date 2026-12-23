// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "capture.h"

#include <edelib/Child.h>
#include "record.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <unistd.h>

namespace fs = std::filesystem;

static int failures = 0;
#define CHECK(x) \
	do { \
		if (!(x)) { \
			std::printf("FAIL line %d: %s\n", __LINE__, #x); \
			failures++; \
		} \
	} while (0)

static bool run(edelib::Child &child, const std::vector<std::string> &argv, const std::string &input = {}) {
	if (!child.start(argv, input)) return false;
	for (int i = 0; i < 500 && !child.poll(); i++) usleep(10000);
	return !child.running();
}

int main() {
	CHECK(shot::valid_geometry("0,0 1x1"));
	CHECK(shot::valid_geometry("-1280,20 640x480"));
	CHECK(!shot::valid_geometry("0,0 0x10"));
	CHECK(!shot::valid_geometry("0,0 10x10 "));
	CHECK(!shot::valid_geometry("0,0 10x10; rm"));
	CHECK(!shot::valid_geometry(""));

	std::vector<std::string> boxes;
	CHECK(shot::parse_windows("ok", boxes) && boxes.empty());
	CHECK(shot::parse_windows("ok 1,2 3x4;5,6 7x8", boxes) && boxes.size() == 2 && boxes[1] == "5,6 7x8");
	CHECK(!shot::parse_windows("error unknown command", boxes));
	CHECK(!shot::parse_windows("ok 1,2", boxes));
	CHECK(!shot::parse_windows("okay", boxes));

	setenv("TZ", "UTC0", 1);
	CHECK(shot::file_name(0) == "Screenshot_1970-01-01_00-00-00.png");

	char pattern[] = "/tmp/ede-screenshot-test-XXXXXX";
	const fs::path dir = mkdtemp(pattern);
	const std::string home = dir.string();
	CHECK(shot::pictures_dir(home, "") == home);
	fs::create_directory(dir / "Pictures");
	CHECK(shot::pictures_dir(home, "") == home + "/Pictures");
	fs::create_directory(dir / "Fotos");
	fs::create_directory(dir / "cfg");
	std::ofstream(dir / "cfg/user-dirs.dirs") << "# x\nXDG_PICTURES_DIR=\"$HOME/Fotos\"\n";
	CHECK(shot::pictures_dir(home, home + "/cfg") == home + "/Fotos");
	CHECK(shot::videos_dir(home, "") == home);
	fs::create_directory(dir / "Videos");
	CHECK(shot::videos_dir(home, "") == home + "/Videos");

	CHECK(shot::video_path(home, 0) == home + "/Recording_1970-01-01_00-00-00.mp4");
	std::ofstream(dir / "Recording_1970-01-01_00-00-00.mp4") << "x";
	CHECK(shot::video_path(home, 0) == home + "/Recording_1970-01-01_00-00-00_2.mp4");

	const std::string lock = home + "/lock";
	CHECK(shot::recording_process(lock) == 0);
	const int held = shot::lock_recording(lock);
	CHECK(held >= 0 && shot::recording_process(lock) == getpid());
	CHECK(shot::lock_recording(lock) == -1 && shot::recording_process(lock) == getpid());
	close(held);
	CHECK(shot::recording_process(lock) == 0);
	fs::remove_all(dir);

	CHECK(shot::even_geometry("-3,5 101x51") == "-3,5 100x50");
	CHECK(shot::even_geometry("0,0 1x40").empty());
	CHECK(shot::even_geometry("nonsense").empty());
	CHECK(shot::elapsed(5) == "0:05" && shot::elapsed(3605) == "1:00:05");
	CHECK(shot::recorder_command("v.mp4", "", false, "").back() == "v.mp4");
	CHECK(shot::recorder_command("v.mp4", "0,0 2x2", true, "").back() == "-a");
	CHECK(shot::recorder_command("v.mp4", "", true, "x.monitor").back() == "--audio=x.monitor");
	CHECK(shot::last_line("a\nwhy\n\n") == "why" && shot::last_line("").empty());

	edelib::Child child;
	CHECK(child.start({"sh", "-c", "trap 'exit 0' INT; while :; do sleep 0.05; done"}));
	usleep(200000);
	child.interrupt();
	for (int i = 0; i < 500 && !child.poll(); i++) usleep(10000);
	CHECK(!child.running() && child.succeeded());
	CHECK(run(child, {"cat"}, "hello") && child.succeeded() && child.output() == "hello");
	CHECK(run(child, {"false"}) && !child.succeeded());
	CHECK(run(child, {"sh", "-c", "echo bad >&2"}) && child.errors() == "bad\n");
	CHECK(!child.start({"ede-no-such-program"}));
	CHECK(child.start({"sleep", "10"}) && !child.poll());
	child.stop();
	CHECK(!child.running());
	CHECK(edelib::have_program("cat") && !edelib::have_program("ede-no-such-program"));

	if (failures == 0) std::printf("ok\n");
	return failures == 0 ? 0 : 1;
}
