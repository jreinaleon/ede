// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// How much space a folder takes, file by file, as `du` counts it: the blocks really used,
// a file with several names once, links not followed, other filesystems not entered.
// No window here.

#ifndef EDE_DISKUSAGE_SCAN_H
#define EDE_DISKUSAGE_SCAN_H

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace diskusage {

enum class Kind {
	Folder,
	File,        // anything that is not a folder, a link included
	Mount,       // a folder where another filesystem starts: not measured
	SmallFiles,  // the smallest files of a folder, added together
};

struct Node {
	std::string name;         // the bytes of the file system; empty for SmallFiles
	std::uint64_t size = 0;   // bytes used on the disk, everything inside included
	std::uint64_t files = 0;  // files inside (1 for a file)
	Kind kind = Kind::File;
	bool unreadable = false;  // a folder that could not be read: its size is not whole
	Node *parent = nullptr;
	std::vector<std::unique_ptr<Node>> children;  // the largest first
};

struct Limits {
	std::size_t files_per_folder = 200;  // the rest go in one SmallFiles node
	int depth = 400;                     // folders inside folders (one descriptor each)
};

// shared with the thread that shows the progress
struct Progress {
	std::atomic<bool> cancel{false};
	std::atomic<std::uint64_t> entries{0}, bytes{0};
};

struct Result {
	std::unique_ptr<Node> root;  // null: cancelled, or the folder could not be opened
	int error = 0;               // errno when the folder could not be opened
	std::uint64_t unreadable = 0;  // folders that could not be read
};

// The name of the root is `path` itself.
Result scan(const std::string &path, Progress &progress, const Limits &limits = {});

// the whole path of a node of a scan
std::string path_of(const Node &node);

// a name from the disk as safe UTF-8 to draw: bad bytes and control characters become '?'
std::string printable(std::string_view text);

}  // namespace diskusage

#endif
