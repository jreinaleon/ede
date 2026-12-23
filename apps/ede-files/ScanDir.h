/*
 *
 * ede-files - EDE File Manager
 * Part of Equinox Desktop Environment (EDE).
 * Copyright (c) 2000-2007 EDE Authors.
 *
 * This program is licenced under terms of the
 * GNU General Public Licence version 2 or newer.
 * See COPYING for details.
 */

// scandir(3) with its results owned by the standard library

#ifndef EDE_ScanDir_H
#define EDE_ScanDir_H

#include <dirent.h>
#include <string>
#include <vector>

#include <edelib/Handle.h>

typedef int (scan_compare_type)(const struct dirent**, const struct dirent**);

// Names in dir, sorted by compare; empty if it cannot be read (else there are "." and ".." at least)
inline std::vector<std::string> scan_names(const char* dir, scan_compare_type* compare) {
	std::vector<std::string> names;
	struct dirent** raw = nullptr;
	const int size = scandir(dir, &raw, nullptr, compare);
	if (size < 0) return names;

	edelib::MallocPtr<struct dirent*> list(raw);
	names.reserve(size);
	for (int i=0; i<size; i++) {
		edelib::MallocPtr<struct dirent> entry(raw[i]);
		names.emplace_back(entry->d_name);
	}
	return names;
}

#endif
