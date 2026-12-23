// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Running a command without waiting for it, and moving what was extracted into place.

#ifndef EDE_ARCHIVE_JOB_H
#define EDE_ARCHIVE_JOB_H

#include <string>
#include <vector>

#include <sys/types.h>

#include <edelib/Handle.h>

#include "archive.h"

namespace arc {

struct Result {
	std::string output, errors;
	bool ok = false;
	bool needs_password = false;  // the tool asked for one that it did not get, or a wrong one
	bool too_long = false;        // more output than is read
};

class Job {
public:
	Job() = default;
	~Job();
	Job(const Job &) = delete;
	Job &operator=(const Job &) = delete;

	bool start(const Command &command);
	bool running() const { return pid > 0; }
	int output_fd() const { return out.get(); }
	int error_fd() const { return err.get(); }
	// Reads what there is. True when the command has ended and 'result' is complete.
	bool poll(Result &result);
	void cancel();

private:
	pid_t pid = -1;
	edelib::UniqueFd out, err;
	Result gathered;
	void kill_all();
	void drain(edelib::UniqueFd &fd, std::string &into, size_t limit);
};

// Start and wait (tests, and short work)
Result run(const Command &command);

// Names that are both in 'from' and in 'to' and would be overwritten (folders are merged)
std::vector<std::string> conflicts(const std::string &from, const std::string &to);

enum class Existing { REPLACE, KEEP_BOTH };
// Moves everything in 'from' into 'to'. Links of 'to' are never followed. Returns the names that
// could not be moved.
std::vector<std::string> merge(const std::string &from, const std::string &to, Existing existing);

// Removes a folder of work, even with folders that the archive left without write permission
void remove_tree(const std::string &path);

}  // namespace arc

#endif
