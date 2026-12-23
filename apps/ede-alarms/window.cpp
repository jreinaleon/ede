// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// The window: the lists of alarms and timers. The file is the truth: it is read every second,
// as the background program and the ringing windows change it too.

#include <edelib/Window.h>
#include <edelib/ToolBar.h>
#include <edelib/Nls.h>
#include <config.h>

#include "alarms.h"
#include "process.h"
#include "programs.h"

#include <edelib/MessageBox.h>
#include <edelib/SingleInstance.h>
#include <edelib/Week.h>
#include <edelib/WindowUtils.h>

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Hold_Browser.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Spinner.H>
#include <FL/Fl_Tabs.H>
#include <FL/platform.H>

#include <algorithm>
#include <csignal>
#include <cstdio>
#include <string>
#include <vector>

namespace {

using alarms::Alarm;
using alarms::Book;
using alarms::Timer;

constexpr int W = 520, H = 360;
constexpr int BUTTON_W = 110, BUTTON_H = 28;

// A list that keeps which item each line is
class List : public Fl_Hold_Browser {
public:
	using Fl_Hold_Browser::Fl_Hold_Browser;
	std::vector<unsigned> ids;

	unsigned selected() const {
		const int line = value();
		return line > 0 && std::size_t(line) <= ids.size() ? ids[std::size_t(line) - 1] : 0;
	}

	// Lines are only rewritten when they change, so that the list does not jump
	void show_lines(const std::vector<unsigned> &new_ids, const std::vector<std::string> &lines) {
		if (new_ids != ids) {
			const unsigned keep = selected();
			clear();
			ids = new_ids;
			for (const std::string &l : lines) add(l.c_str());
			const auto it = std::ranges::find(ids, keep);
			if (it != ids.end()) value(int(it - ids.begin()) + 1);
			return;
		}
		for (std::size_t i = 0; i < lines.size(); i++)
			if (lines[i] != text(int(i) + 1)) text(int(i) + 1, lines[i].c_str());
	}

	void select_id(unsigned id) {
		const auto it = std::ranges::find(ids, id);
		if (it != ids.end()) value(int(it - ids.begin()) + 1);
	}

	int handle(int event) override {
		if (event == FL_KEYBOARD && (Fl::event_key() == FL_Delete || Fl::event_key() == FL_Enter)) {
			key = Fl::event_key();
			do_callback();
			key = 0;
			return 1;
		}
		return Fl_Hold_Browser::handle(event);
	}
	int key = 0;
};

Fl_Double_Window *win;
List *alarm_list, *timer_list;
Fl_Button *edit_alarm, *toggle_alarm, *delete_alarm, *run_timer, *reset_timer, *delete_timer, *edit_timer;
Fl_Spinner *snooze_minutes;
Fl_Box *status_line;
std::string book_file;
Book book;

std::string weekday_name(int day) {
	// 4 January 1970 was a Sunday
	std::tm t{};
	t.tm_year = 70, t.tm_mday = 4 + day, t.tm_wday = day, t.tm_hour = 12;
	char name[64];
	return std::strftime(name, sizeof(name), "%a", &t) ? name : "";
}

std::string days_text(unsigned days) {
	if (days == 0) return _("Once");
	if (days == alarms::ALL_DAYS) return _("Every day");
	std::string out;
	const int first = edelib::first_weekday();
	for (int i = 0; i < 7; i++) {
		const int day = (first + i) % 7;
		if (days & (1u << day)) out += (out.empty() ? "" : " ") + weekday_name(day);
	}
	return out;
}

std::string time_of_day(int hour, int minute) {
	std::tm t{};
	t.tm_year = 70, t.tm_mday = 4, t.tm_hour = hour, t.tm_min = minute;
	char text[64];
	const char *format = clock_24h() ? "%H:%M" : "%I:%M %p";
	return std::strftime(text, sizeof(text), format, &t) ? text : "";
}

void set_active(Fl_Widget *w, bool on) {
	if (on != (w->active() != 0)) {
		if (on) w->activate();
		else w->deactivate();
	}
}

void update_buttons() {
	const Alarm *a = book.alarm(alarm_list->selected());
	for (Fl_Widget *w : {edit_alarm, toggle_alarm, delete_alarm}) set_active(w, a != nullptr);
	const char *toggle = a && !a->enabled ? _("Turn on") : _("Turn off");
	if (std::string(toggle_alarm->label()) != toggle) {
		toggle_alarm->label(toggle);
		toggle_alarm->redraw();
	}
	const Timer *t = book.timer(timer_list->selected());
	for (Fl_Widget *w : {run_timer, reset_timer, delete_timer, edit_timer}) set_active(w, t != nullptr);
	const char *run = t && t->running() ? _("Pause") : t && t->paused() ? _("Resume") : _("Start");
	if (std::string(run_timer->label()) != run) {
		run_timer->label(run);
		run_timer->redraw();
	}
}

void refresh() {
	book = alarms::load(book_file);
	std::ranges::stable_sort(book.alarms, {}, [](const Alarm &a) { return a.hour * 60 + a.minute; });

	std::vector<unsigned> ids;
	std::vector<std::string> lines;
	for (const Alarm &a : book.alarms) {
		std::string state = a.snooze ? std::string(_("Snoozed")) : a.enabled ? _("On") : _("Off");
		ids.push_back(a.id);
		lines.push_back(time_of_day(a.hour, a.minute) + "\t" + state + "\t" + days_text(a.days) + "\t" + a.label);
	}
	alarm_list->show_lines(ids, lines);

	ids.clear();
	lines.clear();
	const std::time_t now = std::time(nullptr);
	for (const Timer &t : book.timers) {
		const std::string state = t.running() ? _("Running") : t.paused() ? _("Paused") : "";
		ids.push_back(t.id);
		lines.push_back(alarms::format_duration(t.left(now)) + "\t" + state + "\t" + t.label);
	}
	timer_list->show_lines(ids, lines);

	if (Fl::focus() != snooze_minutes && !snooze_minutes->contains(Fl::focus()))
		snooze_minutes->value(book.snooze_minutes);
	update_buttons();
}

void change(const std::function<void(Book &)> &how) {
	if (alarms::update(book_file, how))
		status_line->label(_("Alarms ring while you are logged in and the computer is awake."));
	else
		status_line->label(_("Unable to save the alarms."));
	status_line->redraw();
	refresh();
}

// A small modal window with "Cancel" and "Save"; true if saved
bool run_dialog(Fl_Double_Window &dialog) {
	bool accepted = false;
	auto *cancel = new Fl_Button(dialog.w() - 2 * BUTTON_W - 20, dialog.h() - BUTTON_H - 10, BUTTON_W, BUTTON_H,
	                             _("Cancel"));
	auto *save = new Fl_Button(dialog.w() - BUTTON_W - 10, cancel->y(), BUTTON_W, BUTTON_H, _("Save"));
	edelib::button_icon(save, "document-save");
	save->shortcut(FL_Enter);
	dialog.add(cancel);
	dialog.add(save);
	cancel->callback([](Fl_Widget *w, void *) { w->window()->hide(); });
	save->callback(
		[](Fl_Widget *w, void *flag) {
			*static_cast<bool *>(flag) = true;
			w->window()->hide();
		},
		&accepted);
	dialog.set_modal();
	dialog.show();
	while (dialog.shown()) Fl::wait();
	return accepted;
}

Fl_Spinner *number_field(int x, int y, const char *label, int low, int high, int value) {
	auto *s = new Fl_Spinner(x, y, 60, 28, label);
	s->range(low, high);
	s->step(1);
	s->value(value);
	s->align(FL_ALIGN_TOP);
	s->wrap(1);
	s->format("%02.0f");
	return s;
}

int whole(const Fl_Spinner *s) {
	return int(std::clamp(s->value(), s->minimum(), s->maximum()));
}

// id 0 = a new one
void alarm_dialog(unsigned id) {
	Alarm alarm;
	if (const Alarm *a = book.alarm(id)) alarm = *a;
	else {
		id = 0;
		if (book.alarms.size() >= alarms::MAX_ITEMS) return;
	}

	Fl_Double_Window dialog(400, 230, id ? _("Edit alarm") : _("New alarm"));
	const bool h24 = clock_24h();
	Fl_Spinner *hour = number_field(10, 30, _("Hour"), h24 ? 0 : 1, h24 ? 23 : 12,
	                                h24 ? alarm.hour : (alarm.hour + 11) % 12 + 1);
	Fl_Spinner *minute = number_field(80, 30, _("Minute"), 0, 59, alarm.minute);
	Fl_Choice *half = nullptr;
	if (!h24) {
		half = new Fl_Choice(150, 30, 80, 28);
		half->add("AM|PM");
		half->value(alarm.hour >= 12);
	}
	auto *label = new Fl_Input(10, 82, 380, 28, _("Text"));
	label->align(FL_ALIGN_TOP_LEFT);
	label->maximum_size(int(alarms::MAX_LABEL));
	label->value(alarm.label.c_str());
	auto *caption = new Fl_Box(10, 116, 380, 22, _("Repeat on (none: only once)"));
	caption->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
	Fl_Check_Button *days[7];
	std::string names[7];
	const int first = edelib::first_weekday();
	for (int i = 0; i < 7; i++) {
		const int day = (first + i) % 7;
		names[i] = weekday_name(day);
		days[i] = new Fl_Check_Button(10 + i * 55, 140, 55, 24, names[i].c_str());
		days[i]->value((alarm.days >> day) & 1);
	}
	dialog.end();
	hour->take_focus();
	if (!run_dialog(dialog)) return;

	alarm.hour = h24 ? whole(hour) : whole(hour) % 12 + (half->value() == 1 ? 12 : 0);
	alarm.minute = whole(minute);
	alarm.label = alarms::clean_label(label->value());
	alarm.days = 0;
	for (int i = 0; i < 7; i++)
		if (days[i]->value()) alarm.days |= 1u << ((first + i) % 7);
	alarms::set_enabled(alarm, true, std::time(nullptr));

	unsigned saved = id;
	change([&](Book &b) {
		if (Alarm *a = b.alarm(id)) {
			*a = alarm;
		} else {
			alarm.id = saved = b.next_id++;
			b.alarms.push_back(alarm);
		}
	});
	alarm_list->select_id(saved);
	update_buttons();
}

void timer_dialog(unsigned id) {
	Timer timer;
	if (const Timer *t = book.timer(id)) timer = *t;
	else {
		id = 0;
		if (book.timers.size() >= alarms::MAX_ITEMS) return;
	}

	Fl_Double_Window dialog(300, 170, id ? _("Edit timer") : _("New timer"));
	Fl_Spinner *hours = number_field(10, 30, _("Hours"), 0, 99, timer.duration / 3600);
	Fl_Spinner *minutes = number_field(80, 30, _("Minutes"), 0, 59, timer.duration / 60 % 60);
	Fl_Spinner *seconds = number_field(150, 30, _("Seconds"), 0, 59, timer.duration % 60);
	auto *label = new Fl_Input(10, 82, 280, 28, _("Text"));
	label->align(FL_ALIGN_TOP_LEFT);
	label->maximum_size(int(alarms::MAX_LABEL));
	label->value(timer.label.c_str());
	dialog.end();
	minutes->take_focus();
	if (!run_dialog(dialog)) return;

	const int duration = whole(hours) * 3600 + whole(minutes) * 60 + whole(seconds);
	if (duration == 0) return;
	const std::string text = alarms::clean_label(label->value());

	unsigned saved = id;
	change([&](Book &b) {
		if (Timer *t = b.timer(id)) {
			// a new length starts it over
			if (t->duration != duration) t->duration = duration, t->reset();
			t->label = text;
		} else {
			// a new timer is meant to be running
			Timer n{b.next_id++, duration, 0, 0, text};
			n.start(std::time(nullptr));
			saved = n.id;
			b.timers.push_back(n);
		}
	});
	timer_list->select_id(saved);
	update_buttons();
}

void remove_alarm() {
	const unsigned id = alarm_list->selected();
	if (!id || !edelib::ask(_("Delete this alarm?"))) return;
	change([id](Book &b) { b.remove_alarm(id); });
}

void remove_timer() {
	const unsigned id = timer_list->selected();
	if (!id || !edelib::ask(_("Delete this timer?"))) return;
	change([id](Book &b) { b.remove_timer(id); });
}

void alarm_list_cb(Fl_Widget *, void *) {
	update_buttons();
	if (alarm_list->key == FL_Delete) remove_alarm();
	else if (alarm_list->selected() && (alarm_list->key == FL_Enter || Fl::event_clicks() > 0)) {
		Fl::event_clicks(0);
		alarm_dialog(alarm_list->selected());
	}
}

void timer_list_cb(Fl_Widget *, void *) {
	update_buttons();
	if (timer_list->key == FL_Delete) remove_timer();
	else if (timer_list->selected() && (timer_list->key == FL_Enter || Fl::event_clicks() > 0)) {
		Fl::event_clicks(0);
		timer_dialog(timer_list->selected());
	}
}

// the buttons keep their size: a column of their own, with the free space under them
Fl_Group *button_column() {
	auto *column = new Fl_Group(W - BUTTON_W - 15, 40, BUTTON_W, H - 120);
	auto *space = new Fl_Box(W - BUTTON_W - 15, 40 + 5 * (BUTTON_H + 6), BUTTON_W, H - 120 - 5 * (BUTTON_H + 6));
	column->resizable(space);
	column->begin();
	return column;
}

Fl_Button *side_button(int row, const char *label, const char *icon, Fl_Callback *cb) {
	auto *b = new Fl_Button(W - BUTTON_W - 15, 40 + row * (BUTTON_H + 6), BUTTON_W, BUTTON_H, label);
	b->callback(cb);
	edelib::button_icon(b, icon);
	return b;
}

List *make_list(const int *widths, const char *name, Fl_Callback *cb) {
	auto *list = new List(10, 40, W - BUTTON_W - 35, H - 120);
	// not drawn: the name for screen readers
	list->copy_label(name);
	list->labeltype(FL_NO_LABEL);
	list->column_widths(widths);
	list->column_char('\t');
	list->format_char(0);  // the user's text is shown as it is
	list->callback(cb);
	list->when(FL_WHEN_RELEASE_ALWAYS | FL_WHEN_CHANGED);
	return list;
}

void make_window() {
	static const int alarm_widths[] = {70, 70, 160, 0}, timer_widths[] = {85, 90, 0};
	win = new edelib::Window(W, H, _("Alarms and timers"));
	auto *tabs = new Fl_Tabs(5, 5, W - 10, H - 40);

	auto *alarm_page = new Fl_Group(5, 30, W - 10, H - 65, _("Alarms"));
	alarm_list = make_list(alarm_widths, _("Alarms"), alarm_list_cb);
	Fl_Group *column = button_column();
	side_button(0, _("Add..."), "list-add", [](Fl_Widget *, void *) { alarm_dialog(0); });
	edit_alarm = side_button(1, _("Edit..."), "document-edit", [](Fl_Widget *, void *) { alarm_dialog(alarm_list->selected()); });
	toggle_alarm = side_button(2, _("Turn off"), "process-stop", [](Fl_Widget *, void *) {
		const unsigned id = alarm_list->selected();
		change([id](Book &b) {
			if (Alarm *a = b.alarm(id)) alarms::set_enabled(*a, !a->enabled, std::time(nullptr));
		});
	});
	delete_alarm = side_button(3, _("Delete"), "edit-delete", [](Fl_Widget *, void *) { remove_alarm(); });
	column->end();
	auto *snooze_row = new Fl_Group(10, H - 73, W - 20, 28);
	auto *snooze_caption = new Fl_Box(10, H - 73, 150, 28, _("Snooze (minutes):"));
	snooze_caption->align(FL_ALIGN_INSIDE | FL_ALIGN_RIGHT);
	snooze_minutes = new Fl_Spinner(165, H - 73, 60, 28);
	snooze_minutes->range(1, alarms::MAX_SNOOZE);
	snooze_minutes->step(1);
	snooze_minutes->tooltip(_("Snooze (minutes):"));
	snooze_minutes->callback([](Fl_Widget *, void *) {
		const int minutes = whole(snooze_minutes);
		change([minutes](Book &b) { b.snooze_minutes = minutes; });
	});
	snooze_row->resizable(new Fl_Box(230, H - 73, W - 240, 28));
	snooze_row->end();
	alarm_page->resizable(alarm_list);
	alarm_page->end();

	auto *timer_page = new Fl_Group(5, 30, W - 10, H - 65, _("Timers"));
	timer_list = make_list(timer_widths, _("Timers"), timer_list_cb);
	column = button_column();
	side_button(0, _("Add..."), "list-add", [](Fl_Widget *, void *) { timer_dialog(0); });
	run_timer = side_button(1, _("Start"), "media-playback-start", [](Fl_Widget *, void *) {
		const unsigned id = timer_list->selected();
		change([id](Book &b) {
			if (Timer *t = b.timer(id)) {
				if (t->running()) t->pause(std::time(nullptr));
				else t->start(std::time(nullptr));
			}
		});
	});
	reset_timer = side_button(2, _("Reset"), "view-refresh", [](Fl_Widget *, void *) {
		const unsigned id = timer_list->selected();
		change([id](Book &b) {
			if (Timer *t = b.timer(id)) t->reset();
		});
	});
	edit_timer = side_button(3, _("Edit..."), "document-edit", [](Fl_Widget *, void *) { timer_dialog(timer_list->selected()); });
	delete_timer = side_button(4, _("Delete"), "edit-delete", [](Fl_Widget *, void *) { remove_timer(); });
	column->end();
	timer_page->resizable(timer_list);
	timer_page->end();

	tabs->end();
	status_line = new Fl_Box(10, H - 30, W - 20, 24, _("Alarms ring while you are logged in and the computer is awake."));
	status_line->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
	win->end();
	win->resizable(tabs);
	win->size_range(W, H);
}

void tick(void *) {
	refresh();
	Fl::repeat_timeout(1.0, tick);
}

}

int run_window(int argc, char **argv) {
	if (!edelib::single_instance("ede-alarms", argc, argv)) return 0;
	// the session starts it; here for a session that did not
	std::signal(SIGCHLD, SIG_IGN);
	alarms::start_self({"--watch"}, true);

	book_file = the_book();
	fl_open_display();
	make_window();
	refresh();
	edelib::window_center_on_screen(win);
	win->show(argc, argv);
	Fl::add_timeout(1.0, tick);
	const int result = Fl::run();
	delete win;
	return result;
}
