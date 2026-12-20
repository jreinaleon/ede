/*
 * SPDX-FileCopyrightText: 2026 Jose Reina Leon
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

/* Small helpers for the tests that write sample files; not part of the library. */
#ifndef TEST_IO_H
#define TEST_IO_H

#include <filesystem>
#include <fstream>
#include <string>
#include <string.h>

enum { FIO_WRITE = 1 };

class File {
	std::ofstream out;
public:
	bool open(const char *name, int) { out.open(name, std::ios::trunc); return out.good(); }
	bool write(const char *buf, unsigned int len) { out.write(buf, len); return out.good(); }
	bool write(const char *buf) { return write(buf, strlen(buf)); }
	void close() { out.close(); out.clear(); }
};

#endif
