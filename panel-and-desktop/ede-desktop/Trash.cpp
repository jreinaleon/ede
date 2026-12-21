// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include <edelib/Nls.h>
#include "Trash.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <filesystem>

#include <edelib/Util.h>

namespace fs = std::filesystem;

static fs::path trash_root(void) {
	const char *data = getenv("XDG_DATA_HOME");
	if(data && data[0] == '/')
		return fs::path(data) / _("Trash");
	return fs::path(edelib::dir_home()) / ".local/share/Trash";
}

static void make_dirs(void) {
	std::error_code ec;
	for(const char *sub : {"files", "info"})
		fs::create_directories(trash_root() / sub, ec);
	/* private to the user, as the specification asks */
	fs::permissions(trash_root(), fs::perms::owner_all, ec);
}

std::string trash_files_dir(void) {
	make_dirs();
	return (trash_root() / "files").string();
}

bool trash_has_items(void) {
	std::error_code ec;
	fs::directory_iterator it(trash_root() / "files", ec);
	return !ec && it != fs::directory_iterator();
}

/* the Path key of a .trashinfo file is escaped as in a URL */
static std::string url_escape(const std::string &s) {
	std::string out;
	for(unsigned char c : s) {
		if((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
		   strchr("-_.~/", c)) {
			out += (char)c;
		} else {
			char buf[4];
			snprintf(buf, sizeof(buf), "%%%02X", c);
			out += buf;
		}
	}
	return out;
}

bool trash_put(const std::string &path, std::string &error) {
	make_dirs();

	std::string base = fs::path(path).filename().string();
	char date[32] = "";
	time_t now = time(NULL);
	struct tm tm;
	if(localtime_r(&now, &tm))
		strftime(date, sizeof(date), "%Y-%m-%dT%H:%M:%S", &tm);

	std::string text = "[Trash Info]\nPath=" + url_escape(path) + "\nDeletionDate=" + date + "\n";

	/* the info file reserves the name: O_EXCL, then the next number */
	for(int n = 1; n < 10000; n++) {
		std::string name = n == 1 ? base : base + "." + std::to_string(n);
		fs::path info = trash_root() / "info" / (name + ".trashinfo");
		fs::path dest = trash_root() / "files" / name;

		int fd = open(info.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
		if(fd < 0) {
			if(errno == EEXIST) continue;
			error = strerror(errno);
			return false;
		}

		std::error_code ec;
		bool written = write(fd, text.data(), text.size()) == (ssize_t)text.size();
		written = close(fd) == 0 && written;
		if(written && fs::exists(fs::symlink_status(dest, ec))) {
			fs::remove(info, ec);
			continue;
		}

		if(written && rename(path.c_str(), dest.c_str()) == 0)
			return true;

		error = strerror(errno);
		fs::remove(info, ec);
		return false;
	}

	error = strerror(EEXIST);
	return false;
}

bool trash_empty(std::string &error) {
	bool ok = true;
	for(const char *sub : {"files", "info"}) {
		std::error_code ec;
		for(fs::directory_iterator it(trash_root() / sub, ec), end; !ec && it != end; it.increment(ec)) {
			std::error_code rm;
			/* a link is removed, not what it points to */
			fs::remove_all(it->path(), rm);
			if(rm) {
				error = it->path().string() + ": " + rm.message();
				ok = false;
			}
		}
	}
	return ok;
}
