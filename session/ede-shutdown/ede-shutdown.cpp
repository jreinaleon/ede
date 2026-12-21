// SPDX-FileCopyrightText: 2009-2026 EDE Authors
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * ede-shutdown, a command to quit EDE
 * Part of Equinox Desktop Environment (EDE).
 * Copyright (c) 2009-2026 EDE Authors.
 *
 * This program is licensed under terms of the 
 * GNU General Public License version 2 or newer.
 * See COPYING for details.
 */

#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <sys/types.h>

#include <FL/Fl.H>
#include <FL/platform.H>
#include <edelib/Nls.h>
#include <edelib/Ede.h>
#include <edelib/MessageBox.h>
#include <edelib/CompositorSession.h>

#include "Logout.h"
#include "SystemPower.h"

#ifndef EDE_PROGRAM_VERSION
# define EDE_PROGRAM_VERSION "unknown"
#endif

EDELIB_NS_USING(alert)
EDELIB_NS_USING(compositor_session)
EDELIB_NS_USING(compositor_command)

/* show the logout dialog and end the session (the EDE compositor, or labwc if labwc_pid is set), restart or shut down */
static int quit_session(pid_t labwc_pid) {
	fl_open_display();

	int ret = logout_dialog_show(Fl::w(), Fl::h(), LOGOUT_OPT_SHUTDOWN | LOGOUT_OPT_RESTART);
	if(ret == LOGOUT_RET_CANCEL)
		return 0;

	send_ede_quit_signal();

	switch(ret) {
		case LOGOUT_RET_RESTART:
			return system_power_action(true, NULL) ? 0 : 1;
		case LOGOUT_RET_SHUTDOWN:
			return system_power_action(false, NULL) ? 0 : 1;
		case LOGOUT_RET_LOGOUT:
		default:
			/* the EDE compositor leaves on the IPC command "exit"; labwc exits cleanly on SIGTERM.
			   Either ends startede-compositor / startede-labwc and with it the session */
			if(labwc_pid <= 1 ? !compositor_command("exit") : kill(labwc_pid, SIGTERM) != 0) {
				alert(_("Unable to end the session"));
				return 1;
			}
			return 0;
	}
}

int main(int argc, char** argv) {
	if(argc > 1 && strcmp(argv[1], "--version") == 0) {
		puts("ede-shutdown " EDE_PROGRAM_VERSION);
		return 0;
	}

	EDE_APPLICATION("ede-shutdown");

	/* the EDE compositor first (its socket answers); else labwc, which exports its process id
	   to the programs it starts (the EDE autostart included) */
	pid_t pid = 0;
	if(!compositor_session()) {
		const char *labwc_pid = getenv("LABWC_PID");
		pid = labwc_pid ? (pid_t)strtol(labwc_pid, NULL, 10) : 0;
		if(pid <= 1) {
			fputs(_("ede-shutdown: not running in an EDE session (compositor or labwc)\n"), stderr);
			return 1;
		}
	}

	return quit_session(pid);
}
