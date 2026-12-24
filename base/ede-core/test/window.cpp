// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: LGPL-2.0-or-later
//
// Destroying a second edelib::Window (a dialog) leaves the icon loader running, and the first
// window still follows the settings. Skipped (77) without a Wayland display.

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>

#include <FL/Fl.H>

#include <edelib/Db.h>
#include <edelib/ForeignCallback.h>
#include <edelib/IconLoader.h>
#include <edelib/Window.h>

namespace fs = std::filesystem;

static void settings(int red) {
	char color[8];
	std::snprintf(color, sizeof(color), "#%02x6464", red);
	edelib::Db db;
	if(db.open_default(true))
		db.set("theme.background", color);
}

static int red(void) {
	uchar r, g, b;
	Fl::get_color(FL_BACKGROUND_COLOR, r, g, b);
	return r;
}

#define CHECK(x) \
	do { \
		if(!(x)) { \
			std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); \
			fs::remove_all(tmp); \
			return 1; \
		} \
	} while(0)

int main(void) {
	if(!std::getenv("WAYLAND_DISPLAY"))
		return 77;

	char pattern[] = "/tmp/edelib-window-XXXXXX";
	const fs::path tmp = mkdtemp(pattern);
	setenv("XDG_CONFIG_HOME", tmp.c_str(), 1);
	settings(110);

	edelib::Window win(100, 100);
	CHECK(red() == 110);
	{
		edelib::Window dialog(50, 50);
	}
	CHECK(edelib::IconLoader::inited());

	settings(120);
	edelib::foreign_callback_call("ede-settings");
	for(int i = 0; i < 100 && red() != 120; i++)
		Fl::wait(0.05);
	CHECK(red() == 120);

	fs::remove_all(tmp);
	std::puts("window: OK");
	return 0;
}
