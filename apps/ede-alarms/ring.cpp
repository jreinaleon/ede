// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// The window of an alarm or a timer that is due, with its sound

#include <edelib/Window.h>
#include <edelib/ToolBar.h>
#include <edelib/Nls.h>
#include <config.h>

#include "alarms.h"
#include "programs.h"

#include <edelib/Child.h>
#include <edelib/Util.h>
#include <edelib/WindowUtils.h>

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Double_Window.H>
#include <FL/fl_ask.H>
#include <FL/platform.H>

#include <cstdio>
#include <list>
#include <string>
#include <unistd.h>

namespace {

constexpr double POLL_TIME = 0.3;
// nobody is there: the window stays, the noise does not
constexpr double SOUND_TIME = 10 * 60;
#define SOUND_FILE "sounds/freedesktop/stereo/alarm-clock-elapsed.oga"

Fl_Double_Window *win;
Fl_Box *status_line;
edelib::Child player;
std::vector<std::string> command;
int failures;
double sounded;
bool is_timer;
unsigned item;

std::string sound_file() {
	std::list<std::string> dirs;
	edelib::system_data_dirs(dirs);
	dirs.push_back("/usr/share");
	for (const auto &dir : dirs) {
		const std::string path = dir + "/" SOUND_FILE;
		if (access(path.c_str(), R_OK) == 0) return path;
	}
	return {};
}

void silent() {
	status_line->label(_("The sound could not be played."));
	fl_beep(FL_BEEP_NOTIFICATION);
	win->redraw();
}

void play(void *) {
	if (sounded >= SOUND_TIME) {
		player.stop();
		return;
	}
	if (!player.running() && !player.start(command, {}, {}, false)) return silent();
	if (player.poll() && !player.succeeded() && ++failures >= 3) return silent();
	sounded += POLL_TIME;
	Fl::repeat_timeout(POLL_TIME, play);
}

void start_sound() {
	const std::string file = sound_file();
	for (const char *program : {"paplay", "pw-play"})
		if (!file.empty() && edelib::have_program(program)) {
			command = {program, file};
			Fl::add_timeout(0, play);
			return;
		}
	silent();
}

void close_cb(Fl_Widget *, void *) { win->hide(); }

void again_cb(Fl_Widget *, void *) {
	const bool saved = alarms::update(the_book(), [](alarms::Book &book) {
		const std::time_t now = std::time(nullptr);
		if (is_timer) {
			if (alarms::Timer *t = book.timer(item)) t->start(now);
		} else if (alarms::Alarm *a = book.alarm(item))
			alarms::snooze(*a, book.snooze_minutes, now);
	});
	if (saved) {
		win->hide();
		return;
	}
	status_line->label(_("Unable to save the alarms."));
	win->redraw();
}

}

int run_ring(bool timer, unsigned id, std::time_t when, bool missed) {
	alarms::Book book = alarms::load(the_book());
	const alarms::Alarm *a = timer ? nullptr : book.alarm(id);
	const alarms::Timer *t = timer ? book.timer(id) : nullptr;
	if (!a && !t) return 0;  // deleted meanwhile
	is_timer = timer;
	item = id;

	std::string label = a ? a->label : t->label;
	const std::string kind = timer ? _("Timer finished") : _("Alarm");
	char line[128];
	if (missed)
		std::snprintf(line, sizeof(line), _("Missed: it was due at %s."), clock_time(when).c_str());
	else if (timer)
		std::snprintf(line, sizeof(line), "%s", alarms::format_duration(t->duration).c_str());
	else
		std::snprintf(line, sizeof(line), "%s", clock_time(when).c_str());

	fl_open_display();
	win = new edelib::Window(360, 170, timer ? _("Timer") : _("Alarm"));
	auto *title = new Fl_Box(10, 12, 340, 32);
	title->copy_label(label.empty() ? kind.c_str() : label.c_str());
	title->labelfont(FL_HELVETICA_BOLD);
	title->labelsize(20);
	// the user's text, not FLTK's symbols
	title->align(FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
	title->labeltype(FL_NORMAL_LABEL);
	auto *time_box = new Fl_Box(10, 48, 340, 30);
	time_box->copy_label(line);
	time_box->labelsize(18);
	status_line = new Fl_Box(10, 82, 340, 24);

	std::string again;
	if (timer)
		again = _("Start again");
	else {
		char text[64];
		std::snprintf(text, sizeof(text), _("Snooze %d min"), book.snooze_minutes);
		again = text;
	}
	auto *again_button = new Fl_Button(20, 120, 155, 34);
	again_button->copy_label(again.c_str());
	again_button->callback(again_cb);
	auto *stop = new Fl_Button(185, 120, 155, 34, _("Stop"));
	edelib::button_icon(stop, "process-stop");
	stop->callback(close_cb);
	win->end();
	win->callback(close_cb);  // Escape too

	edelib::window_center_on_screen(win);
	win->show();
	stop->take_focus();
	if (!missed) start_sound();

	const int result = Fl::run();
	player.stop();
	delete win;
	return result;
}
