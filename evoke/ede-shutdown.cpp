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
#include <signal.h>
#include <sys/types.h>

#include <FL/Fl.H>
#include <FL/x.H>
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <edelib/Nls.h>
#include <edelib/MessageBox.h>

#include "Logout.h"
#include "SystemPower.h"

EDELIB_NS_USING(alert)

/* X11 session: evoke shows the dialog and closes the session when this root property is set */
static int ask_evoke(void) {
	fl_open_display();
	if(!fl_display) {
		puts("Unable to open default display");
		return 1;
	}

	Atom ede_quit = XInternAtom(fl_display, "_EDE_EVOKE_SHUTDOWN_ALL", False);
	long dummy = 1;

	XChangeProperty(fl_display, RootWindow(fl_display, fl_screen),
            ede_quit, XA_CARDINAL, 32, PropModeReplace, (unsigned char*)&dummy, 1);
	XSync(fl_display, False);
	return 0;
}

/* labwc session (no evoke): show the dialog here and end the session through labwc */
static int quit_labwc_session(pid_t labwc_pid) {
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
			/* labwc exits cleanly on SIGTERM, which ends startede-labwc and the session */
			if(kill(labwc_pid, SIGTERM) != 0) {
				alert(_("Unable to end the labwc session"));
				return 1;
			}
			return 0;
	}
}

int main(int argc, char** argv) {
	/* labwc exports its process id to the programs it starts (the EDE autostart included) */
	const char *labwc_pid = getenv("LABWC_PID");
	if(labwc_pid) {
		pid_t pid = (pid_t)strtol(labwc_pid, NULL, 10);
		if(pid > 1)
			return quit_labwc_session(pid);
	}

	return ask_evoke();
}
