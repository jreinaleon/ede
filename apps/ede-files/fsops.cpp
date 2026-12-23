// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "fsops.h"

#include <algorithm>
#include <cerrno>
#include <filesystem>
#include <sys/stat.h>
#include <unistd.h>

namespace fs = std::filesystem;

bool list_tree(const std::string& path, const Walk& walk, std::vector<std::string>& list) {
	std::error_code ec;
	// without the final '/', which would make the system follow a link
	std::string bare = path;
	while (bare.size() > 1 && bare.ends_with('/')) bare.pop_back();

	if (!walk.follow_links && fs::is_symlink(bare, ec)) {
		list.push_back(bare);
		return true;
	}

	const bool directory = fs::is_directory(bare, ec);
	const std::string entry = directory && !bare.ends_with('/') ? bare + '/' : bare;
	list.push_back(entry);
	if (!directory || (walk.whole && walk.whole(entry))) return true;

	// FIXME: report a directory that cannot be read
	std::vector<std::string> names;
	for (fs::directory_iterator it(entry, ec), end; !ec && it != end; it.increment(ec))
		names.push_back(it->path().filename().string());
	std::sort(names.begin(), names.end());

	for (const std::string& name : names)
		if ((walk.go_on && !walk.go_on()) || !list_tree(entry + name, walk, list))
			return false;
	return true;
}

void remove_listed(const std::vector<std::string>& list,
                   const std::function<void(const std::string&, bool, int)>& failed) {
	for (const std::string& path : list)
		if (!path.ends_with('/') && unlink(path.c_str()) != 0)
			failed(path, false, errno);

	for (auto path = list.rbegin(); path != list.rend(); ++path)
		if (path->ends_with('/') && rmdir(path->c_str()) != 0)
			failed(*path, true, errno);
}

bool same_filesystem(const std::string& dir, const std::string& path) {
	std::string bare = path;
	while (bare.size() > 1 && bare.ends_with('/')) bare.pop_back();
	struct stat to, from;
	return stat(dir.c_str(), &to) == 0 && lstat(bare.c_str(), &from) == 0 && to.st_dev == from.st_dev;
}
