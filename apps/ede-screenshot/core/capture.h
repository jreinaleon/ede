// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// What ede-screenshot does without a window: read the list of windows of the compositor and choose where a picture is saved.

#pragma once

#include <ctime>
#include <string>
#include <vector>

namespace shot {

// "X,Y WxH" with a size above zero, as slurp writes it and grim takes it
bool valid_geometry(const std::string &text);

// The reply of the compositor to "windows" ("ok X,Y WxH;X,Y WxH"): one rectangle per window.
// False if it is not such a reply.
bool parse_windows(const std::string &reply, std::vector<std::string> &rectangles);

// "Screenshot_2026-12-23_09-05-00.png"
std::string file_name(std::time_t when);

// The user's folder for pictures (XDG_PICTURES_DIR of user-dirs.dirs), else ~/Pictures if it
// exists, else the home folder
std::string pictures_dir(const std::string &home, const std::string &config_home);

// The same for videos (XDG_VIDEOS_DIR, ~/Videos)
std::string videos_dir(const std::string &home, const std::string &config_home);

// The last line of a text that says something
std::string last_line(const std::string &text);

}  // namespace shot
