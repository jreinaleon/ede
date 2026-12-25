// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * The calendar popup of the clock: today's date, a month view that can be walked through and
 * the buttons to the calendar program and to the date and time settings. Every text is the
 * label of a widget, so screen readers find it.
 */

#ifndef EDE_CLOCK_CALENDARPOPUP_H
#define EDE_CLOCK_CALENDARPOPUP_H

#include <edelib/Rounded.h>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Double_Window.H>

#include <chrono>

#include "MonthGrid.h"

class CalendarPopup : public Fl_Double_Window, public edelib::RoundedPopup {
private:
	Fl_Box    *date_box;
	Fl_Button *month_button;
	Fl_Box    *weekday_boxes[7];
	Fl_Box    *day_boxes[month_grid::CELLS];
	Fl_Button *calendar_button; /* NULL when the calendar program is not installed */

	int first_weekday; /* 0 = Sunday */
	std::chrono::year_month     month;
	std::chrono::year_month_day today;

	void update(void);
public:
	bool reopen_blocked;
	Fl_Widget *owner; /* the applet */

	CalendarPopup(Fl_Widget *applet);
	~CalendarPopup();

	/* reads today's date and shows its month */
	void show_today(void);
	/* the date changed while the popup was open */
	void refresh_today(void);
	void change_month(int delta);
	/* the keys of the month view; 1 when used */
	int key(void);

	void hide(void);
	int handle(int e);
};

#endif
