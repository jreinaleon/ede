// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Starting this same program again, in the background or to ring

#pragma once

#include <csignal>
#include <spawn.h>
#include <string>
#include <sys/types.h>
#include <unistd.h>
#include <vector>

extern "C" char **environ;

namespace alarms {

// Not waited for: the caller ignores SIGCHLD. The new program does not.
inline bool start_self(std::vector<std::string> args, bool new_session) {
	args.insert(args.begin(), "ede-alarms");
	std::vector<char *> argv;
	for (std::string &a : args) argv.push_back(a.data());
	argv.push_back(nullptr);

	posix_spawnattr_t attributes;
	posix_spawnattr_init(&attributes);
	sigset_t defaults;
	sigemptyset(&defaults);
	sigaddset(&defaults, SIGCHLD);
	posix_spawnattr_setsigdefault(&attributes, &defaults);
	posix_spawnattr_setflags(&attributes, short(POSIX_SPAWN_SETSIGDEF | (new_session ? POSIX_SPAWN_SETSID : 0)));
	pid_t pid = -1;
	const int result = posix_spawn(&pid, "/proc/self/exe", nullptr, &attributes, argv.data(), environ);
	posix_spawnattr_destroy(&attributes);
	return result == 0;
}

}
