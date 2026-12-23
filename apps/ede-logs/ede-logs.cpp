// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// ede-logs: the messages of the system and of the session, a front end of journalctl.

#include <edelib/ToolBar.h>
#include <edelib/ClockFormat.h>
#include <edelib/Db.h>
#include <edelib/MessageBox.h>
#include <edelib/Nls.h>
#include <edelib/Window.h>
#include <edelib/WindowUtils.h>
#include <config.h>

#include "journal.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Native_File_Chooser.H>
#include <FL/Fl_Table_Row.H>
#include <FL/Fl_Text_Display.H>
#include <FL/fl_draw.H>

#include <edelib/Ede.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <deque>
#include <fcntl.h>
#include <string>
#include <unistd.h>
#include <vector>

namespace {

constexpr int WIN_W = 760, WIN_H = 560, GAP = 8, LINE = 24, ROW = 22, BUTTON_H = 28, DETAILS_H = 140;
constexpr int TIME_W = 150, PROGRAM_W = 130;
constexpr double SEARCH_DELAY = 0.4;  // after the last key, before journalctl is asked again

enum { TIME, PROGRAM, MESSAGE, COLUMNS };

std::string format(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
std::string format(const char *fmt, ...) {
	char text[512];
	va_list ap;
	va_start(ap, fmt);
	std::vsnprintf(text, sizeof(text), fmt, ap);
	va_end(ap);
	return text;
}

// FLTK reads '@' in a label as the start of a symbol
std::string literal(const std::string &text) {
	std::string out;
	for (char c : text) {
		out += c;
		if (c == '@') out += '@';
	}
	return out;
}

void set_label(Fl_Widget *w, const std::string &text) {
	const std::string shown = literal(text);
	if (w->label() && shown == w->label()) return;
	w->copy_label(shown.c_str());
	if (w->parent()) w->parent()->redraw();
}

// ------------------------------------------------------------------ state

logs::Query query;
logs::Reader reader;
std::deque<logs::Entry> entries;  // the oldest first
bool h24 = true;
// Following and searching at once takes two runs of journalctl: what there is, then what arrives
bool then_follow = false;
bool filter_here = false;  // the search is done by this program
std::int64_t started = 0;  // when the first run began
bool loading = false;             // the reader is running
bool partial_access = false;      // journalctl shows only the user's own messages
std::string failure;              // why there is nothing to show

class List;
edelib::Window *win;
Fl_Choice *boot_choice, *level_choice, *source_choice;
Fl_Input *search;
Fl_Check_Button *follow_check;
List *list;
Fl_Text_Display *details;
Fl_Text_Buffer *details_text;
Fl_Button *program_button, *copy_button, *save_button;
Fl_Box *status_line;

void show_details();
void only_program();
void copy_selection();

std::string time_text(std::int64_t microseconds, bool full) {
	const time_t seconds = static_cast<time_t>(microseconds / 1000000);
	struct tm when;
	if (!localtime_r(&seconds, &when)) return {};
	const std::string pattern =
	    std::string(full ? "%x " : "%d %b ") + edelib::clock_time_format(h24, true);
	char text[128];
	return std::strftime(text, sizeof(text), pattern.c_str(), &when) ? text : "";
}

// the first line of a message, as long as a row can show
std::string one_line(const std::string &message) {
	std::string out = message.substr(0, message.find('\n'));
	if (out.size() > 600) {
		std::size_t cut = 600;
		while (cut > 0 && (static_cast<unsigned char>(out[cut]) & 0xc0) == 0x80) cut--;
		out.resize(cut);
	}
	std::replace(out.begin(), out.end(), '\t', ' ');
	return out;
}

std::string entry_line(const logs::Entry &e) {
	return time_text(e.time, true) + "  " + e.program + ": " + e.message;
}

// ------------------------------------------------------------------ list

class List : public Fl_Table_Row {
public:
	List(int X, int Y, int W, int H) : Fl_Table_Row(X, Y, W, H) {
		cols(COLUMNS);
		col_header(1);
		col_header_height(LINE);
		col_resize(1);
		row_height_all(ROW);
		type(SELECT_SINGLE);
		when(FL_WHEN_CHANGED | FL_WHEN_RELEASE);
		end();
		col_width(TIME, TIME_W);
		col_width(PROGRAM, PROGRAM_W);
		fit();
	}

	int selected() {
		for (int r = 0; r < rows(); r++)
			if (row_selected(r)) return r;
		return -1;
	}

	bool at_end() {
		const int visible = std::max(1, (h() - col_header_height()) / ROW);
		return rows() <= visible || row_position() >= rows() - visible - 1;
	}

	void to_end() {
		const int visible = std::max(1, (h() - col_header_height() - 4) / ROW);
		row_position(std::max(0, rows() - visible));
	}

	// the number of rows, keeping the view on the newest or on the same messages
	// chosen: where the selected message is now; dropped: how many left from the top
	void count(int n, int chosen, int dropped) {
		const bool follow_end = at_end() && selected() < 0;
		const int top = row_position();
		select_all_rows(0);
		rows(n);
		row_height_all(ROW);
		if (chosen >= 0 && chosen < n) select_row(chosen, 1);
		if (follow_end) to_end();
		else row_position(std::max(0, top - dropped));
		redraw();
	}

	void choose(int row) {
		select_all_rows(0);
		select_row(row, 1);
		const int visible = std::max(1, (h() - col_header_height() - 4) / ROW);
		if (row < row_position()) row_position(row);
		else if (row >= row_position() + visible) row_position(row - visible + 1);
		redraw();
	}

	void resize(int X, int Y, int W, int H) override {
		Fl_Table_Row::resize(X, Y, W, H);
		fit();
	}

	int handle(int event) override {
		if (event == FL_FOCUS || event == FL_UNFOCUS) return 1;
		if (event == FL_KEYBOARD && Fl::focus() == this) {
			if (Fl::event_state(FL_CTRL) && Fl::event_key() == 'c') {
				copy_selection();
				return 1;
			}
			const int page = std::max(1, h() / ROW - 2);
			int row = selected();
			switch (Fl::event_key()) {
				case FL_Up: row = row < 0 ? rows() - 1 : row - 1; break;
				case FL_Down: row = row + 1; break;
				case FL_Page_Up: row = row < 0 ? rows() - page : row - page; break;
				case FL_Page_Down: row = row + page; break;
				case FL_Home: row = 0; break;
				case FL_End: row = rows() - 1; break;
				default: return 0;
			}
			if (rows() == 0) return 1;
			choose(std::clamp(row, 0, rows() - 1));
			show_details();
			return 1;
		}
		if (event == FL_PUSH) take_focus();
		return Fl_Table_Row::handle(event);
	}

protected:
	void draw_cell(TableContext context, int R, int C, int X, int Y, int W, int H) override {
		if (context == CONTEXT_COL_HEADER) {
			const char *titles[COLUMNS] = {_("Time"), _("Program"), _("Message")};
			fl_push_clip(X, Y, W, H);
			fl_draw_box(FL_THIN_UP_BOX, X, Y, W, H, FL_BACKGROUND_COLOR);
			fl_color(FL_FOREGROUND_COLOR);
			fl_font(FL_HELVETICA_BOLD, FL_NORMAL_SIZE);
			fl_draw(titles[C], X + 4, Y, W - 8, H, FL_ALIGN_LEFT);
			fl_pop_clip();
		} else if (context == CONTEXT_CELL && R >= 0 && R < static_cast<int>(entries.size())) {
			const logs::Entry &e = entries[static_cast<std::size_t>(R)];
			const bool chosen = row_selected(R);
			const Fl_Color back = chosen ? FL_SELECTION_COLOR : FL_BACKGROUND2_COLOR;
			// errors in red, warnings in dark orange
			const Fl_Color fore = e.priority <= 3 ? fl_rgb_color(190, 20, 20)
			                      : e.priority == 4 ? fl_rgb_color(160, 85, 0)
			                      : FL_FOREGROUND_COLOR;
			fl_push_clip(X, Y, W, H);
			fl_color(back);
			fl_rectf(X, Y, W, H);
			fl_color(chosen ? fl_contrast(fore, back) : fore);
			fl_font(e.priority <= 3 ? FL_HELVETICA_BOLD : FL_HELVETICA, FL_NORMAL_SIZE);
			const std::string text = C == TIME      ? time_text(e.time, false)
			                         : C == PROGRAM ? one_line(e.program)
			                                        : one_line(e.message);
			fl_draw(text.c_str(), X + 4, Y, W - 8, H, FL_ALIGN_LEFT, nullptr, 0);
			fl_pop_clip();
		}
	}

private:
	void fit() {
		col_width(MESSAGE, std::max(200, w() - col_width(TIME) - col_width(PROGRAM) - Fl::scrollbar_size() - 4));
	}
};

// ------------------------------------------------------------------ details and status

const logs::Entry *chosen_entry() {
	const int r = list->selected();
	return r >= 0 && r < static_cast<int>(entries.size()) ? &entries[static_cast<std::size_t>(r)] : nullptr;
}

void set_active(Fl_Widget *w, bool active) {
	if (active) w->activate();
	else w->deactivate();
}

void show_details() {
	const logs::Entry *e = chosen_entry();
	std::string text;
	if (e) {
		text = e->message + "\n\n" + _("Time") + ": " + time_text(e->time, true) + "\n";
		for (const auto &[name, value] : logs::fields(e->raw))
			if (name != "MESSAGE" && !name.starts_with("__")) text += name + ": " + value + "\n";
	}
	static std::string shown;  // the same entry again keeps where it is read
	if (text != shown) {
		shown = text;
		details_text->text(text.c_str());
		details->scroll(0, 0);
	}
	set_active(copy_button, e != nullptr);
	set_active(program_button, !query.program.empty() || (e && !e->identifier.empty()));
	set_label(program_button, query.program.empty() ? _("Only this &program") : _("All &programs"));
}

void show_status() {
	std::string text;
	if (!failure.empty())
		text = failure;
	else if (entries.empty())
		text = loading && !query.follow ? _("Reading...") : _("No messages.");
	else if (static_cast<long>(entries.size()) >= query.limit)
		text = format(_("The newest %ld messages."), static_cast<long>(entries.size()));
	else
		text = format(_("Messages: %ld."), static_cast<long>(entries.size()));
	if (!query.program.empty()) text += " " + format(_("Only from %s."), query.program.c_str());
	if (partial_access) {
		text += " ";
		text += _("Only your messages: join the group adm or systemd-journal to see all.");
	}
	set_label(status_line, text);
	status_line->tooltip(nullptr);
	if (!text.empty()) status_line->copy_tooltip(text.c_str());
	set_active(save_button, !entries.empty());
}

// ------------------------------------------------------------------ reading

void unwatch() {
	if (reader.out() >= 0) Fl::remove_fd(reader.out());
	if (reader.err() >= 0) Fl::remove_fd(reader.err());
}

void check_access(const std::string &errors) {
	partial_access = errors.find("not seeing messages from other users") != std::string::npos ||
	                 errors.find("insufficient permissions") != std::string::npos;
}

void errors_cb(int fd, void *) {
	check_access(reader.errors());
	if (reader.err() < 0) Fl::remove_fd(fd);  // closed: the descriptor is no longer ours
	show_status();
}

void output_cb(int fd, void *);

// run journalctl and watch what it says
void run(const logs::Query &asked) {
	loading = reader.start("journalctl", logs::arguments(asked));
	if (loading) {
		Fl::add_fd(reader.out(), FL_READ, output_cb);
		Fl::add_fd(reader.err(), FL_READ, errors_cb);
	} else if (errno == ENOENT)
		failure = _("The journal can't be read: journalctl is not installed.");
	else
		failure = format(_("The journal can't be read: %s"), std::strerror(errno));
}

// an entry of the second run that the first one already gave
bool repeated(const logs::Entry &entry) {
	for (auto it = entries.rbegin(); it != entries.rend() && it->time >= started; ++it)
		if (it->cursor == entry.cursor) return true;
	return false;
}

void output_cb(int fd, void *) {
	std::vector<std::string> lines;
	const bool more = reader.read_lines(lines);
	const logs::Entry *chosen = chosen_entry();
	const std::string chosen_cursor = chosen ? chosen->cursor : std::string();
	int added = 0, dropped = 0;
	for (const auto &line : lines)
		if (auto entry = logs::parse_entry(line)) {
			if (filter_here && (!logs::matches(entry->message, query.search) || repeated(*entry))) continue;
			// in order of time: journalctl gives the newest first when it searches
			const auto place = std::upper_bound(entries.begin(), entries.end(), entry->time,
			                                    [](std::int64_t t, const logs::Entry &e) { return t < e.time; });
			entries.insert(place, std::move(*entry));
			added++;
		}
	while (static_cast<long>(entries.size()) > query.limit) {
		entries.pop_front();
		dropped++;
	}
	if (added) {
		int row = -1;
		if (!chosen_cursor.empty())
			for (std::size_t i = 0; i < entries.size() && row < 0; i++)
				if (entries[i].cursor == chosen_cursor) row = static_cast<int>(i);
		list->count(static_cast<int>(entries.size()), row, dropped);
		if (!chosen_cursor.empty() && row < 0) show_details();
	}
	if (!more) {
		Fl::remove_fd(fd);
		if (reader.err() >= 0) Fl::remove_fd(reader.err());
		const std::string errors = reader.errors();
		const int status = reader.finish();
		check_access(errors);
		loading = false;
		// journalctl ends with 1 when a search finds nothing, and says nothing
		if (entries.empty() && status != 0) {
			std::string said = logs::printable(errors.substr(0, errors.find('\n')));
			if (!said.empty() && !partial_access) failure = format(_("journalctl said: %s"), said.c_str());
		}
		if (then_follow && failure.empty()) {
			then_follow = false;
			filter_here = true;
			logs::Query next = query;
			next.since = started;
			run(next);
		}
	}
	show_status();
}

// ask journalctl again, from the start
void reload() {
	unwatch();
	reader.stop();
	entries.clear();
	failure.clear();
	partial_access = false;
	list->select_all_rows(0);
	list->count(0, -1, 0);
	then_follow = query.follow && !query.search.empty();
	filter_here = false;
	logs::Query first = query;
	if (then_follow) {
		first.follow = false;
		started = std::chrono::duration_cast<std::chrono::microseconds>(
		              std::chrono::system_clock::now().time_since_epoch())
		              .count();
	}
	run(first);
	show_details();
	show_status();
}

void search_later(void *) {
	if (query.search == search->value()) return;
	query.search = search->value();
	reload();
}

void search_cb(Fl_Widget *, void *) {
	Fl::remove_timeout(search_later);
	if (Fl::event() == FL_KEYBOARD && (Fl::event_key() == FL_Enter || Fl::event_key() == FL_KP_Enter))
		search_later(nullptr);
	else
		Fl::add_timeout(SEARCH_DELAY, search_later);
}

void filter_cb(Fl_Widget *, void *) {
	query.boot = static_cast<logs::Boot>(boot_choice->value());
	const int levels[] = {7, 5, 4, 3};
	query.priority = levels[std::clamp(level_choice->value(), 0, 3)];
	query.source = static_cast<logs::Source>(source_choice->value());
	// there is nothing new to wait for in a boot that is over
	set_active(follow_check, query.boot != logs::Boot::Previous);
	query.follow = follow_check->value() && query.boot != logs::Boot::Previous;
	query.search = search->value();
	Fl::remove_timeout(search_later);
	reload();
}

// ------------------------------------------------------------------ actions

void only_program() {
	const logs::Entry *e = chosen_entry();
	if (!query.program.empty()) query.program.clear();
	else if (e && !e->identifier.empty()) query.program = e->identifier;
	else return;
	reload();
	list->take_focus();
}

void program_cb(Fl_Widget *, void *) { only_program(); }

void copy_selection() {
	if (const logs::Entry *e = chosen_entry()) {
		const std::string text = entry_line(*e);
		Fl::copy(text.c_str(), static_cast<int>(text.size()), 1);
	}
}

void copy_cb(Fl_Widget *, void *) { copy_selection(); }

void save_cb(Fl_Widget *, void *) {
	if (entries.empty()) return;
	// taken now: new messages arrive while the dialog is open
	std::string text;
	for (const auto &e : entries) text += entry_line(e) + "\n";

	Fl_Native_File_Chooser chooser;
	chooser.type(Fl_Native_File_Chooser::BROWSE_SAVE_FILE);
	chooser.options(Fl_Native_File_Chooser::SAVEAS_CONFIRM | Fl_Native_File_Chooser::NEW_FOLDER);
	chooser.title(_("Save the messages shown"));
	// a whole path: the folder of the program is not where one saves
	const char *home = std::getenv("HOME");
	const std::string preset = std::string(home ? home : "") + (home ? "/" : "") + "journal.log";
	chooser.preset_file(preset.c_str());
	if (chooser.show() != 0) return;

	// only the user reads it: logs can carry private things
	const int fd = open(chooser.filename(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
	bool ok = fd >= 0;
	for (std::size_t done = 0; ok && done < text.size();) {
		const ssize_t n = write(fd, text.data() + done, text.size() - done);
		if (n < 0 && errno != EINTR) ok = false;
		else if (n > 0) done += static_cast<std::size_t>(n);
	}
	int error = ok ? 0 : errno;
	if (fd >= 0 && close(fd) != 0 && ok) error = errno;
	if (error) edelib::alert("%s: %s", _("The file could not be saved"), std::strerror(error));
}

void list_cb(Fl_Widget *, void *) {
	if (list->callback_context() == Fl_Table::CONTEXT_CELL) show_details();
}

void close_cb(Fl_Widget *, void *) {
	// Escape in the search field clears it instead of closing
	if (Fl::event() == FL_SHORTCUT && Fl::event_key() == FL_Escape && *search->value()) {
		search->value("");
		search_later(nullptr);
		return;
	}
	win->hide();
}

int shortcuts(int event) {
	if (event != FL_SHORTCUT || Fl::first_window() != win) return 0;
	if (Fl::event_key() == FL_F + 5) {
		reload();
		return 1;
	}
	if (Fl::event_state(FL_CTRL) && Fl::event_key() == 'f') {
		search->take_focus();
		search->insert_position(search->size(), 0);
		return 1;
	}
	return 0;
}

// FLTK's text field keeps the function keys for itself
class Field : public Fl_Input {
public:
	using Fl_Input::Fl_Input;
	int handle(int event) override {
		if (event == FL_KEYBOARD && Fl::event_key() > FL_F && Fl::event_key() <= FL_F_Last) return 0;
		return Fl_Input::handle(event);
	}
};

// ------------------------------------------------------------------ window

void make_window() {
	win = new edelib::Window(WIN_W, WIN_H, _("Logs"));
	win->begin();

	auto *top = new Fl_Group(0, GAP, WIN_W, LINE);
	const int each = (WIN_W - 4 * GAP) / 3, label = 80;
	boot_choice = new Fl_Choice(GAP + label, GAP, each - label, LINE, _("Period:"));
	for (const char *text : {_("This boot"), _("Previous boot"), _("All boots")}) boot_choice->add(text);
	level_choice = new Fl_Choice(2 * GAP + each + label, GAP, each - label, LINE, _("Level:"));
	for (const char *text : {_("All messages"), _("Notices and worse"), _("Warnings and errors"), _("Errors only")})
		level_choice->add(text);
	source_choice = new Fl_Choice(3 * GAP + 2 * each + label, GAP, each - label, LINE, _("From:"));
	for (const char *text : {_("Everything"), _("The system"), _("My session"), _("The kernel")})
		source_choice->add(text);
	for (Fl_Choice *c : {boot_choice, level_choice, source_choice}) {
		c->value(0);
		c->callback(filter_cb);
	}
	top->end();

	const int second = 2 * GAP + LINE;
	auto *row = new Fl_Group(0, second, WIN_W, LINE);
	search = new Field(GAP + label, second, WIN_W - label - 3 * GAP - 230, LINE, _("Search:"));
	search->when(FL_WHEN_CHANGED | FL_WHEN_ENTER_KEY_ALWAYS);
	search->callback(search_cb);
	follow_check = new Fl_Check_Button(WIN_W - GAP - 230, second, 230, LINE, _("F&ollow new messages"));
	follow_check->callback(filter_cb);
	row->resizable(search);
	row->end();

	const int list_y = second + LINE + GAP;
	const int buttons_y = WIN_H - LINE - BUTTON_H - 2;
	const int details_y = buttons_y - GAP - DETAILS_H;
	list = new List(GAP, list_y, WIN_W - 2 * GAP, details_y - GAP - list_y);
	list->callback(list_cb);

	details_text = new Fl_Text_Buffer;
	details = new Fl_Text_Display(GAP, details_y, WIN_W - 2 * GAP, DETAILS_H);
	details->buffer(details_text);
	details->wrap_mode(Fl_Text_Display::WRAP_AT_BOUNDS, 0);

	auto *buttons = new Fl_Group(0, buttons_y, WIN_W, BUTTON_H);
	program_button = new Fl_Button(GAP, buttons_y, 190, BUTTON_H, _("Only this &program"));
	edelib::button_icon(program_button, "view-filter");
	program_button->callback(program_cb);
	auto *space = new Fl_Box(GAP + 190, buttons_y, WIN_W - 190 - 2 * 130 - 3 * GAP, BUTTON_H);
	copy_button = new Fl_Button(WIN_W - 2 * 130 - 2 * GAP, buttons_y, 130, BUTTON_H, _("&Copy"));
	edelib::button_icon(copy_button, "edit-copy");
	copy_button->callback(copy_cb);
	save_button = new Fl_Button(WIN_W - 130 - GAP, buttons_y, 130, BUTTON_H, _("&Save..."));
	edelib::button_icon(save_button, "document-save");
	save_button->callback(save_cb);
	buttons->resizable(space);
	buttons->end();

	status_line = new Fl_Box(GAP, WIN_H - LINE, WIN_W - 2 * GAP, LINE);
	status_line->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);

	win->resizable(list);
	win->size_range(640, 440);
	win->callback(close_cb);
	win->end();
	Fl::add_handler(shortcuts);
}

}  // namespace

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-logs");

	int first = 1;
	Fl::args(argc, argv, first);
	if (first < argc) {
		std::printf("%s", _("Usage: ede-logs\n\nThe messages of the system and of your session.\n"));
		return std::strcmp(argv[first], "--help") == 0 ? 0 : 1;
	}

	edelib::Db db;
	const bool open_db = db.open_default();
	if (open_db) query.limit = db.get_long("logs.max_messages", query.limit);
	query.limit = std::clamp(query.limit, 100L, 100000L);
	h24 = edelib::clock_24_hours(db);

	make_window();
	edelib::window_center_on_screen(win);
	win->show(argc, argv);
	list->take_focus();
	reload();
	const int result = Fl::run();
	reader.stop();
	return result;
}
