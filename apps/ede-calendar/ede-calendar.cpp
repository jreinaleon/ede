// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// ede-calendar: a month view, the events of the chosen day and a dialog to edit one. The events
// live in one iCalendar file.

#include <edelib/Nls.h>
#include <config.h>

#include "ics.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Hold_Browser.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Int_Input.H>
#include <FL/Fl_Menu_Bar.H>
#include <FL/Fl_Multiline_Input.H>
#include <FL/Fl_Native_File_Chooser.H>
#include <FL/Fl_Return_Button.H>
#include <FL/fl_ask.H>
#include <FL/fl_draw.H>
#include <FL/platform.H>

#include <edelib/ClockFormat.h>
#include <edelib/Db.h>
#include <edelib/Ede.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <langinfo.h>
#include <memory>
#include <string>
#include <sys/stat.h>

using cal::Calendar;
using cal::Day;
using cal::Event;
using cal::Repeat;
namespace chrono = std::chrono;

namespace {

Calendar calendar;
std::string file_path;
timespec file_time{};
Day selected, today;
chrono::year_month shown;
int first_weekday = 1;  // 0 = Monday ... 6 = Sunday
std::string time_format;

class MonthView;
MonthView *month_view;
Fl_Double_Window *win;
Fl_Box *month_title, *day_title;
Fl_Hold_Browser *day_list;
Fl_Button *edit_button, *delete_button;
std::vector<std::size_t> day_events;  // indexes of the events in the list

void refresh();
void select_day(Day d);
void edit_event(int index);

// ---- dates in the user's language ----

std::tm to_tm(Day d, int minutes = 0) {
	const chrono::year_month_day ymd{d};
	std::tm tm{};
	tm.tm_year = int(ymd.year()) - 1900;
	tm.tm_mon = int(unsigned(ymd.month())) - 1;
	tm.tm_mday = int(unsigned(ymd.day()));
	tm.tm_wday = int(chrono::weekday{d}.c_encoding());
	tm.tm_hour = minutes / 60;
	tm.tm_min = minutes % 60;
	return tm;
}

std::string date_text(const char *format, Day d, int minutes = 0) {
	const std::tm tm = to_tm(d, minutes);
	char buf[128];
	if (!std::strftime(buf, sizeof buf, format, &tm)) buf[0] = 0;
	return buf;
}

Day local_today() {
	const std::time_t now = std::time(nullptr);
	std::tm tm{};
	localtime_r(&now, &tm);
	return chrono::sys_days{chrono::year{tm.tm_year + 1900} / (tm.tm_mon + 1) / tm.tm_mday};
}

// The first day of the week of the locale, 0 = Monday
int locale_first_weekday() {
#ifdef __GLIBC__
	const long origin = reinterpret_cast<long>(nl_langinfo(_NL_TIME_WEEK_1STDAY));
	const int first = *nl_langinfo(_NL_TIME_FIRST_WEEKDAY);  // 1 = the day of the origin
	const int sunday_based = ((origin == 19971201 ? 1 : 0) + first - 1) % 7;
	return (sunday_based + 6) % 7;
#else
	return 0;
#endif
}

// ---- the file ----

std::string default_file() {
	const char *data = std::getenv("XDG_DATA_HOME");
	if (data && data[0] == '/') return std::string(data) + "/ede/calendar.ics";
	const char *home = std::getenv("HOME");
	return std::string(home ? home : ".") + "/.local/share/ede/calendar.ics";
}

std::string configured_file() {
	edelib::Db db;
	if (db.open_default()) {
		const std::string v = db.get("calendar.file", "");
		if (!v.empty()) return v;
	}
	return default_file();
}

timespec modification_time(const std::string &path) {
	struct stat st{};
	if (stat(path.c_str(), &st) != 0) return {};
	return st.st_mtim;
}

bool load_file() {
	std::string error;
	if (!calendar.load(file_path, error)) {
		fl_alert(_("Can't read the calendar %s:\n%s\n\nIt is not changed."), file_path.c_str(), error.c_str());
		calendar.events.clear();
		file_time = {};
		return false;
	}
	file_time = modification_time(file_path);
	return true;
}

bool readable = true;  // false: the file exists and was not understood, so it is never written

bool changed_on_disk() {
	const timespec t = modification_time(file_path);
	return t.tv_sec != file_time.tv_sec || t.tv_nsec != file_time.tv_nsec;
}

// Takes what another program wrote before changing anything
void reload_if_changed() {
	if (changed_on_disk()) {
		readable = load_file();
		refresh();
	}
}

bool save_file() {
	if (!readable) {
		fl_alert(_("The calendar %s could not be read, so it is not written."), file_path.c_str());
		return false;
	}
	std::string error;
	if (!calendar.save(file_path, error)) {
		fl_alert(_("Can't save the calendar %s:\n%s"), file_path.c_str(), error.c_str());
		return false;
	}
	file_time = modification_time(file_path);
	return true;
}

// ---- the month ----

class MonthView : public Fl_Widget {
public:
	MonthView(int X, int Y, int W, int H) : Fl_Widget(X, Y, W, H) {}

	static constexpr int kHeader = 22;

	Day first_shown() const {
		const Day first = chrono::sys_days{shown / 1};
		const int wd = int(chrono::weekday{first}.iso_encoding()) - 1;
		return first - chrono::days{(wd - first_weekday + 7) % 7};
	}

	void draw() override {
		fl_push_clip(x(), y(), w(), h());
		fl_color(FL_BACKGROUND_COLOR);
		fl_rectf(x(), y(), w(), h());
		const Day start = first_shown();
		fl_font(FL_HELVETICA_BOLD, FL_NORMAL_SIZE);
		fl_color(FL_FOREGROUND_COLOR);
		for (int c = 0; c < 7; c++) {
			const std::string name = date_text("%a", start + chrono::days{c});
			fl_draw(name.c_str(), cx(c), y(), cx(c + 1) - cx(c), kHeader, FL_ALIGN_CENTER, nullptr, 0);
		}
		for (int i = 0; i < 42; i++) {
			const Day d = start + chrono::days{i};
			const int X = cx(i % 7), Y = cy(i / 7), W = cx(i % 7 + 1) - X, H = cy(i / 7 + 1) - Y;
			const bool in_month = chrono::year_month_day{d}.month() == shown.month();
			const bool is_selected = d == selected;
			const Fl_Color bg = is_selected ? FL_SELECTION_COLOR : in_month ? FL_BACKGROUND2_COLOR : FL_BACKGROUND_COLOR;
			const Fl_Color fg = fl_contrast(in_month ? FL_FOREGROUND_COLOR : fl_inactive(FL_FOREGROUND_COLOR), bg);
			fl_color(bg);
			fl_rectf(X, Y, W, H);
			fl_color(fl_color_average(FL_FOREGROUND_COLOR, FL_BACKGROUND_COLOR, 0.25f));
			fl_rect(X, Y, W + 1, H + 1);
			fl_push_clip(X + 2, Y + 1, W - 3, H - 2);
			fl_color(fg);
			fl_font(d == today ? FL_HELVETICA_BOLD : FL_HELVETICA, FL_NORMAL_SIZE);
			const std::string num = std::to_string(unsigned(chrono::year_month_day{d}.day()));
			fl_draw(num.c_str(), X + 4, Y + FL_NORMAL_SIZE + 2);
			if (d == today) {
				int tw = 0, th = 0;
				fl_measure(num.c_str(), tw, th, 0);
				fl_rect(X + 2, Y + 1, tw + 5, FL_NORMAL_SIZE + 5);
			}
			const auto events = calendar.on(d);
			const int line = FL_NORMAL_SIZE + 2;
			const int room = std::max(0, (H - line - 6) / line);
			fl_font(FL_HELVETICA, FL_NORMAL_SIZE - 2);
			for (int k = 0; k < int(events.size()) && k < room; k++) {
				std::string text = calendar.events[events[k]].summary;
				if (k == room - 1 && int(events.size()) > room) text = "+" + std::to_string(events.size() - k);
				fl_draw(text.c_str(), X + 4, Y + line * (k + 2) + 1);
			}
			if (room == 0 && !events.empty()) fl_rectf(X + W - 8, Y + 5, 4, 4);
			fl_pop_clip();
		}
		fl_pop_clip();
	}

	int handle(int event) override {
		switch (event) {
		case FL_FOCUS:
		case FL_UNFOCUS: return 1;
		case FL_PUSH: {
			take_focus();
			const int col = (Fl::event_x() - x()) * 7 / std::max(1, w());
			const int row = (Fl::event_y() - y() - kHeader) * 6 / std::max(1, h() - kHeader - 1);
			if (Fl::event_y() < y() + kHeader || col < 0 || col > 6 || row < 0 || row > 5) return 1;
			const Day d = first_shown() + chrono::days{row * 7 + col};
			const bool twice = Fl::event_clicks() > 0 && d == selected;
			select_day(d);
			if (twice) {
				Fl::event_clicks(0);
				edit_event(-1);
			}
			return 1;
		}
		case FL_MOUSEWHEEL:
			select_day(selected + chrono::days{Fl::event_dy() > 0 ? 7 : -7});
			return 1;
		case FL_KEYBOARD:
			switch (Fl::event_key()) {
			case FL_Left: select_day(selected - chrono::days{1}); return 1;
			case FL_Right: select_day(selected + chrono::days{1}); return 1;
			case FL_Up: select_day(selected - chrono::days{7}); return 1;
			case FL_Down: select_day(selected + chrono::days{7}); return 1;
			case FL_Enter: edit_event(-1); return 1;
			}
			break;
		}
		return Fl_Widget::handle(event);
	}

private:
	int cx(int col) const { return x() + (w() - 1) * col / 7; }
	int cy(int row) const { return y() + kHeader + (h() - kHeader - 1) * row / 6; }
};

// FLTK reads '@' in a label as the start of a symbol
std::string literal(const std::string &text) {
	std::string out;
	for (char c : text) {
		out += c;
		if (c == '@') out += '@';
	}
	return out;
}

std::string event_line(const Event &e) {
	std::string when;
	if (e.all_day) when = _("All day");
	else {
		const Day d = selected;
		when = date_text(time_format.c_str(), d, e.start_min) + " - " + date_text(time_format.c_str(), d, e.end_min);
	}
	std::string text = when + "  " + (e.summary.empty() ? _("(no title)") : e.summary.c_str());
	if (!e.location.empty()) text += " (" + e.location + ")";
	std::replace(text.begin(), text.end(), '\n', ' ');
	std::replace(text.begin(), text.end(), '\t', ' ');
	return text;
}

void update_buttons() {
	if (day_list->value() > 0) {
		edit_button->activate();
		delete_button->activate();
	} else {
		edit_button->deactivate();
		delete_button->deactivate();
	}
}

void refresh() {
	std::string title = date_text("%B %Y", chrono::sys_days{shown / 1});
	if (!title.empty() && title[0] >= 'a' && title[0] <= 'z') title[0] = char(title[0] - 'a' + 'A');
	month_title->copy_label(title.c_str());
	day_title->copy_label(date_text("%A, %x", selected).c_str());
	const int old = day_list->value();
	day_list->clear();
	day_events = calendar.on(selected);
	for (std::size_t i : day_events) day_list->add(("@." + event_line(calendar.events[i])).c_str());  // "@.": no format codes
	if (old > 0 && old <= day_list->size()) day_list->value(old);
	update_buttons();
	month_view->redraw();
	win->redraw();
}

void select_day(Day d) {
	selected = d;
	const chrono::year_month_day ymd{d};
	shown = ymd.year() / ymd.month();
	day_list->value(0);
	refresh();
}

void move_months(int n) {
	const chrono::year_month target = shown + chrono::months{n};
	chrono::year_month_day ymd{selected};
	ymd = target / ymd.day();
	if (!ymd.ok()) ymd = target / chrono::last;
	select_day(chrono::sys_days{ymd});
}

// ---- the event dialog ----

class EventDialog : public Fl_Double_Window {
public:
	Fl_Input *title, *date, *end_date, *start, *end, *place;
	Fl_Check_Button *all_day;
	Fl_Choice *repeat;
	Fl_Int_Input *interval;
	Fl_Multiline_Input *notes;
	bool accepted = false;
	Event event;

	static constexpr int kW = 420, kH = 340, kX = 110;

	explicit EventDialog(const Event &e, bool is_new) : Fl_Double_Window(kW, kH), event(e) {
		copy_label(is_new ? _("New event") : _("Edit event"));
		int Y = 10;
		auto row = [&Y]() { const int y = Y; Y += 30; return y; };
		title = new Fl_Input(kX, row(), kW - kX - 10, 25, _("Title:"));
		date = new Fl_Input(kX, row(), 110, 25, _("Date:"));
		end_date = new Fl_Input(kX + 185, date->y(), kW - kX - 195, 25, _("Until:"));
		all_day = new Fl_Check_Button(kX, row(), 200, 25, _("All day"));
		start = new Fl_Input(kX, row(), 70, 25, _("From:"));
		end = new Fl_Input(kX + 185, start->y(), 70, 25, _("To:"));
		place = new Fl_Input(kX, row(), kW - kX - 10, 25, _("Place:"));
		repeat = new Fl_Choice(kX, row(), 150, 25, _("Repeat:"));
		interval = new Fl_Int_Input(kX + 210, repeat->y(), 50, 25, _("Every:"));
		notes = new Fl_Multiline_Input(kX, Y, kW - kX - 10, kH - Y - 45, _("Notes:"));
		notes->wrap(1);
		auto *ok = new Fl_Return_Button(kW - 220, kH - 35, 100, 25, fl_ok);
		auto *cancel = new Fl_Button(kW - 110, kH - 35, 100, 25, fl_cancel);
		Fl_Group::end();

		title->value(e.summary.c_str());
		date->value(cal::format_date(e.start_day).c_str());
		end_date->value(cal::format_date(e.end_day).c_str());
		all_day->value(e.all_day);
		start->value(cal::format_time(e.start_min).c_str());
		end->value(cal::format_time(e.end_min).c_str());
		place->value(e.location.c_str());
		notes->value(e.description.c_str());
		repeat->add(_("Never"));
		repeat->add(_("Daily"));
		repeat->add(_("Weekly"));
		repeat->add(_("Monthly"));
		repeat->add(_("Yearly"));
		if (e.repeat == Repeat::Other) repeat->add(_("Custom rule"));
		repeat->value(int(e.repeat));
		interval->value(std::to_string(e.interval).c_str());
		date->tooltip(_("Year-month-day"));
		end_date->tooltip(_("Year-month-day"));
		start->tooltip(_("Hours:minutes, 24 hours"));
		end->tooltip(_("Hours:minutes, 24 hours"));

		all_day->callback([](Fl_Widget *, void *p) { static_cast<EventDialog *>(p)->update(); }, this);
		repeat->callback([](Fl_Widget *, void *p) { static_cast<EventDialog *>(p)->update(); }, this);
		ok->callback([](Fl_Widget *, void *p) { static_cast<EventDialog *>(p)->accept(); }, this);
		cancel->callback([](Fl_Widget *, void *p) { static_cast<EventDialog *>(p)->hide(); }, this);
		update();
		set_modal();
		size_range(kW, kH, kW, kH);
	}

	void update() {
		if (all_day->value()) {
			start->deactivate();
			end->deactivate();
		} else {
			start->activate();
			end->activate();
		}
		if (repeat->value() == 0 || repeat->value() == int(Repeat::Other)) interval->deactivate();
		else interval->activate();
		redraw();
	}

	void accept() {
		Event e = event;
		e.summary = title->value();
		e.location = place->value();
		e.description = notes->value();
		e.all_day = all_day->value() != 0;
		if (!cal::parse_date(date->value(), e.start_day) || !cal::parse_date(end_date->value(), e.end_day)) {
			fl_alert("%s", _("Write the dates as year-month-day, for example 2026-12-31."));
			return;
		}
		// a new start date moves a one day event with it
		if (e.end_day == event.end_day && event.start_day == event.end_day) e.end_day = e.start_day;
		if (!e.all_day && (!cal::parse_time(start->value(), e.start_min) || !cal::parse_time(end->value(), e.end_min))) {
			fl_alert("%s", _("Write the times as hours:minutes, for example 17:30."));
			return;
		}
		if (e.end_day < e.start_day || (!e.all_day && e.end_day == e.start_day && e.end_min < e.start_min)) {
			fl_alert("%s", _("The event ends before it starts."));
			return;
		}
		const Repeat r = Repeat(repeat->value());
		if (r != event.repeat || e.start_day != event.start_day) {
			e.weekdays.clear();
			e.excluded.clear();
			if (r != event.repeat) {
				e.count = 0;
				e.has_until = false;
			}
		}
		e.repeat = r;
		e.interval = std::clamp(std::atoi(interval->value()), 1, 1000);
		event = e;
		accepted = true;
		hide();
	}

};

// index in calendar.events, or -1 for a new event on the selected day
void edit_event(int index) {
	reload_if_changed();
	Event e;
	std::string uid;
	if (index >= 0 && index < int(calendar.events.size())) {
		e = calendar.events[index];
		uid = e.uid;
	} else {
		e.uid = cal::new_uid();
		e.start_day = e.end_day = selected;
		e.all_day = false;
		e.start_min = 9 * 60;
		e.end_min = 10 * 60;
	}
	EventDialog dialog(e, uid.empty());
	dialog.show();
	while (dialog.shown()) Fl::wait();
	if (!dialog.accepted) return;
	reload_if_changed();
	auto it = std::find_if(calendar.events.begin(), calendar.events.end(),
	                       [&](const Event &x) { return x.uid == dialog.event.uid; });
	if (it == calendar.events.end()) calendar.events.push_back(dialog.event);
	else *it = dialog.event;
	save_file();
	select_day(dialog.event.start_day);
}

int chosen_event() {
	const int line = day_list->value();
	if (line < 1 || line > int(day_events.size())) return -1;
	return int(day_events[line - 1]);
}

void delete_event() {
	const int i = chosen_event();
	if (i < 0) return;
	const Event e = calendar.events[i];
	if (e.repeat == Repeat::None) {
		if (fl_choice(_("Delete \"%s\"?"), fl_cancel, _("Delete"), nullptr, literal(e.summary).c_str()) != 1) return;
	} else {
		const int c = fl_choice(_("\"%s\" repeats. What do you want to delete?"), fl_cancel, _("This day only"),
		                        _("All of them"), literal(e.summary).c_str());
		if (c == 0) return;
		if (c == 1) {
			reload_if_changed();
			for (Event &x : calendar.events)
				if (x.uid == e.uid) {
					// the occurrence that covers the selected day
					for (int back = 0; back < 400; back++) {
						const Day d = selected - chrono::days{back};
						if (x.starts_on(d)) {
							x.excluded.insert(d);
							break;
						}
					}
				}
			save_file();
			refresh();
			return;
		}
	}
	reload_if_changed();
	std::erase_if(calendar.events, [&](const Event &x) { return x.uid == e.uid; });
	save_file();
	day_list->value(0);
	refresh();
}

// ---- menu ----

void import_file(const std::string &path) {
	Calendar other;
	std::string error;
	std::error_code ec;
	if (!std::filesystem::exists(path, ec) || !other.load(path, error)) {
		fl_alert(_("Can't import %s"), path.c_str());
		return;
	}
	if (other.events.empty()) {
		fl_alert(_("There are no events in %s"), path.c_str());
		return;
	}
	if (fl_choice(_("Add the %d events of %s to your calendar?"), fl_cancel, _("Import"), nullptr, int(other.events.size()),
	              std::filesystem::path(path).filename().c_str()) != 1)
		return;
	reload_if_changed();
	calendar.merge(other);
	save_file();
	select_day(other.events.front().start_day);
}

void import_cb(Fl_Widget *, void *) {
	Fl_Native_File_Chooser fc;
	fc.title(_("Import a calendar"));
	fc.type(Fl_Native_File_Chooser::BROWSE_FILE);
	const std::string filter = std::string(_("Calendars")) + "\t*.{ics,vcs}\n";
	fc.filter(filter.c_str());
	if (fc.show() == 0) import_file(fc.filename());
}

void file_cb(Fl_Widget *, void *) {
	Fl_Native_File_Chooser fc;
	fc.title(_("Choose the calendar file"));
	fc.type(Fl_Native_File_Chooser::BROWSE_SAVE_FILE);
	const std::string filter = std::string(_("Calendars")) + "\t*.ics\n";
	fc.filter(filter.c_str());
	fc.directory(std::filesystem::path(file_path).parent_path().c_str());
	fc.preset_file(std::filesystem::path(file_path).filename().c_str());
	if (fc.show() != 0) return;
	const std::string path = fc.filename();
	edelib::Db db;
	if (!db.open_default(true) || !db.set("calendar.file", path)) {
		fl_alert(_("Can't save the setting:\n%s"), db.error().c_str());
		return;
	}
	file_path = path;
	readable = load_file();
	refresh();
}

void new_cb(Fl_Widget *, void *) { edit_event(-1); }
void edit_cb(Fl_Widget *, void *) {
	if (chosen_event() >= 0) edit_event(chosen_event());
}
void delete_cb(Fl_Widget *, void *) { delete_event(); }
void quit_cb(Fl_Widget *, void *) { win->hide(); }
void today_cb(Fl_Widget *, void *) { select_day(today); }
void prev_cb(Fl_Widget *, void *) { move_months(-1); }
void next_cb(Fl_Widget *, void *) { move_months(1); }
void prev_year_cb(Fl_Widget *, void *) { move_months(-12); }
void next_year_cb(Fl_Widget *, void *) { move_months(12); }

Fl_Menu_Item menu[] = {
    {N_("&File"), 0, nullptr, nullptr, FL_SUBMENU},
    {N_("&Import..."), FL_CTRL + 'i', import_cb},
    {N_("&Calendar file..."), 0, file_cb, nullptr, FL_MENU_DIVIDER},
    {N_("&Quit"), FL_CTRL + 'q', quit_cb},
    {nullptr},
    {N_("&Event"), 0, nullptr, nullptr, FL_SUBMENU},
    {N_("&New..."), FL_CTRL + 'n', new_cb},
    {N_("&Edit..."), FL_CTRL + 'e', edit_cb},
    {N_("&Delete"), FL_Delete, delete_cb},
    {nullptr},
    {N_("&Go"), 0, nullptr, nullptr, FL_SUBMENU},
    {N_("&Today"), FL_CTRL + 't', today_cb, nullptr, FL_MENU_DIVIDER},
    {N_("&Previous month"), FL_Page_Up, prev_cb},
    {N_("&Next month"), FL_Page_Down, next_cb},
    {N_("Previous &year"), FL_CTRL + FL_Page_Up, prev_year_cb},
    {N_("Next y&ear"), FL_CTRL + FL_Page_Down, next_year_cb},
    {nullptr},
    {nullptr}};

// every few seconds: another day, or the file changed by another program
void tick(void *) {
	const Day now = local_today();
	if (now != today) {
		today = now;
		refresh();
	}
	if (!Fl::modal()) reload_if_changed();
	Fl::repeat_timeout(5.0, tick);
}

}  // namespace

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-calendar");

	int first = 1;
	Fl::args(argc, argv, first);
	if (first < argc && std::strcmp(argv[first], "--help") == 0) {
		std::printf(_("Usage: ede-calendar [FILE.ics]\n\nA file given is imported into the calendar, after asking.\n"));
		return 0;
	}

	today = selected = local_today();
	const chrono::year_month_day ymd{today};
	shown = ymd.year() / ymd.month();
	first_weekday = locale_first_weekday();
	file_path = configured_file();
	{
		edelib::Db db;
		db.open_default();
		time_format = edelib::clock_time_format(edelib::clock_24_hours(db), false);
	}

	fl_open_display();
	constexpr int W = 760, H = 500, MB = 25, TOP = 32, SIDE = 260;
	win = new Fl_Double_Window(W, H, _("Calendar"));
	auto *bar = new Fl_Menu_Bar(0, 0, W, MB);
	ede_translate_menu(menu);
	bar->menu(menu);

	auto *top = new Fl_Group(0, MB, W - SIDE, TOP);
	auto *prev = new Fl_Button(5, MB + 4, 30, 25, "@<");
	prev->callback(prev_cb);
	prev->tooltip(_("Previous month"));
	auto *next = new Fl_Button(40, MB + 4, 30, 25, "@>");
	next->callback(next_cb);
	next->tooltip(_("Next month"));
	auto *go_today = new Fl_Button(75, MB + 4, 70, 25, _("Today"));
	go_today->callback(today_cb);
	month_title = new Fl_Box(150, MB + 4, W - SIDE - 155, 25);
	month_title->labelfont(FL_HELVETICA_BOLD);
	month_title->labelsize(16);
	top->resizable(month_title);
	top->end();

	month_view = new MonthView(5, MB + TOP, W - SIDE - 5, H - MB - TOP - 5);

	auto *side = new Fl_Group(W - SIDE, MB, SIDE, H - MB);
	day_title = new Fl_Box(W - SIDE + 5, MB + 4, SIDE - 10, 25);
	day_title->labelfont(FL_HELVETICA_BOLD);
	day_title->align(FL_ALIGN_INSIDE | FL_ALIGN_CENTER | FL_ALIGN_CLIP);
	day_list = new Fl_Hold_Browser(W - SIDE + 5, MB + TOP, SIDE - 10, H - MB - TOP - 38);
	day_list->callback([](Fl_Widget *, void *) {
		update_buttons();
		if (Fl::event_clicks() > 0 && chosen_event() >= 0) {
			Fl::event_clicks(0);
			edit_event(chosen_event());
		}
	});
	const int bw = (SIDE - 20) / 3, by = H - 32;
	auto *add = new Fl_Button(W - SIDE + 5, by, bw, 26, _("New"));
	add->callback(new_cb);
	edit_button = new Fl_Button(add->x() + bw + 5, by, bw, 26, _("Edit"));
	edit_button->callback(edit_cb);
	delete_button = new Fl_Button(edit_button->x() + bw + 5, by, bw, 26, _("Delete"));
	delete_button->callback(delete_cb);
	side->resizable(day_list);
	side->end();

	win->resizable(month_view);
	win->size_range(600, 360);
	win->end();
	win->callback([](Fl_Widget *, void *) {
		if (Fl::event() == FL_SHORTCUT && Fl::event_key() == FL_Escape) return;
		win->hide();
	});

	readable = load_file();
	refresh();
	win->show(argc, argv);
	month_view->take_focus();
	Fl::add_timeout(5.0, tick);
	if (first < argc) {
		std::error_code ec;
		import_file(std::filesystem::absolute(argv[first], ec).string());
	}
	return Fl::run();
}
