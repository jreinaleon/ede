/*
 *
 * ede-files - EDE File Manager
 * Part of Equinox Desktop Environment (EDE).
 * Copyright (c) 2000-2006 EDE Authors.
 *
 * This program is licenced under terms of the
 * GNU General Public Licence version 2 or newer.
 * See COPYING for details.
 */

// Functions for filesystems

#include "filesystem.h"

#include <fstream>
#include <sstream>
#include <string_view>
#include <sys/vfs.h> // used for statfs()


// Read filesystems - adapted from fltk file chooser
std::vector<MountEntry> read_mounts() {
	std::vector<MountEntry> mounts;

	for (const char* table : {"/etc/mnttab", "/etc/mtab", "/etc/fstab", "/etc/vfstab"}) {
		std::ifstream mtab(table);
		if (!mtab) continue;

		std::string line;
		while (std::getline(mtab, line)) {
			if (line.starts_with('#')) continue;
			std::istringstream fields(line);
			MountEntry entry;
			if (fields >> entry.device >> entry.mountpoint >> entry.type)
				mounts.push_back(std::move(entry));
		}
		break;
	}
	return mounts;
}


// Get mount point of filesystem for given file
const char* find_fs_for(const char* file) {
	// read on first access
	static const std::vector<MountEntry> mounts = read_mounts();

	// Find filesystem for file (largest mount point match)
	const std::string_view path = file;
	const char* best = nullptr;
	size_t best_len = 0;
	for (const MountEntry& mount : mounts) {
		if (path.starts_with(mount.mountpoint) && mount.mountpoint.size()>best_len) {
			best_len = mount.mountpoint.size();
			best = mount.mountpoint.c_str();
		}
	}
	return best; // there should always be root
}


// Tests if two files are on the same filesystem
// This can't use statfs cause there is no way to compare 
// two "struct statfs" values
bool is_on_same_fs(const char* file1, const char* file2) {
	const char* fs1 = find_fs_for(file1);
	const char* fs2 = find_fs_for(file2);
	// See if file2 matches the same filesystem
	return fs1 && fs2 && std::string_view(fs1)==fs2;
}


// Find filesystem total size and free space (in bytes)
// dir is any directory on the filesystem
bool fs_usage(const char* dir, double &total, double &free) {
	struct statfs statfs_buffer;
	if (statfs(dir, &statfs_buffer)!=0) return false;

	total = double(statfs_buffer.f_bsize) * statfs_buffer.f_blocks;
	free = double(statfs_buffer.f_bsize) * statfs_buffer.f_bavail; // This is what df returns
	return true;
}
