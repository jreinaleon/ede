// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Locations of configuration and data files.
#pragma once

#include <string>
#include <vector>

namespace glimmer {

// $XDG_CONFIG_HOME/ede (~/.config/ede), shared with the rest of EDE.
std::string config_dir();
// ~/.config/ede/ede-ide.conf
std::string config_file();
// ~/.config/ede/ede-ide/ (sessions, recent files, scripts)
std::string app_config_dir();
// $XDG_DATA_HOME/ede-ide (~/.local/share/ede-ide)
std::string user_data_dir();

// Directories holding a data subdirectory (e.g. "languages"), from the
// lowest to the highest priority: the source tree when running from the
// build directory, the installation prefix, $XDG_DATA_DIRS and the user
// data directory. Only existing directories are returned.
std::vector<std::string> data_dirs(const std::string &subdir);

// Home directory.
std::string home_dir();

// Replace a leading home directory by "~" for display.
std::string tilde_path(const std::string &path);

// Absolute, normalized path (no "..", no "."), without resolving links.
std::string absolute_path(const std::string &path);

}  // namespace glimmer
