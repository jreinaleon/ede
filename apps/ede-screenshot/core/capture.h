// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// What ede-screenshot does without a window: run grim, slurp and wl-copy without blocking,
// read the list of windows of the compositor and choose where a picture is saved.

#pragma once

#include <ctime>
#include <string>
#include <sys/types.h>
#include <vector>

namespace shot {

// A program running beside the caller; no shell. poll() is called until it returns true.
class Child {
public:
	Child() = default;
	Child(const Child &) = delete;
	Child &operator=(const Child &) = delete;
	~Child();  // a child still running is killed

	// `input` goes to its standard input; `input_file`, if given, is used instead.
	// With `capture` false its output is thrown away (wl-copy leaves a process behind that
	// would keep a pipe open). False if it cannot be started.
	bool start(const std::vector<std::string> &argv, const std::string &input = {},
	           const std::string &input_file = {}, bool capture = true);
	bool poll();  // true once it has ended
	bool running() const { return pid_ > 0; }
	bool succeeded() const { return ok_; }
	const std::string &output() const { return out_; }  // standard output
	const std::string &errors() const { return err_; }  // standard error
	// SIGINT: asks a program such as wf-recorder to finish its file and end
	void interrupt();
	void stop();  // kills it

private:
	void drain(int &fd, std::string &into);

	pid_t pid_ = -1;
	int out_fd_ = -1, err_fd_ = -1;
	std::string out_, err_;
	bool ok_ = false;
};

// True if the program is in PATH
bool have_program(const std::string &name);

// "X,Y WxH" with a size above zero, as slurp writes it and grim takes it
bool valid_geometry(const std::string &text);

// The reply of the compositor to "windows" ("ok X,Y WxH;X,Y WxH"): one rectangle per window.
// False if it is not such a reply.
bool parse_windows(const std::string &reply, std::vector<std::string> &rectangles);

// "Screenshot_2026-12-23_09-05-00.png"
std::string file_name(std::time_t when);

// The user's folder for pictures (XDG_PICTURES_DIR of user-dirs.dirs), else ~/Pictures if it
// exists, else the home folder
std::string pictures_dir(const std::string &home, const std::string &config_home);

// The same for videos (XDG_VIDEOS_DIR, ~/Videos)
std::string videos_dir(const std::string &home, const std::string &config_home);

// The last line of a text that says something
std::string last_line(const std::string &text);

}  // namespace shot
