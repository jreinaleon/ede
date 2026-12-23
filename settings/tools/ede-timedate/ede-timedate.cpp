// SPDX-FileCopyrightText: 2000-2006 EDE Authors
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 *
 * Application for setting system date, time and local timezone
 * Part of Equinox Desktop Environment (EDE).
 * Copyright (c) 2000-2006 EDE Authors.
 *
 * This program is licenced under terms of the
 * GNU General Public Licence version 2 or newer.
 * See COPYING for details.
 */

#ifdef HAVE_CONFIG_H
#include <edelib/Handle.h>
#include <edelib/Nls.h>
#include <algorithm>
#include <string>
#include <vector>
#include <config.h>
#endif

#include "ede-timedate.h"

#include <sys/stat.h>
#include <unistd.h>
#include <stdlib.h>
#include <time.h>
#include <FL/Fl_Pixmap.H>
#include <FL/Fl_Shared_Image.H>
#include <FL/Fl_Repeat_Button.H>
#define FL_PATH_MAX 1024

#include <edelib/MessageBox.h>
#include <edelib/Run.h>
#include <edelib/StrUtil.h>
#include <edelib/ClockFormat.h>
#include <edelib/Db.h>
#include <edelib/ForeignCallback.h>
#include <edelib/IconTheme.h>
#include <edelib/Debug.h>
#include <edelib/Window.h>
#include <edelib/Ede.h>
# include <memory>
# include <string>
# include <chrono>
# include <functional>
# include <sdbus-c++/sdbus-c++.h>
#include <string.h>


#include "icons/world2.xpm"

static edelib::Window *timedateWindow = (edelib::Window*)0;
EDE_Calendar *calendar=(EDE_Calendar *)0;
Fl_Time_Input *timeBox=(Fl_Time_Input*)0;
Fl_Choice *timeFormat=(Fl_Choice *)0;
Fl_Menu_Item menu_timeFormat[] = {
 {N_("12 hour")},
 {N_("24 hour")},
 {0}
};

static Fl_Pixmap image_world((const char**)world2_xpm);

Fl_Choice* timeZonesList=(Fl_Choice *)0;
Fl_Button* applyButton;
Fl_Clock_Output* clk;

// Status variables
bool time_changed, format_changed, tz_changed, date_changed;

const char* zonetab_dir = 0;





// --------------------------------------------
//  Timezone funcs
// --------------------------------------------



// Return string describing current timezone

const char* get_current_timezone() {
	static char current_tz[100] = "";
	char tmp[100];

	ssize_t len = readlink("/etc/localtime", tmp, sizeof(tmp)-1);
	if(len > 0) {
		tmp[len] = '\0'; /* readlink does not terminate the string */
		const char *marker = strstr(tmp, "/zoneinfo/");
		const char *tz = marker ? marker + strlen("/zoneinfo/") : "";
		strncpy(current_tz, tz, 99);
		current_tz[99]='\0';
//		timeZonesList->value(tz);
//		timeZonesList->text(tz);
	} else {
		// some distros just copy the file instead of symlinking
		// But /etc/sysconfig/clock should contain ZONE=Continent/City
		edelib::FileHandle f(fopen("/etc/sysconfig/clock", "re"));
		if(f) {
			while (fgets(tmp,99,f.get()) != NULL) {
				// last char is newline, let's strip that:
				if (tmp[strlen(tmp)-1] == '\n')
					tmp[strlen(tmp)-1] = '\0';
				if (strstr(tmp,"ZONE=") == tmp) {
					strncpy(current_tz, tmp+5, 99);
					current_tz[99]='\0';
//					timeZonesList->value(tempstring+5);
//					timeZonesList->text(tempstring+5);
				}
			}
		} else {
//			timeZonesList->value(_("Zone information not found."));
			timeZonesList->add(_("Zone information not found."));
		}
	}
	return current_tz;
}


// Fill timeZonesList widget with time zones

void fill_timezones(const char* current) {
	struct stat s;
	const char* zonetab = NULL;

	// zone.tab is read directly: no shell and no temporary files in /tmp
	if(stat("/usr/share/zoneinfo/zone.tab", &s) == 0) {
		zonetab = "/usr/share/zoneinfo/zone.tab";
		zonetab_dir = "/usr/share/zoneinfo/";
	} else if(stat("/usr/local/share/zoneinfo/zone.tab", &s) == 0) {
		zonetab = "/usr/local/share/zoneinfo/zone.tab";
		zonetab_dir = "/usr/local/share/zoneinfo/";
	} else {
		timeZonesList->add(_("Zone information not found."));
		return;
	}

	edelib::FileHandle f(fopen(zonetab, "re"));
	if(!f) {
		timeZonesList->add(_("Zone information not found."));
		return;
	}

	// format: country code, coordinates, zone and comment, separated by tabs
	std::vector<std::string> zones;
	char line[512];
	while(fgets(line, sizeof(line), f.get()) != NULL) {
		if(line[0] == '#')
			continue;
		char* col = strchr(line, '\t');
		if(col)
			col = strchr(col + 1, '\t');
		if(!col)
			continue;
		col++;
		char* end = strpbrk(col, "\t\r\n");
		if(end)
			*end = '\0';
		if(*col)
			zones.push_back(col);
	}
	std::sort(zones.begin(), zones.end());

	timeZonesList->clear();
	for(size_t i = 0; i < zones.size(); i++)
		timeZonesList->add(zones[i].c_str());
	timeZonesList->value(timeZonesList->find_item(current));
}


// Change time zone

/* the selected zone ("Europe/Madrid"), validated, or NULL */
static const char* selected_timezone() {
	static char zone[FL_PATH_MAX] = "";

	if(timeZonesList->item_pathname(zone, sizeof(zone)-1) != 0)
		return NULL;

	for (const char* p = zone; *p; p++) {
		char c = *p;
		if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '/' || c == '_' || c == '-' || c == '+'))
			return NULL;
	}
	return zone[0] ? zone : NULL;
}




// --------------------------------------------
//  Time format
// --------------------------------------------


/*
 * The format is the key clock.format of the EDE database (edelib/ClockFormat.h); without the
 * user's own value the locale decides. Index in the menu: 0 = 12 hours, 1 = 24 hours.
 */
static int get_format() {
	edelib::Db db;
	db.open_default(); /* a closed database reads as "no value": the locale decides */
	return edelib::clock_24_hours(db) ? 1 : 0;
}

/* save the format and tell the running clocks (the panel's) to read it again */
static bool apply_format(int format) {
	edelib::Db db;
	if (!db.open_default(true) || !db.set(EDELIB_CLOCK_FORMAT_KEY, format == 1 ? "24" : "12")) {
		edelib::alert(_("Unable to save the time format: %s"), db.error().c_str());
		return false;
	}
	edelib::foreign_callback_call(EDELIB_CLOCK_FORMAT_CHANGED);
	timeBox->format_24h(format == 1);
	format_changed = false;
	return true;
}


// --------------------------------------------
//  Apply
// --------------------------------------------


/*
 * Date, time and time zone are changed through systemd-timedated (org.freedesktop.timedate1 on
 * the system bus), which asks polkit for permission; nothing runs as root here. The old code
 * built "rm /etc/localtime; ln -s ..." and "date ..." shell commands and was never finished.
 */
#define TIMEDATE_SERVICE   "org.freedesktop.timedate1"
#define TIMEDATE_PATH      "/org/freedesktop/timedate1"
#define TIMEDATE_INTERFACE "org.freedesktop.timedate1"

/* calls a timedate1 method; "args" appends its arguments to the message */
typedef std::function<void(sdbus::MethodCall &)> TimedateArgs;

static bool timedate_call(const char *method, const char *what, const TimedateArgs &args) {
	std::unique_ptr<sdbus::IProxy> timedated;
	try {
		timedated = sdbus::createProxy(sdbus::createSystemBusConnection(), sdbus::ServiceName{TIMEDATE_SERVICE},
									   sdbus::ObjectPath{TIMEDATE_PATH}, sdbus::dont_run_event_loop_thread);
	} catch (const sdbus::Error &) {
		edelib::alert(_("Unable to connect to the system D-Bus, so the %s cannot be changed."), what);
		return false;
	}

	try {
		auto call = timedated->createMethodCall(sdbus::InterfaceName{TIMEDATE_INTERFACE}, sdbus::MethodName{method});
		args(call);
		/* long timeout: polkit may ask for a password */
		timedated->callMethod(call, std::chrono::seconds(60));
	} catch (const sdbus::Error &e) {
		edelib::alert(_("Unable to change the %s: %s"), what,
					  e.getMessage().empty() ? _("systemd-timedated did not answer") : e.getMessage().c_str());
		return false;
	}
	return true;
}

static bool apply_timezone() {
	const char *zone = selected_timezone();
	if (!zone) {
		edelib::alert(_("Invalid time zone name."));
		return false;
	}

	if (!timedate_call("SetTimezone", _("time zone"), [zone](auto &m) { m << std::string(zone) << true; }))
		return false;

	/* use the new zone from now on in this program too (e.g. for the time set below) */
	static char val[FL_PATH_MAX + 8]; /* putenv keeps the pointer, not a copy */
	snprintf(val, sizeof(val), "TZ=:%s", zone);
	putenv(val);
	tzset();

	tz_changed = false;
	return true;
}

static bool apply_date_time() {
	Date date = calendar->active_date();

	struct tm t;
	memset(&t, 0, sizeof(t));
	t.tm_year  = date.year() - 1900;
	t.tm_mon   = date.month() - 1;
	t.tm_mday  = date.day();
	t.tm_hour  = timeBox->hour();
	t.tm_min   = timeBox->minute();
	t.tm_sec   = timeBox->second();
	t.tm_isdst = -1;

	time_t when = mktime(&t);
	if (when == (time_t)-1) {
		edelib::alert(_("Invalid date or time."));
		return false;
	}

	/* microseconds since the epoch, absolute (not relative), interactive authorization;
	   timedated refuses this while network time synchronization is on */
	if (!timedate_call("SetTime", _("date and time"),
					   [when](auto &m) { m << (int64_t)when * 1000000 << false << true; }))
		return false;

	time_changed = false;
	date_changed = false;
	return true;
}

// Apply all changes

void apply_all() {
	bool ok = true;

	if (format_changed && !apply_format(timeFormat->value())) ok = false; // a user setting, no system change

	/* the zone first, so the date and time are read in the new zone */
	if (tz_changed && !apply_timezone()) ok = false;
	if (ok && (time_changed || date_changed) && !apply_date_time()) ok = false;

	if (ok && !time_changed && !format_changed && !tz_changed && !date_changed)
		applyButton->deactivate();
}




// --------------------------------------------
//  Synchronize
// --------------------------------------------

/*
 * Turn on network time synchronization (systemd-timesyncd) through timedated; the servers come
 * from the timesyncd configuration
 */
static void synchronize(void) {
	if (timedate_call("SetNTP", _("network time synchronization"), [](auto &m) { m << true << true; }))
		edelib::message(_("Network time synchronization is on. The system clock will be kept in step "
						  "with the servers configured for systemd-timesyncd."));
}






// --------------------------------------------
//  Callbacks
// --------------------------------------------



static void cb_Apply(Fl_Button*, void*) {
	apply_all();
}

static void cb_Close(Fl_Button*, void*) {
	if (time_changed || format_changed || tz_changed || date_changed) {
		edelib::MessageBox mb;
		mb.set_theme_icon(MSGBOX_ICON_WARNING); // specified in edelib/MessageBox.h
		mb.set_text(_("You have unsaved changes in this window!\nDo you want to close it anyway?"));
		mb.add_button(_("Go &back"));
		mb.add_button(_("&Discard changes"));
		mb.set_modal();
		if (mb.run() != 1) return;
	}
	exit(0);
}

static void cb_timeChanged(Fl_Widget*, void*) {
	clk->value(timeBox->hour(),timeBox->minute(),timeBox->second());
	if (time_changed) return;
	time_changed=true;
	applyButton->activate();
}

static void cb_timeFormatChanged(Fl_Widget*, void*) {
	timeBox->format_24h(timeFormat->value() == 1); // shown at once, saved with Apply
	if (format_changed) return;
	format_changed=true;
	applyButton->activate();
}

static void cb_tzChanged(Fl_Widget*, void*) {
	if (tz_changed) return;
	tz_changed=true;
	applyButton->activate();
}

static void cb_dateChanged(Fl_Widget*, void*) {
	if (date_changed) return;
	date_changed=true;
	applyButton->activate();
}

static void cb_sync(Fl_Widget*, void*) {
	synchronize();
}

static void cb_hour(Fl_Widget*, void*) {
	int k = timeBox->hour()-1;
	if (k==-1) k=23;
	timeBox->hour(k);
	timeBox->do_callback();
}
static void cb_hour1(Fl_Widget*, void*) {
	int k = timeBox->hour()+1;
	if (k==24) k=0;
	timeBox->hour(k);
	timeBox->do_callback();
}
static void cb_minute(Fl_Widget*, void*) {
	int l = timeBox->minute()-1;
	if (l==-1) { 
		l = 59;
		int k = timeBox->hour()-1;
		if (k==-1) k=23;
		timeBox->hour(k);
	}
	timeBox->minute(l);
	timeBox->do_callback();
}
static void cb_minute1(Fl_Widget*, void*) {
	int l = timeBox->minute()+1;
	if (l==60) {
		l = 0;
		int k = timeBox->hour()+1;
		if (k==24) k=0;
		timeBox->hour(k);
	}
	timeBox->minute(l);
	timeBox->do_callback();
}


static void tick(void *v) {
	if (time_changed) {
		/*
		 * advance the time the user set by one second; value() is that time as seconds of the day,
		 * which value(ulong) would read as a date in 1970 in the local zone (the old code
		 * subtracted 3600, right only for UTC+1)
		 */
		int sec = (clk->hour() * 3600 + clk->minute() * 60 + clk->second() + 1) % 86400;
		clk->value(sec / 3600, (sec / 60) % 60, sec % 60);
	} else {
		clk->value(time(0));
		if (timeBox) timeBox->epoch(time(0));
	}
	Fl::add_timeout(1.0, tick, v);
}


// --------------------------------------------
// Main window design
// --------------------------------------------


int main(int argc, char **argv) {
	EDE_APPLICATION("ede-timedate");

	time_changed = format_changed = tz_changed = date_changed = false;

  { timedateWindow = new edelib::Window(415, 320, _("Time and date"));
    { Fl_Tabs* o = new Fl_Tabs(5, 5, 405, 270);
      { Fl_Group* o = new Fl_Group(5, 30, 405, 245, _("&Time/date"));
        { calendar = new EDE_Calendar(10, 35, 220, 202);
          calendar->box(FL_DOWN_BOX);
          calendar->color(FL_BACKGROUND2_COLOR);
          calendar->callback(cb_dateChanged);
        } // EDE_Calendar* calendar
        { clk = new Fl_Clock_Output(235, 35, 170, 177);
          clk->box(FL_DOWN_BOX);
          clk->color(FL_BACKGROUND2_COLOR);
          tick(clk);
        } // Fl_Clock* o
        { Fl_Repeat_Button* o = new Fl_Repeat_Button(235, 212, 17, 23);
          o->callback(cb_hour);
          o->label("@-1<<");
          o->labelcolor(fl_darker(FL_BACKGROUND_COLOR));
          o->selection_color(fl_lighter(FL_BACKGROUND_COLOR));
        } // TimeBox* timeBox
        { Fl_Repeat_Button* o = new Fl_Repeat_Button(252, 212, 17, 23);
          o->callback(cb_minute);
          o->label("@-1<");
          o->labelcolor(fl_darker(FL_BACKGROUND_COLOR));
          o->selection_color(fl_lighter(FL_BACKGROUND_COLOR));
        } // TimeBox* timeBox
        /* wide enough for "12:59:59 p. m." */
        { timeBox = new Fl_Time_Input(269, 212, 102, 23);
          timeBox->box(FL_DOWN_BOX);
          timeBox->callback(cb_timeChanged);
          timeBox->when(FL_WHEN_CHANGED);
          timeBox->epoch(time(0));
        } // TimeBox* timeBox
        { Fl_Repeat_Button* o = new Fl_Repeat_Button(371, 212, 17, 23);
          o->callback(cb_minute1);
          o->label("@-1>");
          o->labelcolor(fl_darker(FL_BACKGROUND_COLOR));
          o->selection_color(fl_lighter(FL_BACKGROUND_COLOR));
        } // TimeBox* timeBox
        { Fl_Repeat_Button* o = new Fl_Repeat_Button(388, 212, 17, 23);
          o->callback(cb_hour1);
          o->label("@-1>>");
          o->labelcolor(fl_darker(FL_BACKGROUND_COLOR));
          o->selection_color(fl_lighter(FL_BACKGROUND_COLOR));
        } // TimeBox* timeBox
        { timeFormat = new Fl_Choice(305, 240, 100, 25, _("Time format:"));
          timeFormat->down_box(FL_BORDER_BOX);
          ede_translate_menu(menu_timeFormat);
          timeFormat->menu(menu_timeFormat);
          timeFormat->callback(cb_timeFormatChanged);
          timeFormat->value(get_format());
          timeBox->format_24h(timeFormat->value() == 1);
        } // Fl_Choice* timeFormat
        o->end();
      } // Fl_Group* o
      { Fl_Group* o = new Fl_Group(5, 30, 405, 245, _("Time &zones"));
        o->hide();
        { Fl_Group* o = new Fl_Group(15, 40, 385, 190);
          o->box(FL_DOWN_BOX);
          o->color(FL_FOREGROUND_COLOR);
          { Fl_Box* o = new Fl_Box(25, 55, 350, 160);
            o->box(FL_FLAT_BOX);
            o->color(FL_FOREGROUND_COLOR);
            o->image(image_world);
          } // Fl_Box* o
          o->end();
        } // Fl_Group* o
        { timeZonesList = new Fl_Choice(120, 235, 280, 25, _("Time zone:"));
          timeZonesList->down_box(FL_BORDER_BOX);
          timeZonesList->callback(cb_tzChanged);
          fill_timezones(get_current_timezone());
        } // Fl_Choice* timeZonesList
        o->end();
      } // Fl_Group* o
      { Fl_Group* o = new Fl_Group(5, 30, 405, 245, _("&Synchronize"));
        o->hide();
        { Fl_Box* o = new Fl_Box(15, 55, 385, 50, _("Keep the system clock in step with time servers on the Internet (systemd-timesyncd):"));
          o->align(FL_ALIGN_INSIDE|FL_ALIGN_LEFT|FL_ALIGN_WRAP);
          o->box(FL_NO_BOX);
        } // Fl_Box* o
        { Fl_Button* o = new Fl_Button(15, 115, 120, 25, _("Synchronize"));
          o->callback(cb_sync);
        }
      } // Fl_Group* o
      o->end();
    } // Fl_Tabs* o
    { Fl_Group* o = new Fl_Group(5, 285, 405, 25);
      { applyButton = new Fl_Button(220, 285, 90, 25, _("&Apply"));
        applyButton->tooltip(_("Set system time"));
        applyButton->callback((Fl_Callback*)cb_Apply);
        applyButton->deactivate();
      } // Fl_Button* applyButton
      { Fl_Button* o = new Fl_Button(320, 285, 90, 25, _("&Close"));
        o->callback((Fl_Callback*)cb_Close);
      } // Fl_Button* o
      o->end();
    } // Fl_Group* o
    timedateWindow->end();
  } // Fl_Double_Window* timedateWindow
  calendar->take_focus();
  timedateWindow->show(argc, argv);
  return Fl::run();
}
