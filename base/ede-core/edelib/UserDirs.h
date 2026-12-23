// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: LGPL-2.0-or-later

/*
 * The user's folders of user-dirs.dirs (pictures, videos...). Header-only.
 */

#ifndef __EDELIB_USERDIRS_H__
#define __EDELIB_USERDIRS_H__

#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

namespace edelib {

// The folder of `variable` (XDG_PICTURES_DIR) in user-dirs.dirs, else home/`name` if it
// exists, else `home`. `config_home` empty means home/.config.
inline std::string user_media_dir(const std::string &variable, const std::string &name, const std::string &home,
                                  const std::string &config_home) {
  namespace fs = std::filesystem;
  std::error_code ec;
  std::ifstream dirs((config_home.empty() ? home + "/.config" : config_home) + "/user-dirs.dirs");
  for (std::string line; std::getline(dirs, line);) {
    const std::string key = variable + "=\"";
    if (line.rfind(key, 0) != 0) continue;
    const std::size_t end = line.find('"', key.size());
    if (end == std::string::npos) continue;
    std::string dir = line.substr(key.size(), end - key.size());
    if (dir.rfind("$HOME", 0) == 0) dir = home + dir.substr(5);
    if (!dir.empty() && dir[0] == '/' && fs::is_directory(dir, ec)) return dir;
  }
  if (fs::is_directory(home + "/" + name, ec)) return home + "/" + name;
  return home;
}

}

#endif
