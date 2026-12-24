// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// A process on a pseudo terminal.

#pragma once

#include <sys/types.h>

#include <optional>
#include <string>
#include <vector>

namespace edeterm {

class Pty {
public:
	Pty() = default;
	~Pty() { close(); }
	Pty(const Pty &) = delete;
	Pty &operator=(const Pty &) = delete;

	// Runs argv (empty: the user's shell) in cwd (empty: the current one).
	bool start(const std::vector<std::string> &argv, const std::string &cwd, int rows, int cols,
	           std::string &error);
	int fd() const { return fd_; }
	pid_t pid() const { return pid_; }
	void resize(int rows, int cols);
	// Reads what is there. 0: nothing for now; -1: the other side is closed.
	long read(char *data, size_t size);
	// Writes what fits and returns how much; -1 on error.
	long write(const char *data, size_t size);
	// The exit status once the process has ended (128 + signal if a signal ended it).
	std::optional<int> wait();
	// Ends the process and what it started, and closes the terminal.
	void close();
	// The name of the program in the foreground, if it is not the one that was started.
	std::string foreground() const;
	// True while a shell that writes its line again after a change of size has the terminal.
	bool at_prompt() const;
	// The directory of the foreground program, else of the started one.
	std::string cwd() const;

private:
	int fd_ = -1;
	pid_t pid_ = -1;
};

std::string user_shell();

}  // namespace edeterm
