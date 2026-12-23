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


#ifndef edelib_Util_h
#define edelib_Util_h

#include <string>

// A number of bytes as a human-readable file size. It is a double since it can
// store larger numbers than long (e.g. >4GB)
std::string nice_size(double size);

// Nicely formatted date and time of a number of seconds since the Epoch
std::string nice_time(long int epoch);

// sprintf() that returns a std::string, for user interface messages
std::string tsprintf(const char* format, ...) __attribute__((format(printf, 1, 2)));

#endif
