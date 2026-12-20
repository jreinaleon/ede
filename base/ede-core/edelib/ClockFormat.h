// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: LGPL-2.0-or-later

/*
 * 12 or 24 hour clock. The setting is the key clock.format of the database ("12" or "24");
 * without a value of the user's the locale decides (LC_TIME, which EDE_APPLICATION sets from
 * the environment), so a Spanish system shows 24 hours and an American one 12.
 */

#ifndef __EDELIB_CLOCKFORMAT_H__
#define __EDELIB_CLOCKFORMAT_H__

#include <langinfo.h>
#include <string.h>
#include <string>

#include "Db.h"

namespace edelib {

/* database key of the clock format */
#define EDELIB_CLOCK_FORMAT_KEY "clock.format"

/* id of the foreign callback that tells running clocks the format changed (ForeignCallback.h) */
#define EDELIB_CLOCK_FORMAT_CHANGED "ede-clock-format"

/* true when the time format of the current LC_TIME uses 24 hours ("%T" in es_ES, "%r" in en_US) */
inline bool clock_locale_24_hours(void) {
	const char *f = nl_langinfo(T_FMT);
	if(!f || !*f) return true;
	return !(strstr(f, "%I") || strstr(f, "%l") || strstr(f, "%r") || strstr(f, "%p") || strstr(f, "%P"));
}

/* true when the clock shows 24 hours: the user's choice, else the locale's */
inline bool clock_24_hours(const Db &db) {
	std::string v = db.is_open() ? db.get(EDELIB_CLOCK_FORMAT_KEY, "") : std::string();
	if(v == "12") return false;
	if(v == "24") return true;
	return clock_locale_24_hours();
}

/*
 * strftime() format of the time of day; the 12 hour one adds the locale's a.m./p.m. (written
 * out, because t_fmt_ampm is empty in locales such as es_ES)
 */
inline const char *clock_time_format(bool h24, bool seconds) {
	if(h24) return seconds ? "%H:%M:%S" : "%H:%M";
	return seconds ? "%I:%M:%S %p" : "%I:%M %p";
}

}

#endif
