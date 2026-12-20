// SPDX-FileCopyrightText: 2000-2007 EDE Authors
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 *
 * Application for setting system date, time and local timezone
 * Part of Equinox Desktop Environment (EDE).
 * Copyright (c) 2000-2007 EDE Authors.
 *
 * This program is licenced under terms of the
 * GNU General Public Licence version 2 or newer.
 * See COPYING for details.
 */


#ifndef _FL_TIME_INPUT_H_
#define _FL_TIME_INPUT_H_



#include <FL/Fl_Input.H>
#include <langinfo.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include <string>


/*
 * Time of day as text: "hh:mm:ss" with 24 hours, "hh:mm:ss a.m." with 12 (the a.m. and p.m. of
 * the current LC_TIME). hour() always counts 0-23; only the text changes with the format.
 */
class Fl_Time_Input : public Fl_Input {
	int h,m,s;
	bool h24_;

	static const char *am_text(void) { const char *t = nl_langinfo(AM_STR); return (t && *t) ? t : "AM"; }
	static const char *pm_text(void) { const char *t = nl_langinfo(PM_STR); return (t && *t) ? t : "PM"; }

	// Parse time into variables h,m,s (h in 0-23)
	// Return true if time is valid, else returns false
	bool parse_time(const char* time) {
		if (!time) return false;
		int hh=0, mm=0, ss=0;
		const char* p = time;
		for (int field = 0; field < 3; field++) {
			int v = 0, digits = 0;
			while (*p >= '0' && *p <= '9' && digits < 3) { v = v*10 + (*p++ - '0'); digits++; }
			if (digits == 0) return false;
			if (field == 0) hh = v; else if (field == 1) mm = v; else ss = v;
			if (field < 2) { if (*p != ':') return false; p++; }
		}
		if (mm>59 || ss>59) return false;

		if (h24_) {
			if (*p != '\0' || hh>23) return false;
		} else {
			while (*p == ' ') p++;
			bool pm;
			if (strcmp(p, am_text()) == 0) pm = false;
			else if (strcmp(p, pm_text()) == 0) pm = true;
			else return false;
			if (hh<1 || hh>12) return false;
			hh = (hh % 12) + (pm ? 12 : 0);
		}
		h=hh; m=mm; s=ss;
		return true;
	}

	// text of the time h:m:s in the current format
	std::string text(int hh, int mm, int ss) const {
		char tmp[64];
		if (h24_)
			snprintf(tmp, sizeof(tmp), "%02d:%02d:%02d", hh, mm, ss);
		else
			snprintf(tmp, sizeof(tmp), "%02d:%02d:%02d %s", (hh % 12) ? (hh % 12) : 12, mm, ss,
					 hh < 12 ? am_text() : pm_text());
		return tmp;
	}

	void show_time(int hh, int mm, int ss) {
		int p = insert_position(), mk = mark();
		Fl_Input::value(text(hh, mm, ss).c_str());
		insert_position(p,mk);
		h=hh; m=mm; s=ss;
	}

public:
	Fl_Time_Input(int x, int y, int w, int h, const char *l = 0) : Fl_Input(x,y,w,h,l), h24_(true) {
		this->h = m = s = 0;
		show_time(0, 0, 0);
	}

	/* 24 hours (true) or 12 with a.m. and p.m.; the time shown stays the same */
	void format_24h(bool on) {
		if (on == h24_) return;
		int hh = hour(), mm = minute(), ss = second();
		h24_ = on;
		show_time(hh, mm, ss);
	}
	bool format_24h(void) const { return h24_; }

	void value(const char* l) {
		if (parse_time(l)) show_time(h, m, s);
		else show_time(0, 0, 0);
	}
	const char* value() { return Fl_Input::value(); }

	int handle(int e) {
		char* oldvalue = strdup(Fl_Input::value());
		int ret = Fl_Input::handle(e);
		if (!parse_time(Fl_Input::value())) Fl_Input::value(oldvalue);
		free(oldvalue);
		return ret;
	}

	int hour() { parse_time(value()); return h; }
	int minute() { parse_time(value()); return m; }
	int second() { parse_time(value()); return s;  }

	void hour(int val)   { parse_time(value()); show_time(val, m, s); }
	void minute(int val) { parse_time(value()); show_time(h, val, s); }
	void second(int val) { parse_time(value()); show_time(h, m, val); }

	void epoch(time_t val) {
		struct tm t;
		if (!localtime_r(&val, &t)) return;
		show_time(t.tm_hour, t.tm_min, t.tm_sec);
	}
	time_t epoch() {
		time_t ep = time(0);
		struct tm t;
		if (!localtime_r(&ep, &t)) return ep;
		t.tm_hour = hour();
		t.tm_min = minute();
		t.tm_sec = second();
		return mktime(&t);
	}
};


#endif
