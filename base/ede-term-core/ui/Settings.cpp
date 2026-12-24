// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Settings.h"

#include <edelib/Db.h>

#include <algorithm>

namespace edeterm {

Settings load_settings() {
	Settings s;
	edelib::Db db;
	if (!db.open_default()) return s;
	s.font = db.get("terminal.font", s.font);
	s.font_size = int(std::clamp<long>(db.get_long("terminal.font_size", s.font_size),
	                                   Settings::MIN_SIZE, Settings::MAX_SIZE));
	s.scheme = db.get("terminal.scheme", s.scheme);
	s.scrollback = int(std::clamp<long>(db.get_long("terminal.scrollback", s.scrollback), 0,
	                                    Settings::MAX_SCROLLBACK));
	if (s.font.empty() || s.font.size() > 127) s.font = Settings().font;
	return s;
}

bool save_settings(const Settings &s, std::string &error) {
	edelib::Db db;
	const bool ok = db.open_default(true) && db.set("terminal.font", s.font) &&
	                db.set("terminal.font_size", std::to_string(s.font_size)) &&
	                db.set("terminal.scheme", s.scheme) &&
	                db.set("terminal.scrollback", std::to_string(s.scrollback));
	if (!ok) error = db.error();
	return ok;
}

}  // namespace edeterm
