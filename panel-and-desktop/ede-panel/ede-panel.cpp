// SPDX-FileCopyrightText: 2012 Sanel Zukan
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 *
 * Copyright (C) 2012 Sanel Zukan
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
#include <fcntl.h>
#include <string.h>
#include <unistd.h>
#include <FL/Fl.H>
#include <edelib/Ede.h>
#include <edelib/ForeignCallback.h>

#include "Panel.h"

static Panel *panel;
static volatile sig_atomic_t quitting;
static bool reopen_pending;

static int signal_pipe[2] = {-1, -1};

/*
 * Only async-signal-safe work here: the signal may arrive twice or in another thread
 * (pango's), and hide() unloads everything. The main loop does the rest.
 */
static void exit_signal(int signum) {
	quitting = 1;
	if(signal_pipe[1] >= 0) {
		char c = 0;
		ssize_t r = write(signal_pipe[1], &c, 1);
		(void)r;
	}
}

static void signal_pipe_cb(int fd, void *) {
	char buf[16];
	ssize_t r = read(fd, buf, sizeof(buf));
	(void)r;
}

/*
 * The compositor closed the layer surface (its output went away). Recreate it on
 * another output instead of quitting; with no output at all, the compositor closes it
 * again and this retries every second.
 */
static void reopen_cb(void *) {
	reopen_pending = false;
	if(quitting) return;
	panel->show();
	/* no output yet (the panel did not get a surface): try again */
	if(!panel->shown()) {
		reopen_pending = true;
		Fl::add_timeout(1.0, reopen_cb);
	}
}

static void layer_closed_cb(Fl_Widget *, void *) {
	/* destroy only the surface: Panel::hide() would unload the applets */
	panel->PanelWindow::hide();
	if(!reopen_pending) {
		reopen_pending = true;
		Fl::add_timeout(1.0, reopen_cb);
	}
}

static void apply_cb(void *);

/* ede-panel-conf saved new settings */
static void config_changed_cb(Fl_Window *, void *) {
	if(!Fl::has_timeout(apply_cb))
		Fl::add_timeout(0, apply_cb);
}

static void apply_cb(void *) {
	if(quitting) return;
	/* a menu of an applet is open: its widget must not go away under it */
	if(Fl::grab()) {
		Fl::repeat_timeout(0.5, apply_cb);
		return;
	}
	panel->apply_config();
	if(!panel->shown() && !reopen_pending) {
		reopen_pending = true;
		Fl::add_timeout(1.0, reopen_cb);
	}
}

int main(int argc, char **argv) {
	/* asks the running panel to open its start menu (the Super key of the compositor) */
	if(argc == 2 && strcmp(argv[1], "--start-menu") == 0) {
		edelib::foreign_callback_call("ede-start-menu");
		return 0;
	}

	EDE_APPLICATION("ede-panel");
	panel = NULL;

	if(pipe2(signal_pipe, O_CLOEXEC | O_NONBLOCK) == 0)
		Fl::add_fd(signal_pipe[0], FL_READ, signal_pipe_cb);
	signal(SIGTERM, exit_signal);
	signal(SIGINT,  exit_signal);
	
	panel = new Panel();
	panel->callback(layer_closed_cb);
	edelib::foreign_callback_add(panel, EDE_PANEL_CONFIG_CHANGED, config_changed_cb);
	panel->show();
	if(!panel->shown()) { /* started with no output: wait for one */
		reopen_pending = true;
		Fl::add_timeout(1.0, reopen_cb);
	}

	/* not Fl::run(): it returns while the surface waits to be recreated */
	while(!quitting && (panel->shown() || reopen_pending))
		Fl::wait(1e20);

	/* also when the surface is waiting to be recreated: unload the applets, save the config */
	panel->hide();
	return 0;
}
