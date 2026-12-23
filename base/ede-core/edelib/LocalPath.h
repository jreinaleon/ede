// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: LGPL-2.0-or-later

/*
 * The path of a dropped or given address: a plain path, or a local file:// URI. Header-only.
 */

#ifndef __EDELIB_LOCALPATH_H__
#define __EDELIB_LOCALPATH_H__

#include <cstddef>
#include <string>

namespace edelib {

// Only the first line of `text` counts. Empty for a file:// address without a path.
inline std::string local_path(std::string text) {
  const std::size_t line = text.find_first_of("\r\n");
  if (line != std::string::npos) text.erase(line);
  if (text.rfind("file://", 0) != 0) return text;
  text.erase(0, 7);
  const std::size_t slash = text.find('/');
  if (slash == std::string::npos) return {};
  text.erase(0, slash);
  auto hex = [](char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
  };
  std::string ret;
  for (std::size_t i = 0; i < text.size(); i++) {
    if (text[i] == '%' && i + 2 < text.size() && hex(text[i + 1]) >= 0 && hex(text[i + 2]) >= 0) {
      ret += static_cast<char>(hex(text[i + 1]) * 16 + hex(text[i + 2]));
      i += 2;
    } else {
      ret += text[i];
    }
  }
  return ret;
}

}

#endif
