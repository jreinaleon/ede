// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * The calendar date used by EDE_Calendar, on top of std::chrono (it replaces edelib::Date).
 * Weekdays count from Sunday = 1; the column a weekday takes in the calendar comes from
 * first_weekday(). Day and month names and the first day of the week come from the C library
 * for the current LC_TIME, so they need no translation of their own.
 */

#ifndef EDE_TIMEDATE_DATE_H
#define EDE_TIMEDATE_DATE_H

#include <chrono>
#include <string>
#include <langinfo.h>
#include <stdint.h>
#include <time.h>

class Date {
public:
	/* "now" markers for set(), as in the old class: 0 for year and day, 13 for the month */
	enum { YearNow = 0, DayNow = 0, MonthNow = 13 };

private:
	int  y_, m_, d_;
	char name_[64];

public:
	Date() : y_(0), m_(0), d_(0) { name_[0] = '\0'; }

	/* dates compare by year, then month, then day */
	bool operator==(const Date &o) const { return y_ == o.y_ && m_ == o.m_ && d_ == o.d_; }
	bool operator!=(const Date &o) const { return !(*this == o); }
	bool operator<(const Date &o) const {
		return y_ != o.y_ ? y_ < o.y_ : (m_ != o.m_ ? m_ < o.m_ : d_ < o.d_);
	}
	bool operator>(const Date &o) const { return o < *this; }

	int year(void) const  { return y_; }
	int month(void) const { return m_; }
	int day(void) const   { return d_; }

	static bool is_valid(int y, int m, int d) {
		if(m == MonthNow) return true;
		if(m < 1 || m > 12 || d < 0) return false;
		return d <= days_in_month(y, m);
	}

	static unsigned char days_in_month(int y, int m) {
		namespace ch = std::chrono;
		ch::year_month_day_last end{ch::year{y} / ch::month{(unsigned)m} / ch::last};
		return (unsigned char)(unsigned)end.day();
	}

	unsigned char days_in_month(void) const { return days_in_month(y_, m_); }

	/* the markers YearNow, MonthNow and DayNow are replaced by the local date */
	bool set(int y, int m, int d) {
		if(!is_valid(y, m, d)) return false;

		if(y == YearNow || m == MonthNow || d == DayNow) {
			time_t t = time(NULL);
			struct tm now;
			localtime_r(&t, &now);

			if(y == YearNow)   y = now.tm_year + 1900;
			if(m == MonthNow)  m = now.tm_mon + 1;
			if(d == DayNow)    d = now.tm_mday;
		}

		y_ = y;
		m_ = m;
		d_ = d;
		return true;
	}

	/* 1 = Sunday ... 7 = Saturday */
	int day_of_week(void) const {
		namespace ch = std::chrono;
		ch::sys_days days{ch::year{y_} / ch::month{(unsigned)m_} / ch::day{(unsigned)d_}};
		return (int)ch::weekday{days}.c_encoding() + 1;
	}

	/*
	 * first day of the week in the current LC_TIME, 0 = Sunday ... 6 = Saturday (Monday in es_ES,
	 * Sunday in en_US and in the C locale). glibc gives it as a day counted from a reference week
	 * (week-1stday, a Sunday or a Monday) plus first_weekday (1 = that reference day).
	 */
	static int first_weekday(void) {
#ifdef __GLIBC__
		const char *first = nl_langinfo(_NL_TIME_FIRST_WEEKDAY);
		/* the reference day is stored as a number (yyyymmdd), not as text */
		long origin = (long)(intptr_t)nl_langinfo(_NL_TIME_WEEK_1STDAY);
		if(!first || first[0] < 1 || first[0] > 7) return 0;

		int ref;
		if(origin == 19971130)      ref = 0; /* a Sunday */
		else if(origin == 19971201) ref = 1; /* a Monday */
		else return 0;

		return (ref + first[0] - 1) % 7;
#else
		return 0;
#endif
	}

	/* full names of the current locale; the pointer is valid until the next call on this date */
	const char *day_name(void) { return format("%A"); }
	const char *month_name(void) { return format("%B"); }

private:
	const char *format(const char *fmt) {
		struct tm tmv = {};
		tmv.tm_year = y_ - 1900;
		tmv.tm_mon  = m_ - 1;
		tmv.tm_mday = d_;
		tmv.tm_hour = 12;
		tmv.tm_wday = day_of_week() - 1;
		strftime(name_, sizeof(name_), fmt, &tmv);
		return name_;
	}
};

#endif
