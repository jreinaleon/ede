/*
 * $Id: ede-desktop.cpp 3567 2013-10-28 23:42:40Z karijes $
 *
 * Copyright (C) 2013 Sanel Zukan
 * 
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 * 
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 * 
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
 */
 
#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include <signal.h>
#include <time.h>
#include <stdlib.h>
#include <FL/Fl.H>
#include <edelib/Ede.h>

#include "Desktop.h"

static Desktop *desktop;
static volatile sig_atomic_t quitting;
static bool reopen_pending;

static void exit_signal(int signum) {
	quitting = 1;
	if(desktop) desktop->hide();
}

/*
 * The compositor closed the layer surface (its output went away). Recreate it on
 * another output instead of quitting; with no output at all, the compositor closes it
 * again and this retries every second.
 */
static void reopen_cb(void *) {
	reopen_pending = false;
	if(!quitting) desktop->show();
}

static void layer_closed_cb(Fl_Widget *, void *) {
	/* destroy only the surface; the icons and the wallpaper stay */
	desktop->hide();
	if(!reopen_pending) {
		reopen_pending = true;
		Fl::add_timeout(1.0, reopen_cb);
	}
}

int main(int argc, char **argv) {
	EDE_APPLICATION(EDE_DESKTOP_APP);
	desktop = NULL;

	signal(SIGTERM, exit_signal);
	signal(SIGKILL, exit_signal);
	signal(SIGINT,  exit_signal);

	/* initialize random number generator */
	srand(time(NULL));
	
	desktop = new Desktop();
	desktop->callback(layer_closed_cb);
	desktop->show();

	/* not Fl::run(): it returns while the surface waits to be recreated */
	while(!quitting && (desktop->shown() || reopen_pending))
		Fl::wait(1e20);
	return 0;
}
