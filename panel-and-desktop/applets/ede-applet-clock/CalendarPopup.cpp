// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "CalendarPopup.h"

#include <FL/Fl.H>
#include <FL/fl_utf8.h>

#include <stdio.h>
#include <string.h>
#include <time.h>

#include <edelib/Nls.h>
#include <edelib/Run.h>
#include <edelib/Util.h>
#include <edelib/Week.h>

EDELIB_NS_USING(run_async)
EDELIB_NS_USING(file_path)

namespace ch = std::chrono;

#define CELL_W  36
#define CELL_H  26
#define MARGIN  8
#define POPUP_W (7 * CELL_W + 2 * MARGIN)
#define DATE_H  30
#define ROW_H   28
#define GRID_Y  (MARGIN + DATE_H + ROW_H + CELL_H)
#define BUTTONS_Y (GRID_Y + 6 * CELL_H + 6)
#define POPUP_H (BUTTONS_Y + ROW_H + MARGIN)

#define CALENDAR_PROGRAM "ede-calendar"
#define ALARMS_PROGRAM   "ede-alarms"

/*
 * Background of the popup. It takes the pointer where no other widget is: FLTK treats a
 * tooltip-kind window under the pointer as its own tooltip and would resize the popup.
 */
class CalendarBackground : public Fl_Box {
public:
	CalendarBackground(int W, int H) : Fl_Box(FL_UP_BOX, 0, 0, W, H, 0) { }
	int handle(int e) {
		if(e == FL_ENTER || e == FL_MOVE) return 1;
		return Fl_Box::handle(e);
	}
};

/* a day of the grid: a click on one of another month shows that month */
class DayBox : public Fl_Box {
public:
	int shift; /* -1 the month before, 0 the month shown, 1 the month after */

	DayBox(int X, int Y) : Fl_Box(X, Y, CELL_W, CELL_H), shift(0) { }
	int handle(int e) {
		if(shift != 0 && (e == FL_PUSH || e == FL_RELEASE)) {
			if(e == FL_RELEASE && Fl::event_inside(this))
				((CalendarPopup*)window())->change_month(shift);
			return 1;
		}
		return Fl_Box::handle(e);
	}
};

static ch::year_month_day local_today(void) {
	time_t t = time(NULL);
	struct tm now = {};
	localtime_r(&t, &now);
	return ch::year{now.tm_year + 1900} / (now.tm_mon + 1) / now.tm_mday;
}

static struct tm to_tm(ch::sys_days day) {
	const ch::year_month_day d{day};
	struct tm t = {};
	t.tm_year = (int)d.year() - 1900;
	t.tm_mon  = (int)(unsigned)d.month() - 1;
	t.tm_mday = (int)(unsigned)d.day();
	t.tm_wday = (int)ch::weekday{day}.c_encoding();
	t.tm_yday = (int)(day - ch::sys_days{d.year() / 1 / 1}).count();
	t.tm_hour = 12;
	return t;
}

/* the first "n" characters of a UTF-8 string, never cutting one in half */
static void utf8_prefix(char *dst, size_t size, const char *src, int n) {
	size_t len = 0;
	for(int chars = 0; src[len] && chars < n; chars++) {
		int l = fl_utf8len1(src[len]);
		if(len + l >= size) break;
		len += l;
	}
	memcpy(dst, src, len);
	dst[len] = '\0';
}

/* the month names of some locales start in lower case: a title does not */
static void utf8_capitalize(char *s, size_t size) {
	if(!*s) return;
	int len = 0;
	const unsigned first = fl_utf8decode(s, s + strlen(s), &len);
	char up[8];
	const int uplen = fl_utf8encode(fl_toupper(first), up);
	if(uplen != len || (size_t)len >= size) return;
	memcpy(s, up, uplen);
}

static void previous_cb(Fl_Widget *, void *o) { ((CalendarPopup*)o)->change_month(-1); }
static void next_cb(Fl_Widget *, void *o)     { ((CalendarPopup*)o)->change_month(1); }
static void today_cb(Fl_Widget *, void *o)    { ((CalendarPopup*)o)->show_today(); }

static void calendar_cb(Fl_Widget *, void *o) {
	((CalendarPopup*)o)->hide();
	run_async(CALENDAR_PROGRAM);
}

static void alarms_cb(Fl_Widget *, void *o) {
	((CalendarPopup*)o)->hide();
	run_async(ALARMS_PROGRAM);
}

static void settings_cb(Fl_Widget *, void *o) {
	((CalendarPopup*)o)->hide();
	run_async("ede-timedate");
}

static void reopen_allowed(void *o) {
	((CalendarPopup*)o)->reopen_blocked = false;
}

CalendarPopup::CalendarPopup(Fl_Widget *applet) : Fl_Double_Window(POPUP_W, POPUP_H),
	calendar_button(NULL), first_weekday(edelib::first_weekday()), reopen_blocked(false), owner(applet) {
	box(FL_NO_BOX);
	today = local_today();
	month = today.year() / today.month();

	bool have_alarms = false;
	CalendarBackground *background = NULL;
	begin();
		background = new CalendarBackground(POPUP_W, POPUP_H);

		date_box = new Fl_Box(MARGIN, MARGIN, POPUP_W - 2 * MARGIN, DATE_H);
		date_box->labelfont(FL_HELVETICA_BOLD);

		const int row = MARGIN + DATE_H;
		Fl_Button *previous = new Fl_Button(MARGIN, row, CELL_W, ROW_H, "<");
		previous->tooltip(_("Previous month"));
		previous->callback(previous_cb, this);

		month_button = new Fl_Button(MARGIN + CELL_W, row, 5 * CELL_W, ROW_H);
		month_button->box(FL_FLAT_BOX);
		month_button->tooltip(_("Go to today"));
		month_button->callback(today_cb, this);

		Fl_Button *next = new Fl_Button(MARGIN + 6 * CELL_W, row, CELL_W, ROW_H, ">");
		next->tooltip(_("Next month"));
		next->callback(next_cb, this);

		for(int i = 0; i < 7; i++) {
			weekday_boxes[i] = new Fl_Box(MARGIN + i * CELL_W, row + ROW_H, CELL_W, CELL_H);
			weekday_boxes[i]->labelfont(FL_HELVETICA_BOLD);

			/* 4 January 1970 was a Sunday */
			struct tm t = to_tm(ch::sys_days{ch::year{1970} / 1 / 4} + ch::days{(first_weekday + i) % 7});
			char name[64] = "", cut[16];
			strftime(name, sizeof(name), "%a", &t);
			utf8_prefix(cut, sizeof(cut), name, 2);
			utf8_capitalize(cut, sizeof(cut));
			weekday_boxes[i]->copy_label(cut);
		}

		for(int i = 0; i < month_grid::CELLS; i++)
			day_boxes[i] = new DayBox(MARGIN + (i % 7) * CELL_W, GRID_Y + (i / 7) * CELL_H);

		const int bw = (POPUP_W - 2 * MARGIN - 6) / 2;
		const bool have_calendar = !file_path(CALENDAR_PROGRAM).empty();
		if(have_calendar) {
			calendar_button = new Fl_Button(MARGIN, BUTTONS_Y, bw, ROW_H, _("Calendar"));
			calendar_button->callback(calendar_cb, this);
		}

		Fl_Button *settings = new Fl_Button(have_calendar ? POPUP_W - MARGIN - bw : MARGIN, BUTTONS_Y,
											have_calendar ? bw : POPUP_W - 2 * MARGIN, ROW_H, _("Date and time"));
		settings->callback(settings_cb, this);

		have_alarms = !file_path(ALARMS_PROGRAM).empty();
		if(have_alarms) {
			Fl_Button *alarms = new Fl_Button(MARGIN, BUTTONS_Y + ROW_H + 4, POPUP_W - 2 * MARGIN, ROW_H,
											  _("Alarms and timers"));
			alarms->callback(alarms_cb, this);
		}
	end();

	/* room for the second row of buttons */
	if(have_alarms) {
		background->size(POPUP_W, POPUP_H + ROW_H + 4);
		size(POPUP_W, POPUP_H + ROW_H + 4);
	}

	clear_border();
	/*
	 * A popup (xdg_popup) of the panel, placed relative to it. FLTK treats every popup
	 * marked as a menu window as one of its own menus, so this one is a tooltip-kind popup.
	 */
	set_tooltip_window();
	set_flag(POPUP);
}

CalendarPopup::~CalendarPopup() {
	Fl::remove_timeout(reopen_allowed, this);
}

void CalendarPopup::update(void) {
	char text[128];

	struct tm t = to_tm(ch::sys_days{today});
	/* TRANSLATORS: strftime() format of the full date on top of the calendar */
	if(strftime(text, sizeof(text), _("%A, %d %B %Y"), &t) == 0) text[0] = '\0';
	utf8_capitalize(text, sizeof(text));
	date_box->copy_label(text);

	struct tm m = to_tm(ch::sys_days{month / 1});
	/* the month's name on its own, not as part of a date */
	if(strftime(text, sizeof(text), "%OB %Y", &m) == 0) text[0] = '\0';
	utf8_capitalize(text, sizeof(text));
	month_button->copy_label(text);

	const ch::sys_days first = month_grid::first_cell(month, first_weekday);
	for(int i = 0; i < month_grid::CELLS; i++) {
		const ch::year_month_day day{first + ch::days{i}};
		DayBox *b = (DayBox*)day_boxes[i];
		const ch::year_month shown = day.year() / day.month();
		b->shift = shown < month ? -1 : (shown > month ? 1 : 0);

		snprintf(text, sizeof(text), "%u", (unsigned)day.day());
		b->copy_label(text);

		const bool is_today = day == today;
		b->box(is_today ? FL_FLAT_BOX : FL_NO_BOX);
		b->color(is_today ? FL_SELECTION_COLOR : FL_BACKGROUND_COLOR);
		b->labelfont(is_today ? FL_HELVETICA_BOLD : FL_HELVETICA);
		if(is_today)
			b->labelcolor(fl_contrast(FL_FOREGROUND_COLOR, FL_SELECTION_COLOR));
		else
			b->labelcolor(b->shift ? fl_color_average(FL_FOREGROUND_COLOR, FL_BACKGROUND_COLOR, 0.45f)
								   : FL_FOREGROUND_COLOR);
	}

	redraw();
}

void CalendarPopup::show_today(void) {
	today = local_today();
	month = today.year() / today.month();
	update();
}

void CalendarPopup::refresh_today(void) {
	const ch::year_month_day now = local_today();
	if(now == today) return;
	today = now;
	update();
}

void CalendarPopup::change_month(int delta) {
	const ch::year_month next = month + ch::months{delta};
	/* the range the dates and their names are good for */
	if(next.year() < ch::year{1900} || next.year() > ch::year{9999}) return;
	month = next;
	update();
}

int CalendarPopup::key(void) {
	switch(Fl::event_key()) {
		case FL_Escape:    hide(); return 1;
		case FL_Left:
		case FL_Page_Up:   change_month(-1); return 1;
		case FL_Right:
		case FL_Page_Down: change_month(1); return 1;
		case FL_Up:        change_month(-12); return 1;
		case FL_Down:      change_month(12); return 1;
		case FL_Home:      show_today(); return 1;
	}
	return 0;
}

void CalendarPopup::hide(void) {
	/* the click outside that closed the popup may be the one on the applet: do not reopen at once */
	reopen_blocked = true;
	Fl::remove_timeout(reopen_allowed, this);
	Fl::add_timeout(0.4, reopen_allowed, this);
	Fl_Double_Window::hide();

	/* the applet keeps its shade only if the pointer is still over it */
	if(Fl::belowmouse() != owner) {
		owner->color(FL_BACKGROUND_COLOR);
		owner->redraw();
	}
}

int CalendarPopup::handle(int e) {
	/* before the buttons, which would take the arrows to move the focus */
	if((e == FL_KEYBOARD || e == FL_SHORTCUT) && key())
		return 1;

	int ret = Fl_Double_Window::handle(e);

	if(!ret && e == FL_MOUSEWHEEL && Fl::event_dy() != 0) {
		change_month(Fl::event_dy() > 0 ? 1 : -1);
		return 1;
	}
	return ret;
}
