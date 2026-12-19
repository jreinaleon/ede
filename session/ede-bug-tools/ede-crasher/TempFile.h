// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * A temporary file made with mkstemp(), for the crash dialog and the gdb output only.
 * Kept here, not in edelib, because nothing else needs it.
 */

#ifndef EDE_CRASHER_TEMPFILE_H
#define EDE_CRASHER_TEMPFILE_H

#include <errno.h>
#include <stdlib.h>
#include <unistd.h>
#include <string>

class TempFile {
private:
	int         fd_;
	int         err_;
	bool        auto_delete_;
	std::string name_;

public:
	TempFile() : fd_(-1), err_(0), auto_delete_(false) { }
	TempFile(const TempFile &) = delete;
	TempFile &operator=(const TempFile &) = delete;

	~TempFile() {
		close();
		if(auto_delete_) unlink();
	}

	/* the file is private (mkstemp makes it 0600); "XXXXXX" is appended to the prefix */
	bool create(const char *prefix) {
		std::string tmpl = std::string(prefix) + "XXXXXX";

		/* the name is changed in place by mkstemp() */
		char *buf = (char*)tmpl.c_str();
		errno = 0;
		fd_ = mkstemp(buf);
		if(fd_ == -1) {
			err_ = errno;
			return false;
		}

		name_ = tmpl;
		return true;
	}

	void close(void) {
		if(fd_ != -1) {
			::close(fd_);
			fd_ = -1;
		}
	}

	void unlink(void) {
		if(name_.empty()) return;
		close();
		::unlink(name_.c_str());
	}

	void set_auto_delete(bool v) { auto_delete_ = v; }
	const char *name(void) const { return name_.empty() ? NULL : name_.c_str(); }
	int handle(void) const { return fd_; }
	int status(void) const { return err_; }
};

#endif
