// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: LGPL-2.0-or-later

/*
 * The program that opens a MIME type, as the "Association between MIME types and applications"
 * specification says: the [Default Applications] of the mimeapps.list files (the desktop's own
 * "ede-mimeapps.list" included), then the mimeinfo.cache of the installed programs.
 * Header-only.
 */

#ifndef __EDELIB_MIMEAPPS_H__
#define __EDELIB_MIMEAPPS_H__

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <map>
#include <string>
#include <vector>
#include <sys/stat.h>
#include <unistd.h>

namespace edelib {
namespace mimeapps {

struct App {
  std::vector<std::string> argv;  // empty: no program opens the type
  bool terminal = false;
};

namespace detail {

inline std::vector<std::string> split(const std::string &text, char sep) {
  std::vector<std::string> out;
  std::string::size_type from = 0;
  while (from <= text.size()) {
    const auto to = std::min(text.find(sep, from), text.size());
    if (to > from) out.push_back(text.substr(from, to - from));
    from = to + 1;
  }
  return out;
}

inline std::string env_or(const char *name, const std::string &fallback) {
  const char *v = std::getenv(name);
  return v && *v ? std::string(v) : fallback;
}

// the keys of one group of an ini-like file; empty if the file or the group is missing
inline std::map<std::string, std::string> group(const std::string &file, const std::string &name) {
  std::map<std::string, std::string> keys;
  std::ifstream in(file);
  std::string line;
  bool inside = false;
  while (std::getline(in, line)) {
    while (!line.empty() && std::isspace(static_cast<unsigned char>(line.back()))) line.pop_back();
    if (line.empty() || line[0] == '#') continue;
    if (line[0] == '[') {
      inside = line == "[" + name + "]";
      continue;
    }
    const auto eq = line.find('=');
    if (!inside || eq == std::string::npos) continue;
    auto end = eq;
    while (end > 0 && line[end - 1] == ' ') end--;
    const auto value = line.find_first_not_of(' ', eq + 1);
    keys.emplace(line.substr(0, end), value == std::string::npos ? "" : line.substr(value));
  }
  return keys;
}

inline bool runnable(const std::string &program) {
  if (program.find('/') != std::string::npos) return access(program.c_str(), X_OK) == 0;
  for (const std::string &dir : split(env_or("PATH", "/usr/bin:/bin"), ':'))
    if (access((dir + "/" + program).c_str(), X_OK) == 0) return true;
  return false;
}

// the words of an Exec key, with the path in the place of %f, %F, %u or %U (at the end if none)
inline std::vector<std::string> command(const std::string &exec, const std::string &path) {
  std::vector<std::string> words;
  std::string word;
  bool quoted = false, pending = false, placed = false;
  auto end_word = [&] {
    if (pending) words.push_back(word);
    word.clear();
    pending = false;
  };
  for (std::size_t i = 0; i < exec.size(); i++) {
    const char c = exec[i];
    if (c == '"') {
      quoted = !quoted;
      pending = true;
    } else if (c == '\\' && quoted && i + 1 < exec.size()) {
      word += exec[++i];
    } else if (c == ' ' && !quoted) {
      end_word();
    } else if (c == '%' && i + 1 < exec.size()) {
      const char code = exec[++i];
      if (code == '%') word += '%';
      else if (std::string("fFuU").find(code) != std::string::npos && !placed) {
        word += path;
        placed = true;
      } else continue;  // the other codes are left out
      pending = true;
    } else {
      word += c;
      pending = true;
    }
  }
  end_word();
  if (!placed && !words.empty()) words.push_back(path);
  return words;
}

}  // namespace detail

// The program for the first of `types` that has one (the type itself, then its parents)
inline App find(const std::vector<std::string> &types, const std::string &path) {
  using detail::split;
  const std::string home = detail::env_or("HOME", "");
  std::vector<std::string> data = {detail::env_or("XDG_DATA_HOME", home + "/.local/share")};
  for (auto &d : split(detail::env_or("XDG_DATA_DIRS", "/usr/local/share:/usr/share"), ':')) data.push_back(d);

  std::vector<std::string> dirs = {detail::env_or("XDG_CONFIG_HOME", home + "/.config")};
  for (auto &d : split(detail::env_or("XDG_CONFIG_DIRS", "/etc/xdg"), ':')) dirs.push_back(d);
  for (auto &d : data) dirs.push_back(d + "/applications");

  std::vector<std::string> names;
  for (std::string desktop : split(detail::env_or("XDG_CURRENT_DESKTOP", ""), ':')) {
    for (char &c : desktop) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    names.push_back(desktop + "-mimeapps.list");
  }
  names.push_back("mimeapps.list");

  auto load = [&](const std::string &id, App &app) {
    for (const std::string &dir : data) {
      const std::string file = dir + "/applications/" + id;
      if (access(file.c_str(), R_OK) != 0) continue;
      auto keys = detail::group(file, "Desktop Entry");  // the first file of this name hides the rest
      if (keys["Hidden"] == "true") return false;
      if (!keys["TryExec"].empty() && !detail::runnable(keys["TryExec"])) return false;
      auto argv = detail::command(keys["Exec"], path);
      if (argv.empty() || !detail::runnable(argv[0])) return false;
      app.argv = argv;
      app.terminal = keys["Terminal"] == "true";
      return true;
    }
    return false;
  };
  auto first_of = [&](const std::string &file, const char *section, const std::string &type, App &app) {
    auto keys = detail::group(file, section);
    for (const std::string &id : split(keys[type], ';'))
      if (load(id, app)) return true;
    return false;
  };

  App app;
  for (const std::string &type : types)
    for (const std::string &dir : dirs)
      for (const std::string &name : names)
        if (first_of(dir + "/" + name, "Default Applications", type, app)) return app;
  for (const std::string &type : types)
    for (const std::string &dir : data)
      if (first_of(dir + "/applications/mimeinfo.cache", "MIME Cache", type, app)) return app;
  return app;
}

}  // namespace mimeapps
}  // namespace edelib

#endif
