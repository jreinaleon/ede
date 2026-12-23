// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: LGPL-2.0-or-later

/*
 * Screen brightness of the first backlight device, through brightnessctl (which asks logind
 * to write it, so no privileges are needed in the session). Every call runs a short, fixed
 * command: no user text reaches the shell. Without the tool or without a backlight
 * (desktops, virtual machines) read() returns false and the caller hides its controls.
 */

#ifndef __EDELIB_BACKLIGHT_H__
#define __EDELIB_BACKLIGHT_H__

#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>

#include <edelib/Handle.h>

namespace edelib {

namespace backlight_detail {

/* percentage from a "brightnessctl -m info" line (name,class,value,45%,max), -1 if invalid */
inline int parse(std::string_view line) {
  for (int i = 0; i < 3; i++) {
    const auto comma = line.find(',');
    if (comma == std::string_view::npos) return -1;
    line.remove_prefix(comma + 1);
  }
  int v = -1;
  const auto [end, error] = std::from_chars(line.data(), line.data() + line.size(), v);
  if (error != std::errc() || end == line.data() + line.size() || *end != '%' || v < 0 || v > 100)
    return -1;
  return v;
}

inline bool set(const std::string &value) {
  /* --min-value: never fully dark, the user could not see how to undo it */
  const std::string cmd =
      "brightnessctl -q --class=backlight --min-value=1 set " + value + " >/dev/null 2>&1";
  return std::system(cmd.c_str()) == 0;
}

} // namespace backlight_detail

/* current brightness in percent; false if there is nothing to control */
inline bool backlight_read(int &percent) {
  PipeHandle f(popen("brightnessctl --class=backlight -m info 2>/dev/null", "r"));
  if (!f) return false;
  char line[256];
  const bool got = std::fgets(line, sizeof(line), f.get()) != nullptr;
  const bool ok = pclose(f.release()) == 0 && got;
  if (!ok) return false;
  const int v = backlight_detail::parse(line);
  if (v < 0) return false;
  percent = v;
  return true;
}

/* set the brightness, 1 to 100 percent */
inline bool backlight_set(int percent) {
  if (percent < 1) percent = 1;
  if (percent > 100) percent = 100;
  return backlight_detail::set(std::to_string(percent) + "%");
}

/*
 * Raise (delta > 0) or lower the brightness by delta percent. On devices with few levels a
 * percentage step can round to the same level: then move by one level.
 */
inline bool backlight_change(int delta) {
  int before = 0, after = 0;
  if (delta == 0 || !backlight_read(before) || !backlight_set(before + delta)) return false;
  if (backlight_read(after) && after == before && !(delta < 0 ? before <= 1 : before >= 100))
    return backlight_detail::set(delta > 0 ? "1+" : "1-");
  return true;
}

} // namespace edelib

#endif
