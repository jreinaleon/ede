// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// What copy, move and delete work on, with no window (tested by itself). In these lists a
// directory ends in '/'; a symbolic link that is not to be followed does not.

#ifndef EDE_FsOps_H
#define EDE_FsOps_H

#include <functional>
#include <string>
#include <vector>

struct Walk {
	// copying takes what a link points to; deleting and moving take the link itself
	bool follow_links = false;
	// true for a directory that is taken in one piece, without listing what is in it
	std::function<bool(const std::string&)> whole;
	// called for each entry; false stops
	std::function<bool()> go_on;
};

// Adds path and, if it is a directory, everything in it (parents first). False if stopped.
bool list_tree(const std::string& path, const Walk& walk, std::vector<std::string>& list);

// Removes what list_tree() listed: first files and links, then the directories, deepest first
void remove_listed(const std::vector<std::string>& list,
                   const std::function<void(const std::string& path, bool directory, int error)>& failed);

// True if path (the link itself, if it is one) can be renamed into the directory dir
bool same_filesystem(const std::string& dir, const std::string& path);

#endif
