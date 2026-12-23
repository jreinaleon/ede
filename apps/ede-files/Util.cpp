/*
 *
 * Library of useful functions
 * Part of Equinox Desktop Environment (EDE).
 * Copyright (c) 2000-2006 EDE Authors.
 *
 * This program is licenced under terms of the
 * GNU General Public Licence version 2 or newer.
 * See COPYING for details.
 */

#include "Util.h"

#include <stdarg.h>
#include <stdio.h>
#include <time.h>

// Returns nicely formatted string for byte sizes
std::string nice_size(double size) {
	const double kB=1024, MB=kB*1024, GB=MB*1024;
	if (size<kB) return tsprintf("%.0f B",size);
	if (size<10*kB) return tsprintf("%.2f kB",size/kB);
	if (size<100*kB) return tsprintf("%.1f kB",size/kB);
	if (size<MB) return tsprintf("%.0f kB",size/kB);
	if (size<10*MB) return tsprintf("%.2f MB",size/MB);
	if (size<GB) return tsprintf("%.0f MB",size/MB);
	if (size<10*GB) return tsprintf("%.2f GB",size/GB);
	return tsprintf("%.1f GB",size/GB);
}


std::string nice_time(long int epoch) {
	const time_t k = (time_t)epoch;
	const struct tm *timeptr = localtime(&k);
	if (!timeptr) return std::string();
	// Date/time format should be moved to configuration
	return tsprintf("%.2d.%.2d.%.4d. %.2d:%.2d", timeptr->tm_mday, timeptr->tm_mon+1, 1900+timeptr->tm_year, timeptr->tm_hour, timeptr->tm_min);
}


// printf() into a string; the formats are translated, so std::format cannot be used
std::string tsprintf(const char *format, ...)
{
	va_list args, copy;
	va_start(args, format);
	va_copy(copy, args);
	const int len = vsnprintf(nullptr, 0, format, copy);
	va_end(copy);

	std::string text(len > 0 ? len : 0, '\0');
	if (len > 0) vsnprintf(text.data(), text.size() + 1, format, args);
	va_end(args);
	return text;
}
