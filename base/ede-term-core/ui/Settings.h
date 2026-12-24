// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// The settings of the terminal in EDE's configuration database (keys terminal.*).

#pragma once

#include <string>

namespace edeterm {

struct Settings {
	static constexpr int MIN_SIZE = 6, MAX_SIZE = 48, MAX_SCROLLBACK = 100000;

	std::string font = "monospace";  // a family name
	int font_size = 13;
	std::string scheme = "ede-dark";
	int scrollback = 10000;
};

Settings load_settings();
bool save_settings(const Settings &s, std::string &error);

}  // namespace edeterm
