// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Applet.h"
#include "AppletHover.h"
#include "CalendarPopup.h"

#include <memory>
#include <FL/Fl_Box.H>
#include <FL/Fl_Group.H>
#include <FL/Fl.H>
#include <FL/fl_draw.H>
#include <time.h>

#include <edelib/ClockFormat.h>
#include <edelib/Db.h>
#include <edelib/Debug.h>
#include <edelib/ForeignCallback.h>

EDELIB_NS_USING(foreign_callback_add)
EDELIB_NS_USING(foreign_callback_remove)

static void clock_refresh(void *o);

class Clock : public Fl_Box {
private:
	int  hour;
	bool h24;
	bool width_dirty; /* the format changed: measure the width again */
	char buf[64], tbuf[128];

	time_t     curr_time;
	struct tm *curr_tm;

	std::unique_ptr<CalendarPopup> popup;

	void toggle_popup(void);
public:
	Clock() : Fl_Box(450, 0, 80, 25, NULL), hour(-1), h24(true), width_dirty(true) {
		box(FL_FLAT_BOX);
		read_format();
		foreign_callback_add(window(), EDELIB_CLOCK_FORMAT_CHANGED, format_changed_cb, this);
	}

	~Clock() {
		Fl::remove_timeout(clock_refresh, this);
		foreign_callback_remove(format_changed_cb);
	}

	int handle(int e);
	void draw(void) {
		Fl_Box::draw();
		if(Fl::focus() == this) draw_focus();
	}
	void update_time(void);

	/* 12 or 24 hours from the database (ede-timedate), else from the locale */
	void read_format(void) {
		edelib::Db db;
		db.open_default(); /* closed: the locale decides */
		h24 = edelib::clock_24_hours(db);
		width_dirty = true;
	}

	void fit_width(void);

	/* ede-timedate saved another format */
	static void format_changed_cb(Fl_Window *, void *o) {
		Clock *c = (Clock *)o;
		c->read_format();
		c->update_time();
	}
};

static void clock_refresh(void *o) {
	Clock *c = (Clock *)o;
	c->update_time();
	Fl::repeat_timeout(1.0, clock_refresh, o);
}

void Clock::update_time(void) {
	curr_time = time(NULL);
	curr_tm = localtime(&curr_time);
	if(!curr_tm)
		return;

	if(width_dirty)
		fit_width();

	if(strftime(buf, sizeof(buf), edelib::clock_time_format(h24, true), curr_tm) == 0)
		buf[0] = '\0';
	label(buf);
	redraw();

	if(popup && popup->shown())
		popup->refresh_today();

	/* update tooltip if needed */
	if(curr_tm->tm_hour != hour) {
		hour = curr_tm->tm_hour;
		strftime(tbuf, sizeof(tbuf), "%A, %d %B %Y", curr_tm);
		tooltip(tbuf);
	}
}

/*
 * Wide enough for the longest time of the format ("22:58:58", "12:58:58 p. m."), so the width
 * does not follow every second; the panel lays the applets out again when it changes
 */
void Clock::fit_width(void) {
	struct tm sample = {};
	sample.tm_hour = h24 ? 22 : 12;
	sample.tm_min = sample.tm_sec = 58;

	char text[64];
	if(strftime(text, sizeof(text), edelib::clock_time_format(h24, true), &sample) == 0)
		return;

	fl_font(labelfont(), labelsize());
	int tw = 0, th = 0;
	fl_measure(text, tw, th, 0);

	int nw = tw + 12; /* a margin on each side */
	if(nw < 80) nw = 80;
	width_dirty = false;
	if(nw == w()) return;

	size(nw, h());
	EDE_PANEL_APPLET_RELAYOUT(this);
}

void Clock::toggle_popup(void) {
	if(!popup) {
		Fl_Group *cur = Fl_Group::current();
		Fl_Group::current(NULL);
		popup = std::make_unique<CalendarPopup>(this);
		Fl_Group::current(cur);
	}

	if(popup->shown()) {
		popup->hide();
		return;
	}

	if(popup->reopen_blocked)
		return;

	/*
	 * Position relative to the panel window: above the applet and inside its right edge. The
	 * compositor moves the popup into the screen (below the applet when the panel is at the top).
	 */
	int px = x() + w() / 2 - popup->w() / 2;
	if(px + popup->w() > window()->w()) px = window()->w() - popup->w();
	if(px < 0) px = 0;

	popup->position(px, applet_popup_y(this, popup->h()));
	popup->show_today();
	popup->show();
}

int Clock::handle(int e) {
	/* the applet stays shaded while its popup is open */
	if(e == FL_LEAVE && popup && popup->shown())
		return 1;
	if(applet_hover_handle(this, e))
		return 1;

	switch(e) {
		case FL_SHOW: {
			int ret = Fl_Box::handle(e);
			Fl::add_timeout(0, clock_refresh, this);
			return ret;
		}

		case FL_PUSH:
			return 1;

		case FL_RELEASE:
			if(Fl::event_button() == FL_LEFT_MOUSE)
				toggle_popup();
			return 1;

		/* reachable with Tab, as any button */
		case FL_FOCUS:
		case FL_UNFOCUS:
			if(!Fl::visible_focus()) break;
			redraw();
			return 1;
		case FL_KEYBOARD:
			/* the panel keeps the keyboard while the popup is open: its keys come here */
			if(popup && popup->shown() && popup->key())
				return 1;
			if(Fl::event_key() == ' ' || Fl::event_key() == FL_Enter || Fl::event_key() == FL_KP_Enter) {
				toggle_popup();
				return 1;
			}
			break;

		case FL_HIDE:
			Fl::remove_timeout(clock_refresh, this);
			/* fallthrough */
	}

	return Fl_Box::handle(e);
}

EDE_PANEL_APPLET_EXPORT (
 Clock, 
 EDE_PANEL_APPLET_OPTION_ALIGN_RIGHT | EDE_PANEL_APPLET_OPTION_KEEP,
 "Clock applet",
 "0.1",
 "empty",
 "Sanel Zukan"
)
