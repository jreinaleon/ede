// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: LGPL-2.0-or-later

/* The first day of the week of the current LC_TIME, which the C++ library does not give */

#ifndef __EDELIB_WEEK_H__
#define __EDELIB_WEEK_H__

#include <langinfo.h>
#include <stdint.h>

namespace edelib {

/*
 * 0 = Sunday ... 6 = Saturday (Monday in es_ES, Sunday in en_US and in the C locale). glibc gives
 * it as a day counted from a reference week (week-1stday, a Sunday or a Monday) plus
 * first_weekday (1 = that reference day).
 */
inline int first_weekday(void) {
#ifdef __GLIBC__
	const char *first = nl_langinfo(_NL_TIME_FIRST_WEEKDAY);
	/* the reference day is stored as a number (yyyymmdd), not as text */
	long origin = (long)(intptr_t)nl_langinfo(_NL_TIME_WEEK_1STDAY);
	if(!first || first[0] < 1 || first[0] > 7) return 0;

	int ref;
	if(origin == 19971130)      ref = 0; /* a Sunday */
	else if(origin == 19971201) ref = 1; /* a Monday */
	else return 0;

	return (ref + first[0] - 1) % 7;
#else
	return 0;
#endif
}

}

#endif
