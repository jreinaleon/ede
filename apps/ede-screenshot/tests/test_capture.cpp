// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "capture.h"

#include <edelib/Child.h>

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
	fs::remove_all(dir);

	edelib::Child child;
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
