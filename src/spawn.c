// SPDX-License-Identifier: GPL-2.0-or-later
#include "spawn.h"

#include <signal.h>
#include <stdio.h>
#include <unistd.h>

#include <wlr/util/log.h>

bool spawn_argv(char *const *argv)
{
	pid_t pid = fork();
	if (pid < 0) {
		wlr_log_errno(WLR_ERROR, "fork");
		return false;
	}
	if (pid == 0) {
		// The event loop blocks signals for signalfd; the program must not inherit that.
		sigset_t set;
		sigemptyset(&set);
		sigprocmask(SIG_SETMASK, &set, nullptr);
		// The words come from the operator's command line or from the configuration the
		// user wrote, never from a shell: nothing is expanded or interpreted.
		execvp(argv[0], argv); // NOLINT(clang-analyzer-optin.taint.GenericTaint)
		perror(argv[0]);
		_exit(127);
	}
	return true;
}
