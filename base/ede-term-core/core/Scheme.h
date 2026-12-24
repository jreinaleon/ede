// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Colour schemes: one file NAME.scheme per scheme, with "key=#rrggbb" lines. The user's
// ($XDG_DATA_HOME/ede/terminal/schemes) win over the installed ones.

#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace edeterm {

struct Scheme {
	std::string id;    // the name of the file
	std::string name;  // what the user reads
	uint32_t background = 0x101418, foreground = 0xd3d7cf, cursor = 0xd3d7cf, selection = 0x3465a4;
	std::array<uint32_t, 16> colors = {
		0x000000, 0xcd0000, 0x00cd00, 0xcdcd00, 0x1e90ff, 0xcd00cd, 0x00cdcd, 0xe5e5e5,
		0x7f7f7f, 0xff0000, 0x00ff00, 0xffff00, 0x5c5cff, 0xff00ff, 0x00ffff, 0xffffff};

	// 0..15 from the scheme, then the 6x6x6 cube and the greys of 256-colour terminals
	uint32_t indexed(unsigned n) const;
};

Scheme parse_scheme(std::string_view text, std::string id);
// All the schemes of these directories (the first one with a name wins), sorted by name.
std::vector<Scheme> load_schemes(const std::vector<std::string> &dirs);
std::vector<std::string> scheme_dirs();
// The scheme with this id; a built-in one if there is none.
Scheme find_scheme(const std::string &id);

}  // namespace edeterm
