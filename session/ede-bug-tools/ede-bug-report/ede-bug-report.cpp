// SPDX-FileCopyrightText: 2009-2026 EDE Authors
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * ede-bug-report, a tool to report EDE bugs
 * Part of Equinox Desktop Environment (EDE).
 * Copyright (c) 2009-2026 EDE Authors.
 *
 * This program is licensed under terms of the
 * GNU General Public License version 2 or newer.
 * See COPYING for details.
 */

/*
 * The report used to be sent with XML-RPC to the EDE Bugzilla, which no longer exists. Now
 * the report is turned into a "new issue" link of the GitHub project and opened in the
 * browser, where the user reviews and submits it with their own account. Long reports
 * (a debugger dump does not fit in a URL) are copied to the clipboard as well, so they
 * can be pasted in the issue.
 */

#ifdef HAVE_CONFIG_H
#include <edelib/Handle.h>
#include <edelib/Nls.h>
#include <config.h>
#endif

#include <stdio.h>
#include <string.h>
#include <string>

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Text_Editor.H>
#include <FL/Fl_Text_Buffer.H>
#include <FL/Fl_Button.H>

#include <edelib/Window.h>
#include <edelib/WindowUtils.h>
#include <edelib/MessageBox.h>
#include <edelib/Run.h>
#include <edelib/Debug.h>
#include <edelib/Ede.h>

#include "BugImage.h"

#define ISSUES_URL   "https://github.com/jreinaleon/ede/issues/new"
/* browsers and GitHub accept longer URLs, but this keeps every browser happy */
#define MAX_URL_LEN  6000

EDELIB_NS_USING(alert)
EDELIB_NS_USING(message)
EDELIB_NS_USING(run_async)
EDELIB_NS_USING(window_center_on_screen)

static Fl_Input       *title_input;
static Fl_Text_Buffer *text_buf;

static bool empty_entry(const char *s) {
	return !s || s[strspn(s, " \t\r\n")] == '\0';
}

/* percent-encoding for a URL query value (RFC 3986 unreserved characters are kept) */
static std::string url_encode(const std::string &s) {
	std::string ret;
	ret.reserve(s.size() * 3);

	for(unsigned char c : s) {
		if((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
		   c == '-' || c == '_' || c == '.' || c == '~')
		{
			ret += (char)c;
		} else {
			char hex[4];
			snprintf(hex, sizeof(hex), "%%%02X", c);
			ret += hex;
		}
	}
	return ret;
}

static std::string session_info(void) {
	const char *desktop = getenv("XDG_CURRENT_DESKTOP");
	const char *wayland = getenv("WAYLAND_DISPLAY");

	std::string ret = "\n\n---\nEDE " EDE_SERIES;
	ret += ", session: ";
	ret += desktop ? desktop : "unknown";
	ret += wayland ? " (Wayland)" : "";
	ret += "\nReported with ede-bug-report.\n";
	return ret;
}

static void close_cb(Fl_Widget *, void *w) {
	((Fl_Window*)w)->hide();
}

static void open_cb(Fl_Widget *, void *w) {
	if(empty_entry(title_input->value())) {
		alert(_("Report title is missing"));
		return;
	}

	edelib::MallocPtr<char> txt(text_buf->text());
	std::string body = txt ? txt.get() : "";

	if(empty_entry(body.c_str())) {
		alert(_("Detailed problem description is missing"));
		return;
	}

	body += session_info();

	std::string url = ISSUES_URL "?title=" + url_encode(title_input->value());
	std::string full = url + "&body=" + url_encode(body);

	bool too_long = full.size() > MAX_URL_LEN;
	if(too_long) {
		/* too long for a link: the whole text goes to the clipboard */
		Fl::copy(body.c_str(), (int)body.size(), 1);
		std::string note = _("The report is too long for a link and was copied to the clipboard: "
		                     "paste it here, replacing this line.");
		full = url + "&body=" + url_encode(note);
	}

	if(run_async("xdg-open '%s'", full.c_str()) != 0) {
		alert(_("Unable to open the browser (xdg-open)."));
		return;
	}

	/* the browser opens meanwhile; the clipboard must outlive this window, so wait here */
	if(too_long)
		message(_("The report is long, so it was copied to the clipboard.\n\n"
		          "Paste it in the issue that opens in the browser, then close this message."));

	close_cb(0, w);
}

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-bug-report");

	/* in case if debugger output was given */
	const char *gdb_output = NULL;
	if(argc == 3 && (strcmp(argv[1], "--gdb-dump") == 0 || strcmp(argv[1], "-g") == 0))
		gdb_output = argv[2];

	edelib::Window *win = new edelib::Window(480, 345, _("EDE Bug Reporting Tool"));
	win->begin();
		Fl_Box *image_box = new Fl_Box(10, 10, 60, 59);
		image_box->image(image_bug);

		Fl_Box *title_box = new Fl_Box(80, 10, 390, 30, _("EDE Bug Reporting Tool"));
		title_box->labelfont(FL_BOLD);
		title_box->labelsize(14);
		title_box->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);

		Fl_Box *description_box = new Fl_Box(80, 45, 390, 75, _("To help us to improve EDE, please describe the "
			"problem with as much detail as possible. The report opens as a new issue of the EDE "
			"project on GitHub, where you can review it and send it with your account."));
		description_box->align(FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_WRAP | FL_ALIGN_INSIDE);

		title_input = new Fl_Input(10, 145, 460, 25, _("Short and descriptive title:"));
		title_input->align(FL_ALIGN_TOP_LEFT);

		Fl_Text_Editor *te = new Fl_Text_Editor(10, 195, 460, 105, _("Detailed description of the problem:"));
		te->align(FL_ALIGN_TOP_LEFT);
		te->wrap_mode(Fl_Text_Display::WRAP_AT_COLUMN, 80);

		text_buf = new Fl_Text_Buffer();
		te->buffer(text_buf);

		if(gdb_output) {
			if(text_buf->appendfile(gdb_output) == 0) {
				text_buf->insert(0, "\nCollected data:\n");
				text_buf->insert(0, _("(please write additional comments here, removing this line)\n\n"));
			} else {
				E_WARNING(_("%s: Unable to read '%s' as debugger output. Continuing...\n"), E_STRLOC, gdb_output);
			}
		}

		Fl_Button *open = new Fl_Button(250, 310, 120, 25, _("&Open in browser"));
		open->callback(open_cb, win);

		Fl_Button *close = new Fl_Button(380, 310, 90, 25, _("&Close"));
		close->callback(close_cb, win);

		Fl_Group::current()->resizable(te);
	win->end();

	window_center_on_screen(win);
	/* not show(argc, argv): FLTK would take -g for its -geometry option */
	win->show();
	return Fl::run();
}
