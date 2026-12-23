// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: LGPL-2.0-or-later

/*
 * A number of bytes as text for people: "512 B", "1.5 KiB", "3.0 GiB" (units of 1024, the
 * decimal mark of the locale). Header-only.
 */

#ifndef __EDELIB_SIZEFORMAT_H__
#define __EDELIB_SIZEFORMAT_H__

#include <cstdio>
#include <string>

namespace edelib {

inline std::string format_size(double bytes) {
  static const char *const UNIT[] = {"B", "KiB", "MiB", "GiB", "TiB", "PiB"};
  int unit = 0;
  while (bytes >= 1024 && unit < 5) {
    bytes /= 1024;
    unit++;
  }
  char text[32];
  std::snprintf(text, sizeof(text), unit == 0 ? "%.0f %s" : "%.1f %s", bytes, UNIT[unit]);
  return text;
}

}

#endif
