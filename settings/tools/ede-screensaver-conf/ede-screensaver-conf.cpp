// SPDX-FileCopyrightText: 2009 Sanel Zukan <karijes@equinox-project.org>
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 *
 * ede-screensaver-conf, a tool to configure screen locking and blanking when idle
 * Part of Equinox Desktop Environment (EDE).
 * Copyright (c) 2009 Sanel Zukan <karijes@equinox-project.org>
 *
 * This program is licensed under the terms of the 
 * GNU General Public License version 2 or later.
 * See COPYING for the details.
 */

#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <FL/Fl.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Spinner.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Slider.H>

#include <edelib/Backlight.h>
#include <edelib/MessageBox.h>
#include <edelib/WindowUtils.h>
#include <edelib/Ede.h>
#include <edelib/Db.h>
#include <edelib/Run.h>

EDELIB_NS_USING(alert)
EDELIB_NS_USING(backlight_read)
EDELIB_NS_USING(backlight_set)
EDELIB_NS_USING(run_async)
EDELIB_NS_USING(window_center_on_screen)

/*
 * ede-idle (swayidle) locks and turns off the screen with the idle.* keys of
 * the database, edited here. On computers with a backlight the dialog also sets the screen
 * brightness, at once while the slider moves (Cancel puts the old level back).
 */
static Fl_Spinner      *idle_lock;
static Fl_Spinner      *idle_off;
static Fl_Check_Button *idle_sleep;
static Fl_Double_Window *idle_win;

/* brightness before the dialog changed it, -1 while untouched */
static int brightness_old = -1;
static int brightness_start;

static void brightness_cb(Fl_Widget *w, void*) {
	if(backlight_set((int)((Fl_Slider*)w)->value())) {
		brightness_old = brightness_start;
		return;
	}

	w->deactivate();
	alert(_("Unable to change the screen brightness"));
}

static void idle_close_cb(Fl_Widget*, void*) {
	if(brightness_old >= 0)
		backlight_set(brightness_old);
	idle_win->hide();
}

static void idle_ok_cb(Fl_Widget*, void*) {
	edelib::Db db;
	bool ok = db.open_default(true) &&
	          db.set("idle.lock_after", std::to_string((int)idle_lock->value())) &&
	          db.set("idle.screen_off_after", std::to_string((int)idle_off->value())) &&
	          db.set("idle.lock_before_sleep", idle_sleep->value() ? "1" : "0");

	if(!ok)
		alert(_("Unable to save the idle settings"));
	else
		run_async("ede-idle --restart");

	idle_win->hide();
}

static int idle_dialog(int argc, char **argv) {
	int lock_after = 10, off_after = 15;
	bool before_sleep = true;

	edelib::Db db;
	if(db.open_default()) {
		lock_after = (int)db.get_long("idle.lock_after", lock_after);
		off_after = (int)db.get_long("idle.screen_off_after", off_after);
		before_sleep = db.get_long("idle.lock_before_sleep", before_sleep) != 0;
	}

	/* without a backlight (desktop computers) there is no brightness row */
	const bool backlight = backlight_read(brightness_start);
	const int top = backlight ? 40 : 0;

	idle_win = new Fl_Double_Window(340, 200 + top, _("Screen lock and power saving"));
	idle_win->begin();
		if(backlight) {
			Fl_Slider *s = new Fl_Slider(135, 10, 195, 22, _("Brightness:"));
			s->type(FL_HOR_NICE_SLIDER);
			s->align(FL_ALIGN_LEFT);
			s->bounds(1, 100);
			s->step(1);
			s->value(brightness_start);
			s->callback(brightness_cb);
		}

		Fl_Group *g = new Fl_Group(10, 25 + top, 320, 130, _("When the computer is idle"));
		g->box(FL_ENGRAVED_BOX);
		g->align(FL_ALIGN_TOP_LEFT);
		g->begin();
			idle_lock = new Fl_Spinner(260, 40 + top, 60, 25, _("Lock the screen after (minutes):"));
			idle_lock->tooltip(_("0 never locks"));
			idle_lock->range(0, 240);
			idle_lock->value(lock_after);

			idle_off = new Fl_Spinner(260, 75 + top, 60, 25, _("Turn the screen off after (minutes):"));
			idle_off->tooltip(_("0 never turns it off"));
			idle_off->range(0, 240);
			idle_off->value(off_after);

			idle_sleep = new Fl_Check_Button(20, 115 + top, 300, 25, _("Lock the screen before suspending"));
			idle_sleep->down_box(FL_DOWN_BOX);
			idle_sleep->value(before_sleep);
		g->end();

		Fl_Button *ok = new Fl_Button(145, 165 + top, 90, 25, _("&OK"));
		ok->callback(idle_ok_cb);
		Fl_Button *cancel = new Fl_Button(240, 165 + top, 90, 25, _("&Cancel"));
		cancel->callback(idle_close_cb);
	idle_win->end();
	idle_win->callback(idle_close_cb);

	window_center_on_screen(idle_win);
	idle_win->show(argc, argv);
	return Fl::run();
}

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-screensaver-conf");
	return idle_dialog(argc, argv);
}
