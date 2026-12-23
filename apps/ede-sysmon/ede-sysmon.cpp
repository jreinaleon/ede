// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// ede-sysmon: the processes (end them, change their priority) and how busy the processor, the
// memory, the network and the disks are, all read from /proc.

#include <edelib/ToolBar.h>
#include <edelib/Db.h>
#include <edelib/MessageBox.h>
#include <edelib/Nls.h>
#include <edelib/SingleInstance.h>
#include <edelib/SizeFormat.h>
#include <edelib/Window.h>
#include <edelib/WindowUtils.h>
#include <config.h>

#include "control.h"
#include "proc.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Menu_Button.H>
#include <FL/Fl_Table_Row.H>
#include <FL/Fl_Tabs.H>
#include <FL/fl_draw.H>

#include <edelib/Ede.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <pwd.h>
#include <set>
#include <string>
#include <sys/statvfs.h>
#include <unistd.h>
#include <vector>

namespace {

using Clock = std::chrono::steady_clock;

constexpr int WIN_W = 680, WIN_H = 540, GAP = 8, LINE = 24, BUTTON_H = 28, TAB_H = 24;
constexpr std::size_t HISTORY = 120;  // readings kept in the graphs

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

std::string size_text(double bytes) { return edelib::format_size(bytes); }
std::string rate_text(double bytes) { return edelib::format_size(bytes) + "/s"; }

// ------------------------------------------------------------------ graph

// The last readings as lines. top == 0: the scale follows the largest value.
class Graph : public Fl_Widget {
public:
	Graph(int X, int Y, int W, int H, double top) : Fl_Widget(X, Y, W, H), top_(top) {}

	void add(double first, double second = -1) {
		push(series_[0], first);
		if (second >= 0) push(series_[1], second);
		redraw();
	}

	double scale() const {
		if (top_ > 0) return top_;
		double largest = 1024;
		for (const auto &s : series_)
			for (double v : s) largest = std::max(largest, v);
		return largest;
	}

	void draw() override {
		draw_box(FL_DOWN_BOX, FL_BACKGROUND2_COLOR);
		const int X = x() + 2, Y = y() + 2, W = w() - 4, H = h() - 4;
		if (W < 2 || H < 2) return;
		fl_push_clip(X, Y, W, H);
		fl_color(fl_color_average(FL_FOREGROUND_COLOR, FL_BACKGROUND2_COLOR, 0.15f));
		for (int i = 1; i < 4; i++) fl_xyline(X, Y + H * i / 4, X + W - 1);
		const Fl_Color colors[2] = {fl_rgb_color(40, 110, 200), fl_rgb_color(210, 100, 20)};
		const double top = scale();
		for (int s = 0; s < 2; s++) {
			const auto &values = series_[s];
			if (values.size() < 2) continue;
			fl_color(colors[s]);
			fl_line_style(FL_SOLID, 2);
			fl_begin_line();
			// the newest reading at the right edge
			const std::size_t first = HISTORY - values.size();
			for (std::size_t i = 0; i < values.size(); i++)
				fl_vertex(X + double(W - 1) * double(first + i) / double(HISTORY - 1),
				          Y + (H - 2) - (H - 3) * std::clamp(values[i] / top, 0.0, 1.0));
			fl_end_line();
			fl_line_style(0);
		}
		fl_pop_clip();
	}

private:
	static void push(std::deque<double> &s, double v) {
		s.push_back(v);
		if (s.size() > HISTORY) s.pop_front();
	}

	std::deque<double> series_[2];
	double top_;
};

// One upright bar per processor
class Bars : public Fl_Widget {
public:
	Bars(int X, int Y, int W, int H) : Fl_Widget(X, Y, W, H) {}

	void values(std::vector<double> v) {
		values_ = std::move(v);
		redraw();
	}

	void draw() override {
		draw_box(FL_DOWN_BOX, FL_BACKGROUND2_COLOR);
		if (values_.empty()) return;
		const int X = x() + 2, Y = y() + 2, W = w() - 4, H = h() - 4;
		fl_color(fl_rgb_color(40, 110, 200));
		const int n = static_cast<int>(values_.size());
		for (int i = 0; i < n; i++) {
			const int left = X + W * i / n, right = X + W * (i + 1) / n;
			const int high = static_cast<int>(H * values_[std::size_t(i)] / 100.0 + 0.5);
			fl_rectf(left, Y + H - high, std::max(1, right - left - 1), high);
		}
	}

private:
	std::vector<double> values_;
};

// ------------------------------------------------------------------ table

struct Column {
	const char *title;  // translated when drawn
	int width;          // 0: what the others leave (the first one)
	Fl_Align align;
};

// A list in columns, a row selected at most. The owner gives the text of each cell.
class List : public Fl_Table_Row {
public:
	List(int X, int Y, int W, int H, std::vector<Column> columns)
	    : Fl_Table_Row(X, Y, W, H), columns_(std::move(columns)) {
		cols(static_cast<int>(columns_.size()));
		col_header(1);
		col_header_height(LINE);
		col_resize(1);
		row_height_all(LINE - 2);
		type(SELECT_SINGLE);
		when(FL_WHEN_CHANGED | FL_WHEN_RELEASE);
		end();
		fit();
	}

	void count(int n) {
		rows(n);
		row_height_all(LINE - 2);
		redraw();
	}

	int selected() {
		for (int r = 0; r < rows(); r++)
			if (row_selected(r)) return r;
		return -1;
	}

	void resize(int X, int Y, int W, int H) override {
		Fl_Table_Row::resize(X, Y, W, H);
		fit();
	}

	// the table has the keyboard after a click or with Tab: arrows, pages, Home and End move
	// the chosen row, the rest is for `key`
	int handle(int event) override {
		if (event == FL_FOCUS || event == FL_UNFOCUS) return 1;
		if (event == FL_KEYBOARD && Fl::focus() == this) {
			const int page = std::max(1, h() / (LINE - 2) - 2);
			int row = selected();
			switch (Fl::event_key()) {
				case FL_Up: row = row < 0 ? 0 : row - 1; break;
				case FL_Down: row = row + 1; break;
				case FL_Page_Up: row = row - page; break;
				case FL_Page_Down: row = row + page; break;
				case FL_Home: row = 0; break;
				case FL_End: row = rows() - 1; break;
				default: return key && key() ? 1 : 0;
			}
			if (rows() == 0) return 1;
			choose(std::clamp(row, 0, rows() - 1));
			if (moved) moved();
			return 1;
		}
		if (event == FL_PUSH) take_focus();
		return Fl_Table_Row::handle(event);
	}

	// select a row and bring it into view
	void choose(int row) {
		select_all_rows(0);
		select_row(row, 1);
		const int visible = std::max(1, (h() - col_header_height()) / (LINE - 2));
		if (row < row_position()) row_position(row);
		else if (row >= row_position() + visible) row_position(row - visible + 1);
		redraw();
	}

	std::function<std::string(int, int)> cell;
	std::function<void()> moved;
	std::function<bool()> key;
	int sort_column = -1;  // shown with an arrow
	bool sort_down = false;

protected:
	void draw_cell(TableContext context, int R, int C, int X, int Y, int W, int H) override {
		if (context == CONTEXT_COL_HEADER) {
			fl_push_clip(X, Y, W, H);
			fl_draw_box(FL_THIN_UP_BOX, X, Y, W, H, FL_BACKGROUND_COLOR);
			fl_color(FL_FOREGROUND_COLOR);
			fl_font(FL_HELVETICA_BOLD, FL_NORMAL_SIZE);
			const Column &column = columns_[std::size_t(C)];
			fl_draw(_(column.title), X + 4, Y, W - 8, H, column.align);
			if (C == sort_column)
				fl_draw(sort_down ? "@-32>" : "@-38>", column.align == FL_ALIGN_LEFT ? X + W - 16 : X + 2, Y, 14, H,
				        FL_ALIGN_CENTER);
			fl_pop_clip();
		} else if (context == CONTEXT_CELL && cell && C < cols()) {
			const bool chosen = row_selected(R);
			const Fl_Color back = chosen ? FL_SELECTION_COLOR : FL_BACKGROUND2_COLOR;
			fl_push_clip(X, Y, W, H);
			fl_color(back);
			fl_rectf(X, Y, W, H);
			fl_color(chosen ? fl_contrast(FL_FOREGROUND_COLOR, back) : FL_FOREGROUND_COLOR);
			fl_font(FL_HELVETICA, FL_NORMAL_SIZE);
			// no symbols: names of programs and folders are drawn as they are
			fl_draw(cell(R, C).c_str(), X + 4, Y, W - 8, H, columns_[std::size_t(C)].align, nullptr, 0);
			fl_pop_clip();
		}
	}

private:
	void fit() {
		int used = 0;
		for (std::size_t i = 1; i < columns_.size(); i++) {
			col_width(static_cast<int>(i), columns_[i].width);
			used += columns_[i].width;
		}
		col_width(0, std::max(120, w() - used - Fl::scrollbar_size() - 4));
	}

	std::vector<Column> columns_;
};

// ------------------------------------------------------------------ state

enum { NAME, PID, USER, CPU, MEMORY, PRIORITY, STATE };

struct Row {
	sysmon::Process process;
	std::string user;
	double cpu = 0;
};

struct Filesystem {
	std::string dir, device, type, size, used, free, percent;
};

edelib::Window *win;
Fl_Tabs *tabs;
Fl_Group *process_page, *resource_page, *disk_page;
Fl_Input *search;
Fl_Check_Button *mine_check;
List *process_list, *disk_list;
Fl_Box *command_line, *status_line;
Fl_Button *end_button, *kill_button;
Fl_Menu_Button *priority_button, *context_menu;
Fl_Box *cpu_title, *memory_title, *network_title, *disk_title;
Graph *cpu_graph, *memory_graph, *network_graph, *disk_graph;
Bars *cpu_bars;

double interval = 2.0;
std::vector<Row> rows_shown;
int process_total = 0;
int sort_by = CPU;
bool sort_down = true;
int chosen_pid = 0;  // the selection survives the readings
std::uint64_t chosen_started = 0;

std::map<std::pair<int, std::uint64_t>, std::uint64_t> old_ticks;
Clock::time_point old_process_time, old_time;
std::vector<sysmon::CpuTimes> old_cpu;
std::vector<sysmon::Counter> old_net, old_disks;
std::vector<Filesystem> filesystems;
int processors = 1;

double seconds_since(Clock::time_point t, Clock::time_point now) {
	return std::chrono::duration<double>(now - t).count();
}

const std::string &user_name(unsigned uid) {
	static std::map<unsigned, std::string> names;
	auto it = names.find(uid);
	if (it == names.end()) {
		struct passwd entry, *found = nullptr;
		char buffer[4096];
		getpwuid_r(uid, &entry, buffer, sizeof(buffer), &found);
		it = names.emplace(uid, found ? std::string(found->pw_name) : std::to_string(uid)).first;
	}
	return it->second;
}

const char *state_text(char state) {
	switch (state) {
		case 'R': return _("Running");
		case 'S': return _("Sleeping");
		case 'D': return _("Waiting for disk");
		case 'T':
		case 't': return _("Stopped");
		case 'Z': return _("Zombie");
		case 'I': return _("Idle");
		default: return "?";
	}
}

// ------------------------------------------------------------------ processes

Row *chosen_row() {
	const int r = process_list->selected();
	return r >= 0 && r < static_cast<int>(rows_shown.size()) ? &rows_shown[std::size_t(r)] : nullptr;
}

void show_selection() {
	const Row *row = chosen_row();
	chosen_pid = row ? row->process.pid : 0;
	chosen_started = row ? row->process.started : 0;
	for (Fl_Widget *w : {static_cast<Fl_Widget *>(end_button), static_cast<Fl_Widget *>(kill_button),
	                     static_cast<Fl_Widget *>(priority_button)}) {
		if (row) w->activate();
		else w->deactivate();
	}
	std::string text;
	if (row) text = row->process.command.empty() ? row->process.name : row->process.command;
	set_label(command_line, text);
}

bool before(const Row &a, const Row &b) {
	auto order = [](const Row &l, const Row &r) {
		switch (sort_by) {
			case NAME: return strcasecmp(l.process.name.c_str(), r.process.name.c_str()) < 0;
			case USER: return l.user < r.user;
			case CPU: return l.cpu < r.cpu;
			case MEMORY: return l.process.memory < r.process.memory;
			case PRIORITY: return l.process.nice < r.process.nice;
			case STATE: return std::strcmp(state_text(l.process.state), state_text(r.process.state)) < 0;
			default: return l.process.pid < r.process.pid;
		}
	};
	if (order(a, b)) return !sort_down;
	if (order(b, a)) return sort_down;
	return a.process.pid < b.process.pid;  // equal rows keep their place
}

std::string lower(std::string text) {
	for (char &c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	return text;
}

void read_processes() {
	const auto now = Clock::now();
	const double seconds = seconds_since(old_process_time, now);
	const long ticks = sysconf(_SC_CLK_TCK);
	const std::string wanted = lower(search->value());
	const bool mine = mine_check->value();
	const unsigned me = getuid();

	std::map<std::pair<int, std::uint64_t>, std::uint64_t> seen;
	rows_shown.clear();
	auto all = sysmon::list_processes("/proc");
	process_total = static_cast<int>(all.size());
	for (auto &p : all) {
		const auto key = std::make_pair(p.pid, p.started);
		seen[key] = p.ticks;
		if (mine && p.uid != me) continue;
		if (!wanted.empty() && lower(p.name).find(wanted) == std::string::npos &&
		    lower(p.command).find(wanted) == std::string::npos && std::to_string(p.pid) != wanted)
			continue;
		Row row;
		const auto old = old_ticks.find(key);
		if (old != old_ticks.end()) row.cpu = sysmon::process_percent(old->second, p.ticks, seconds, ticks, processors);
		row.user = user_name(p.uid);
		row.process = std::move(p);
		rows_shown.push_back(std::move(row));
	}
	old_ticks = std::move(seen);
	old_process_time = now;
}

// sort and draw what was read, keeping the chosen process selected
void show_processes() {
	std::sort(rows_shown.begin(), rows_shown.end(), before);
	const int top = process_list->row_position();
	process_list->select_all_rows(0);
	process_list->count(static_cast<int>(rows_shown.size()));
	for (std::size_t i = 0; i < rows_shown.size(); i++)
		if (rows_shown[i].process.pid == chosen_pid && rows_shown[i].process.started == chosen_started)
			process_list->select_row(static_cast<int>(i), 1);
	if (!rows_shown.empty()) process_list->row_position(std::min(top, static_cast<int>(rows_shown.size()) - 1));
	process_list->sort_column = sort_by;
	process_list->sort_down = sort_down;
	show_selection();
}

void refresh_processes() {
	read_processes();
	show_processes();
}

// the list again after a change of the filter: no new reading of the processor times
void filter_cb(Fl_Widget *, void *) { refresh_processes(); }

std::string process_text(int r, int c) {
	if (r < 0 || r >= static_cast<int>(rows_shown.size())) return {};
	const Row &row = rows_shown[std::size_t(r)];
	switch (c) {
		case NAME: return row.process.name;
		case PID: return std::to_string(row.process.pid);
		case USER: return row.user;
		case CPU: return format("%.1f %%", row.cpu);
		case MEMORY: return row.process.memory ? size_text(double(row.process.memory)) : "-";
		case PRIORITY: return std::to_string(row.process.nice);
		case STATE: return state_text(row.process.state);
		default: return {};
	}
}

int ask(const std::string &text, const char *yes) {
	edelib::MessageBox box;
	box.set_text(literal(text).c_str());
	box.set_theme_icon(MSGBOX_ICON_WARNING);
	box.add_button(_("&Cancel"), edelib::MSGBOX_BUTTON_RETURN);
	box.add_button(yes);
	return box.run() == 1;
}

void report(int error) {
	if (error == 0 || error == ESRCH) return;  // gone is what was asked, or the list shows it
	if (error == EPERM || error == EACCES)
		edelib::alert("%s", _("You don't have permission to do this."));
	else
		edelib::alert("%s", std::strerror(error));
}

void finish(int signal) {
	const Row *row = chosen_row();
	if (!row) return;
	// copied: the list changes while the question is open
	const int pid = row->process.pid;
	const std::uint64_t started = row->process.started;
	const std::string name = row->process.name;
	const bool force = signal == SIGKILL;
	const std::string question =
	    format(force ? _("Force \"%s\" (process %d) to end?\nWhat it has not saved is lost.")
	                 : _("Ask \"%s\" (process %d) to end?\nWhat it has not saved may be lost."),
	           name.c_str(), pid);
	if (!ask(question, force ? _("&Force end") : _("&End"))) return;
	report(sysmon::send_signal(pid, started, signal));
	refresh_processes();
}

void end_cb(Fl_Widget *, void *) { finish(SIGTERM); }
void kill_cb(Fl_Widget *, void *) { finish(SIGKILL); }

void priority_cb(Fl_Widget *, void *nice) {
	const Row *row = chosen_row();
	if (!row) return;
	report(sysmon::set_priority(row->process.pid, row->process.started, static_cast<int>(fl_intptr_t(nice))));
	refresh_processes();
}

const struct {
	const char *label;
	int nice;
} PRIORITIES[] = {{N_("Very high"), -10}, {N_("High"), -5}, {N_("Normal"), 0}, {N_("Low"), 10}, {N_("Very low"), 19}};

bool list_key() {
	if (Fl::event_key() == FL_Delete) {
		finish(Fl::event_state(FL_SHIFT) ? SIGKILL : SIGTERM);
		return true;
	}
	if (Fl::event_key() == FL_Menu || (Fl::event_key() == FL_F + 10 && Fl::event_state(FL_SHIFT))) {
		if (chosen_row()) context_menu->popup();
		return true;
	}
	return false;
}

void list_cb(Fl_Widget *, void *) {
	const auto context = process_list->callback_context();
	if (context == Fl_Table::CONTEXT_COL_HEADER && Fl::event() == FL_RELEASE && Fl::event_button() == FL_LEFT_MOUSE) {
		const int column = process_list->callback_col();
		if (column == sort_by)
			sort_down = !sort_down;
		else {
			sort_by = column;
			sort_down = column == CPU || column == MEMORY;  // the heaviest first
		}
		show_processes();
		return;
	}
	if (context == Fl_Table::CONTEXT_CELL && Fl::event() == FL_PUSH && Fl::event_button() == FL_RIGHT_MOUSE) {
		process_list->choose(process_list->callback_row());
		show_selection();
		context_menu->popup();
		return;
	}
	show_selection();
}

// ------------------------------------------------------------------ resources

void read_resources() {
	const auto now = Clock::now();
	const double seconds = seconds_since(old_time, now);

	const auto cpu = sysmon::parse_stat(sysmon::read_file("/proc/stat"));
	if (!cpu.empty() && cpu.size() == old_cpu.size()) {
		const double total = sysmon::busy_percent(old_cpu[0], cpu[0]);
		std::vector<double> each;
		for (std::size_t i = 1; i < cpu.size(); i++) each.push_back(sysmon::busy_percent(old_cpu[i], cpu[i]));
		cpu_graph->add(total);
		cpu_bars->values(std::move(each));
		set_label(cpu_title, format(_("Processor: %.0f %%"), total));
	}
	if (cpu.size() > 1) processors = static_cast<int>(cpu.size()) - 1;
	old_cpu = cpu;

	const auto memory = sysmon::parse_meminfo(sysmon::read_file("/proc/meminfo"));
	if (memory.total) {
		const std::uint64_t used = memory.total - std::min(memory.available, memory.total);
		const std::uint64_t swapped = memory.swap_total - std::min(memory.swap_free, memory.swap_total);
		memory_graph->add(100.0 * double(used) / double(memory.total),
		                  memory.swap_total ? 100.0 * double(swapped) / double(memory.swap_total) : 0);
		std::string text = format(_("Memory (blue): %s of %s"), size_text(double(used)).c_str(),
		                          size_text(double(memory.total)).c_str());
		text += "    ";
		text += memory.swap_total ? format(_("Swap (orange): %s of %s"), size_text(double(swapped)).c_str(),
		                                   size_text(double(memory.swap_total)).c_str())
		                          : std::string(_("No swap"));
		set_label(memory_title, text);
	}

	// the sum of what moved in each interface or disk that was there before
	auto moved = [seconds](const std::vector<sysmon::Counter> &old, const std::vector<sysmon::Counter> &current) {
		std::pair<double, double> sum{0, 0};
		for (const auto &c : current)
			for (const auto &o : old)
				if (o.name == c.name) {
					sum.first += sysmon::rate(o.in, c.in, seconds);
					sum.second += sysmon::rate(o.out, c.out, seconds);
				}
		return sum;
	};
	const bool first = old_time == Clock::time_point{};

	const auto net = sysmon::parse_net_dev(sysmon::read_file("/proc/net/dev"));
	const auto traffic = moved(old_net, net);
	if (!first) network_graph->add(traffic.first, traffic.second);
	set_label(network_title, format(_("Network: receiving %s (blue), sending %s (orange). Scale: %s"),
	                                rate_text(traffic.first).c_str(), rate_text(traffic.second).c_str(),
	                                rate_text(network_graph->scale()).c_str()));
	old_net = net;

	const auto disks = sysmon::whole_disks(sysmon::parse_diskstats(sysmon::read_file("/proc/diskstats")), "/sys/block");
	const auto io = moved(old_disks, disks);
	if (!first) disk_graph->add(io.first, io.second);
	set_label(disk_title, format(_("Disks: reading %s (blue), writing %s (orange). Scale: %s"),
	                             rate_text(io.first).c_str(), rate_text(io.second).c_str(),
	                             rate_text(disk_graph->scale()).c_str()));
	old_disks = disks;
	old_time = now;
}

// The size of a network filesystem is not asked: with the server away it would stop the window
bool is_network(const std::string &type) {
	return type == "nfs" || type == "nfs4" || type == "cifs" || type == "smb3" || type == "fuse.sshfs";
}

void read_filesystems() {
	std::set<std::string> seen;  // the same device mounted twice is shown once
	std::vector<Filesystem> found;
	for (const auto &m : sysmon::parse_mounts(sysmon::read_file("/proc/self/mounts"))) {
		const bool network = is_network(m.type);
		if (m.type == "squashfs" || (!network && !m.device.starts_with("/dev/") && m.type != "zfs")) continue;
		if (!seen.insert(m.device).second) continue;
		Filesystem f{m.dir, m.device, m.type};
		struct statvfs info;
		if (!network && statvfs(m.dir.c_str(), &info) == 0 && info.f_blocks) {
			const double unit = double(info.f_frsize);
			const double size = double(info.f_blocks) * unit, available = double(info.f_bavail) * unit;
			const double used = double(info.f_blocks - info.f_bfree) * unit;
			f.size = size_text(size);
			f.used = size_text(used);
			f.free = size_text(available);
			// as df: of what a user can fill
			f.percent = format("%.0f %%", used + available > 0 ? 100.0 * used / (used + available) : 0.0);
		}
		found.push_back(std::move(f));
	}
	filesystems = std::move(found);
	disk_list->count(static_cast<int>(filesystems.size()));
}

std::string disk_text(int r, int c) {
	if (r < 0 || r >= static_cast<int>(filesystems.size())) return {};
	const Filesystem &f = filesystems[std::size_t(r)];
	const std::string *field[] = {&f.dir, &f.device, &f.type, &f.size, &f.used, &f.free, &f.percent};
	return c >= 0 && c < 7 ? *field[c] : std::string();
}

// ------------------------------------------------------------------ window

void refresh() {
	read_resources();
	if (tabs->value() == process_page) {
		refresh_processes();
		set_label(status_line, format(_("Processes: %d (%d shown)"), process_total,
		                              static_cast<int>(rows_shown.size())));
	} else
		set_label(status_line, "");
	if (tabs->value() == disk_page) read_filesystems();
}

void tick(void *) {
	refresh();
	Fl::repeat_timeout(interval, tick);
}

void tabs_cb(Fl_Widget *, void *) {
	if (tabs->value() == disk_page) read_filesystems();
	if (tabs->value() == process_page) refresh_processes();
}

void close_cb(Fl_Widget *, void *) {
	// Escape in the search field clears it instead of closing
	if (Fl::event() == FL_SHORTCUT && Fl::event_key() == FL_Escape && *search->value()) {
		search->value("");
		refresh_processes();
		return;
	}
	win->hide();
}

Fl_Box *title_box(int X, int Y, int W) {
	auto *box = new Fl_Box(X, Y, W, LINE);
	box->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
	return box;
}

void make_processes(int y, int h) {
	process_page = new Fl_Group(0, y, WIN_W, h, _("Processes"));
	const int top = y + GAP;
	search = new Fl_Input(80, top, WIN_W - 80 - 220, LINE, _("Search:"));
	search->when(FL_WHEN_CHANGED);
	search->callback(filter_cb);
	mine_check = new Fl_Check_Button(WIN_W - 210, top, 202, LINE, _("Only &my processes"));
	mine_check->value(1);
	mine_check->callback(filter_cb);

	const int list_y = top + LINE + GAP, bottom = y + h - BUTTON_H - GAP;
	process_list = new List(GAP, list_y, WIN_W - 2 * GAP, bottom - LINE - GAP - list_y,
	                        {{N_("Name"), 0, FL_ALIGN_LEFT},
	                         {N_("PID"), 64, FL_ALIGN_RIGHT},
	                         {N_("User"), 90, FL_ALIGN_LEFT},
	                         {N_("CPU"), 70, FL_ALIGN_RIGHT},
	                         {N_("Memory"), 90, FL_ALIGN_RIGHT},
	                         {N_("Nice"), 50, FL_ALIGN_RIGHT},
	                         {N_("State"), 100, FL_ALIGN_LEFT}});
	process_list->cell = process_text;
	process_list->callback(list_cb);
	process_list->moved = show_selection;
	process_list->key = list_key;
	command_line = title_box(GAP, bottom - LINE - GAP / 2, WIN_W - 2 * GAP);

	auto *buttons = new Fl_Group(0, bottom, WIN_W, BUTTON_H);
	priority_button = new Fl_Menu_Button(GAP, bottom, 140, BUTTON_H, _("&Priority"));
	for (const auto &p : PRIORITIES)
		priority_button->add(_(p.label), 0, priority_cb, reinterpret_cast<void *>(fl_intptr_t(p.nice)));
	auto *space = new Fl_Box(160, bottom, WIN_W - 450, BUTTON_H);
	end_button = new Fl_Button(WIN_W - 2 * 130 - 2 * GAP, bottom, 130, BUTTON_H, _("&End"));
	edelib::button_icon(end_button, "process-stop");
	end_button->callback(end_cb);
	kill_button = new Fl_Button(WIN_W - 130 - GAP, bottom, 130, BUTTON_H, _("&Force end"));
	edelib::button_icon(kill_button, "window-close");
	kill_button->callback(kill_cb);
	buttons->resizable(space);
	buttons->end();

	// the same actions on the right button and, with the keyboard, on the Menu key
	context_menu = new Fl_Menu_Button(0, 0, 0, 0);
	context_menu->type(Fl_Menu_Button::POPUP3);
	context_menu->add(_("End"), FL_Delete, end_cb);
	context_menu->add(_("Force end"), FL_SHIFT + FL_Delete, kill_cb);
	for (const auto &p : PRIORITIES) {
		const std::string item = std::string(_("Priority")) + "/" + _(p.label);
		context_menu->add(item.c_str(), 0, priority_cb, reinterpret_cast<void *>(fl_intptr_t(p.nice)));
	}
	context_menu->hide();
	process_page->resizable(process_list);
	process_page->end();
}

void make_resources(int y, int h) {
	resource_page = new Fl_Group(0, y, WIN_W, h, _("Resources"));
	const int each = (h - GAP) / 3, inner = WIN_W - 2 * GAP;
	for (int i = 0; i < 3; i++) {
		const int top = y + GAP + i * each;
		auto *part = new Fl_Group(0, top, WIN_W, each);
		Fl_Box *title = title_box(GAP, top, inner);
		const int gy = top + LINE, gh = each - LINE - GAP / 2;
		Graph *graph;
		if (i == 0) {
			constexpr int BARS_W = 150;
			graph = new Graph(GAP, gy, inner - BARS_W - GAP, gh, 100);
			cpu_bars = new Bars(WIN_W - GAP - BARS_W, gy, BARS_W, gh);
			cpu_title = title;
			cpu_graph = graph;
		} else {
			graph = new Graph(GAP, gy, inner, gh, i == 1 ? 100 : 0);
			(i == 1 ? memory_title : network_title) = title;
			(i == 1 ? memory_graph : network_graph) = graph;
		}
		part->resizable(graph);
		part->end();
	}
	resource_page->end();
}

void make_disks(int y, int h) {
	disk_page = new Fl_Group(0, y, WIN_W, h, _("Disks"));
	disk_title = title_box(GAP, y + GAP, WIN_W - 2 * GAP);
	disk_graph = new Graph(GAP, y + GAP + LINE, WIN_W - 2 * GAP, 130, 0);
	const int top = y + GAP + LINE + 130 + GAP;
	disk_list = new List(GAP, top, WIN_W - 2 * GAP, y + h - top,
	                     {{N_("Folder"), 0, FL_ALIGN_LEFT},
	                      {N_("Device"), 110, FL_ALIGN_LEFT},
	                      {N_("Type"), 60, FL_ALIGN_LEFT},
	                      {N_("Size"), 80, FL_ALIGN_RIGHT},
	                      {N_("Used"), 80, FL_ALIGN_RIGHT},
	                      {N_("Free"), 80, FL_ALIGN_RIGHT},
	                      {N_("Use"), 50, FL_ALIGN_RIGHT}});
	disk_list->cell = disk_text;
	disk_page->resizable(disk_list);
	disk_page->end();
}

void make_window() {
	win = new edelib::Window(WIN_W, WIN_H, _("System monitor"));
	win->begin();
	tabs = new Fl_Tabs(0, GAP, WIN_W, WIN_H - GAP - LINE);
	const int y = GAP + TAB_H, h = WIN_H - y - LINE;
	make_processes(y, h);
	make_resources(y, h);
	make_disks(y, h);
	tabs->end();
	tabs->callback(tabs_cb);
	status_line = title_box(GAP, WIN_H - LINE, WIN_W - 2 * GAP);
	win->resizable(tabs);
	win->size_range(560, 420);
	win->callback(close_cb);
	win->end();
}

}  // namespace

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-sysmon");

	int first = 1;
	Fl::args(argc, argv, first);
	if (first < argc) {
		std::printf("%s", _("Usage: ede-sysmon\n\nProcesses, processor, memory, network and disks.\n"));
		return std::strcmp(argv[first], "--help") == 0 ? 0 : 1;
	}
	if (!edelib::single_instance("ede-sysmon", argc, argv)) return 0;

	edelib::Db db;
	long ms = 2000;
	if (db.open_default()) ms = db.get_long("sysmon.interval_ms", ms);
	interval = double(std::clamp(ms, 500L, 60000L)) / 1000.0;

	make_window();
	show_selection();
	// a first reading to compare with, and soon another so that the window is not empty
	refresh();
	edelib::window_center_on_screen(win);
	win->show(argc, argv);
	Fl::add_timeout(0.5, tick);
	return Fl::run();
}
