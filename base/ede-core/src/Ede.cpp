/*
 *
 * EDE specific code
 * Copyright (c) 2010-2012 edelib authors
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this library. If not, see <http://www.gnu.org/licenses/>.
 */

#include <fstream>
#include <string>
#include <FL/Fl.H>
#include <FL/Fl_Window.H>
#include <edelib/Ede.h>
#include <edelib/Debug.h>
#include <edelib/Db.h>
#include <edelib/Rounded.h>
#include <locale.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>
#include <stdio.h>

/* various flags used internally */
#define EDE_BOOTSTRAP_SYSLOG (1 << 1)

namespace edelib {

/* in MessageBox.cpp */
void translate_fltk_labels(void);

static void syslog_logger(int t, const char *domain, const char *msg) {
	int pr;
	const char *str;

	switch(t) {
		case EDELIB_ERROR_MESSAGE_WARNING:
			pr = LOG_WARNING;
			str = "warning";
			break;
		case EDELIB_ERROR_MESSAGE_FATAL:
			pr = LOG_CRIT;
			str = "fatal";
			break;
		case EDELIB_ERROR_MESSAGE_DEBUG:
		default:
			pr = LOG_INFO;
			str = "debug";
			break;
	}

	if(domain)
		syslog(pr, "[%s] (%s) %s", domain, str, msg);
	else
		syslog(pr, "(%s) %s", str, msg);
}

/* true if the first argument after the program name is exactly 'what' (read from /proc: the macro has no argv) */
static bool first_argument_is(const char *what) {
	/* NUL separated arguments; skip argv[0] */
	std::ifstream f("/proc/self/cmdline");
	std::string arg;
	return std::getline(f, arg, '\0') && std::getline(f, arg, '\0') && arg == what;
}

ApplicationBootstrap::ApplicationBootstrap(const char *name, const char *path) : flags(0) {
	init(name, path);
}

ApplicationBootstrap::ApplicationBootstrap(const char *name, const char *path, const char *version) : flags(0) {
	/* before anything else is started: no window, no theme, no display needed */
	if(version && first_argument_is("--version")) {
		printf("%s %s\n", name ? name : "ede", version);
		fflush(stdout);
		exit(0);
	}
	init(name, path);
}

void ApplicationBootstrap::init(const char *name, const char *path) {
	nls_support_init(name, path);
	translate_fltk_labels();

	/* here too, for the programs that do not use edelib::Window */
	{
		Db db;
		if(db.open_default() && db.get("theme.rounded", "") == "1")
			rounded_corners(true);
	}

	/*
	 * Dates in the user's language and calendar conventions (month and day names, first day of
	 * the week, 12 or 24 hours). Only LC_TIME: LC_NUMERIC would change the decimal point that
	 * the parsers of numbers in settings and files expect.
	 */
	setlocale(LC_TIME, "");

	/*
	 * Name the windows after the program (WM_CLASS, and the app_id under XWayland); otherwise
	 * every EDE window is "FLTK", so window rules and taskbars cannot tell them apart
	 */
	const char *current = Fl_Window::default_xclass();
	if(name && (!current || strcmp(current, "FLTK") == 0))
		Fl_Window::default_xclass(name);

	/* Fl_Native_File_Chooser shows FLTK's own dialog, like the rest of EDE, not the GTK one */
	Fl::option(Fl::OPTION_FNFC_USES_GTK, false);

	/* enable system logger if set */
	if(getenv("EDE_SYSLOG_ENABLE"))
		flags |= EDE_BOOTSTRAP_SYSLOG;

	if(flags & EDE_BOOTSTRAP_SYSLOG) {
		setlogmask(LOG_UPTO (LOG_INFO));
		openlog("ede", LOG_CONS | LOG_PID, LOG_USER);
		edelib_error_message_handler_install(syslog_logger);
	}
}

ApplicationBootstrap::~ApplicationBootstrap() {
	if(flags & EDE_BOOTSTRAP_SYSLOG)
		closelog();
}

}
