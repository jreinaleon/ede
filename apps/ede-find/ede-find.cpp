// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// ede-find: search for files by name, content and date, over the index of plocate or with
// find on the disk. It only reads: a result is opened with its preferred program.

#include <edelib/ToolBar.h>
#include <edelib/MessageBox.h>
#include <edelib/Nls.h>
#include <edelib/Run.h>
#include <edelib/SizeFormat.h>
#include <edelib/Util.h>
#include <edelib/Window.h>
#include <edelib/WindowUtils.h>
#include <config.h>

#include "find.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Menu_Button.H>
#include <FL/Fl_Native_File_Chooser.H>
#include <FL/Fl_Table_Row.H>
#include <FL/fl_draw.H>

#include <edelib/Ede.h>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <string>
#include <sys/stat.h>
#include <vector>

namespace {

constexpr int WIN_W = 720, WIN_H = 480, GAP = 8, LINE = 26, LABEL_W = 130, BUTTON_W = 120;
// more than this is not a search any more
constexpr std::size_t MAX_RESULTS = 10000;
constexpr const char *INDEX_FILE = "/var/lib/plocate/plocate.db";

std::string format(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
std::string format(const char *fmt, ...) {
	char text[1024];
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

// Fl_Input takes F1..F12 on Wayland; nothing here types them
class Field : public Fl_Input {
public:
	using Fl_Input::Fl_Input;
	int handle(int event) override {
		if (event == FL_KEYBOARD && Fl::event_key() > FL_F && Fl::event_key() <= FL_F_Last) return 0;
		return Fl_Input::handle(event);
	}
};

edelib::Window *win;
Field *name_input, *text_input, *folder_input;
Fl_Choice *type_choice, *age_choice;
Fl_Check_Button *case_check, *hidden_check, *index_check;
Fl_Button *search_button;
Fl_Box *status_line;
Fl_Menu_Button *context_menu;

find::Search search;
std::vector<find::Entry> results;
std::string find_program, plocate_program;
bool from_index = false, full = false;
std::string searched;  // folder of the results

void open_selected();
void set_status(const std::string &text) {
	status_line->copy_label(literal(text).c_str());
	win->redraw();
}

std::string folder_of(const find::Entry &e) {
	const std::string parent = std::filesystem::path(e.path).parent_path().string();
	if (parent == searched) return ".";
	const std::string prefix = searched == "/" ? searched : searched + "/";
	return parent.starts_with(prefix) ? parent.substr(prefix.size()) : parent;
}

std::string name_of(const find::Entry &e) { return std::filesystem::path(e.path).filename().string(); }

std::string date_text(std::int64_t when) {
	const std::time_t t = static_cast<std::time_t>(when);
	std::tm tm{};
	char text[64];
	if (!localtime_r(&t, &tm) || !std::strftime(text, sizeof(text), "%x %H:%M", &tm)) return {};
	return text;
}

// ------------------------------------------------------------------ results

class Table : public Fl_Table_Row {
public:
	enum { NAME, FOLDER, SIZE, DATE, COLUMNS };

	Table(int X, int Y, int W, int H) : Fl_Table_Row(X, Y, W, H) {
		cols(COLUMNS);
		col_header(1);
		col_header_height(LINE);
		col_resize(1);
		type(SELECT_SINGLE);
		end();
		fit();
	}

	void clear_rows() {
		order_ = -1;
		select_all_rows(0);
		rows(0);
		redraw();
	}

	// rows added at the end
	void grow() {
		rows(static_cast<int>(results.size()));
		row_height_all(LINE - 4);
		redraw();
	}

	int selected() {
		for (int r = 0; r < rows(); r++)
			if (row_selected(r)) return r;
		return -1;
	}

	const find::Entry *entry(int row) const {
		if (row < 0 || row >= static_cast<int>(results.size())) return nullptr;
		return &results[std::size_t(row)];
	}

	void choose(int row) {
		select_all_rows(0);
		select_row(row, 1);
		const int visible = std::max(1, (h() - col_header_height()) / (LINE - 4));
		if (row < row_position()) row_position(row);
		else if (row >= row_position() + visible) row_position(row - visible + 1);
		redraw();
	}

	// the chosen row stays chosen
	void sort_by(int column) {
		descending_ = column == order_ && !descending_;
		order_ = column;
		const find::Entry *chosen = entry(selected());
		const std::string path = chosen ? chosen->path : std::string();
		std::stable_sort(results.begin(), results.end(), [&](const find::Entry &a, const find::Entry &b) {
			const find::Entry &x = descending_ ? b : a, &y = descending_ ? a : b;
			switch (order_) {
				case NAME: return fl_utf_strcasecmp(name_of(x).c_str(), name_of(y).c_str()) < 0;
				case FOLDER: return fl_utf_strcasecmp(folder_of(x).c_str(), folder_of(y).c_str()) < 0;
				case SIZE: return (x.folder ? 0 : x.size) < (y.folder ? 0 : y.size);
				default: return x.modified < y.modified;
			}
		});
		select_all_rows(0);
		for (int r = 0; r < rows(); r++)
			if (results[std::size_t(r)].path == path) choose(r);
		redraw();
	}

	void popup() {
		if (entry(selected())) context_menu->popup();
	}

	void resize(int X, int Y, int W, int H) override {
		Fl_Table_Row::resize(X, Y, W, H);
		fit();
	}

	int handle(int event) override {
		if (event == FL_FOCUS || event == FL_UNFOCUS) return 1;
		if (event == FL_KEYBOARD && Fl::focus() == this) {
			const int page = std::max(1, h() / (LINE - 4) - 2);
			int row = selected();
			switch (Fl::event_key()) {
				case FL_Up: row = row - 1; break;
				case FL_Down: row = row + 1; break;
				case FL_Page_Up: row = row - page; break;
				case FL_Page_Down: row = row + page; break;
				case FL_Home: row = 0; break;
				case FL_End: row = rows() - 1; break;
				case FL_Enter:
				case FL_KP_Enter: open_selected(); return 1;
				case FL_Menu: popup(); return 1;
				case FL_F + 10:
					if (!Fl::event_state(FL_SHIFT)) return 0;
					popup();
					return 1;
				default: return 0;
			}
			if (rows() > 0) choose(std::clamp(row, 0, rows() - 1));
			return 1;
		}
		if (event == FL_PUSH) {
			take_focus();
			const int button = Fl::event_button();
			const bool twice = Fl::event_clicks() > 0;
			const int used = Fl_Table_Row::handle(event);
			int R, C;
			ResizeFlag flag;
			const TableContext context = cursor2rowcol(R, C, flag);
			if (context == CONTEXT_CELL) {
				choose(R);
				if (button == FL_RIGHT_MOUSE) popup();
				else if (button == FL_LEFT_MOUSE && twice) {
					Fl::event_clicks(0);
					open_selected();
				}
				return 1;
			}
			if (context == CONTEXT_COL_HEADER && flag == RESIZE_NONE && button == FL_LEFT_MOUSE) sort_by(C);
			return used;
		}
		return Fl_Table_Row::handle(event);
	}

protected:
	void draw_cell(TableContext context, int R, int C, int X, int Y, int W, int H) override {
		static const char *const TITLE[] = {N_("Name"), N_("In folder"), N_("Size"), N_("Modified")};
		const Fl_Align align = C == SIZE ? FL_ALIGN_RIGHT : FL_ALIGN_LEFT;
		if (context == CONTEXT_COL_HEADER) {
			fl_push_clip(X, Y, W, H);
			fl_draw_box(FL_THIN_UP_BOX, X, Y, W, H, FL_BACKGROUND_COLOR);
			fl_color(FL_FOREGROUND_COLOR);
			fl_font(FL_HELVETICA_BOLD, FL_NORMAL_SIZE);
			std::string title = _(TITLE[C]);
			if (C == order_) title += descending_ ? " ▼" : " ▲";
			fl_draw(title.c_str(), X + 4, Y, W - 8, H, align, nullptr, 0);
			fl_pop_clip();
			return;
		}
		const find::Entry *e = entry(R);
		if (context != CONTEXT_CELL || !e) return;
		const bool chosen = row_selected(R);
		const Fl_Color back = chosen ? FL_SELECTION_COLOR : FL_BACKGROUND2_COLOR;
		fl_push_clip(X, Y, W, H);
		fl_color(back);
		fl_rectf(X, Y, W, H);
		fl_font(e->folder ? FL_HELVETICA_BOLD : FL_HELVETICA, FL_NORMAL_SIZE);
		std::string text;
		switch (C) {
			case NAME: text = find::printable(name_of(*e)) + (e->folder ? "/" : ""); break;
			case FOLDER: text = find::printable(folder_of(*e)); break;
			case SIZE: text = e->folder ? "" : edelib::format_size(double(e->size)); break;
			case DATE: text = date_text(e->modified); break;
		}
		fl_color(chosen ? fl_contrast(FL_FOREGROUND_COLOR, back) : FL_FOREGROUND_COLOR);
		// no symbols: names are drawn as they are
		fl_draw(text.c_str(), X + 4, Y, W - 8, H, align, nullptr, 0);
		fl_pop_clip();
	}

private:
	void fit() {
		col_width(SIZE, 80);
		col_width(DATE, 130);
		const int rest = std::max(240, w() - 210 - Fl::scrollbar_size() - 4);
		col_width(NAME, rest / 2);
		col_width(FOLDER, rest - rest / 2);
	}

	int order_ = -1;
	bool descending_ = false;
};

Table *table;

// ------------------------------------------------------------------ searching

std::string home() {
	const char *dir = std::getenv("HOME");
	return dir && *dir ? dir : "/";
}

std::string count_text() {
	return format(_("Results: %zu"), results.size());
}

void finished() {
	search_button->copy_label(_("&Search"));
	std::string text = count_text();
	if (full) text += " · " + std::string(_("too many results: narrow the search"));
	if (from_index && results.empty())
		text += " · " + std::string(_("nothing in the index: untick \"Use the index\" to search the disk"));
	if (search.problems()) {
		if (results.empty() && (search.failed() || from_index))
			text += " · " + find::printable(search.first_problem());
		else
			text += " · " + format(_("places that could not be read: %llu"),
			                       static_cast<unsigned long long>(search.problems()));
	}
	set_status(text);
}

void poll_search(void *) {
	if (!search.running()) return;
	const std::size_t before = results.size();
	const bool done = search.poll(results);
	if (results.size() > MAX_RESULTS) {
		results.resize(MAX_RESULTS);
		full = true;
		search.stop();
	}
	if (results.size() != before) {
		table->grow();
		if (table->selected() < 0) table->choose(0);
	}
	if (done || full) {
		finished();
		return;
	}
	if (results.size() != before) set_status(_("Searching…") + std::string(" ") + count_text());
	Fl::repeat_timeout(0.05, poll_search);
}

void stop_search() {
	Fl::remove_timeout(poll_search);
	if (!search.running()) return;
	search.stop();
	search_button->copy_label(_("&Search"));
	set_status(count_text() + " · " + _("stopped"));
}

// "~" and relative names, as a shell would read them
std::string folder_of_input() {
	std::string text = folder_input->value();
	if (text.empty() || text == "~") return home();
	if (text.starts_with("~/")) text = home() + text.substr(1);
	std::error_code error;
	const auto whole = std::filesystem::absolute(text, error);
	text = (error ? std::filesystem::path(text) : whole).lexically_normal().string();
	while (text.size() > 1 && text.back() == '/') text.pop_back();
	return text;
}

// the index answers only about names
void update_index_check() {
	if (plocate_program.empty() || !*name_input->value() || *text_input->value()) index_check->deactivate();
	else index_check->activate();
}

void start_search() {
	stop_search();
	static const int DAYS[] = {0, 1, 7, 30, 365};
	find::Query query;
	query.name = name_input->value();
	query.text = text_input->value();
	query.folder = folder_of_input();
	query.type = static_cast<find::Type>(std::max(0, type_choice->value()));
	query.days = DAYS[std::clamp(age_choice->value(), 0, 4)];
	query.match_case = case_check->value() != 0;
	query.hidden = hidden_check->value() != 0;
	query.index = index_check->value() && !plocate_program.empty() && find::index_can_answer(query);

	struct stat st;
	if (stat(query.folder.c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) {
		edelib::alert(_("This is not a folder:\n%s"), literal(find::printable(query.folder)).c_str());
		folder_input->take_focus();
		return;
	}
	results.clear();
	table->clear_rows();
	full = false;
	from_index = query.index;
	searched = query.folder;
	const std::string &program = query.index ? plocate_program : find_program;
	if (!search.start(query, program)) {
		set_status(_("The search program cannot be run."));
		return;
	}
	search_button->copy_label(_("&Stop"));
	set_status(_("Searching…"));
	Fl::add_timeout(0.05, poll_search);
}

void search_cb(Fl_Widget *, void *) {
	if (search.running()) stop_search();
	else start_search();
}

// Enter in a field starts again, whatever was running
void enter_cb(Fl_Widget *, void *) { start_search(); }

void changed_cb(Fl_Widget *, void *) {
	update_index_check();
	if (Fl::event() == FL_KEYBOARD && (Fl::event_key() == FL_Enter || Fl::event_key() == FL_KP_Enter)) start_search();
}

void choose_cb(Fl_Widget *, void *) {
	Fl_Native_File_Chooser fc;
	fc.title(_("Choose a folder"));
	fc.type(Fl_Native_File_Chooser::BROWSE_DIRECTORY);
	const std::string from = folder_of_input();
	fc.directory(from.c_str());
	if (fc.show() != 0 || !fc.filename() || !*fc.filename()) return;
	folder_input->value(fc.filename());
}

// ------------------------------------------------------------------ actions

void launch(const char *program, const std::string &path) {
	if (edelib::file_path(program).empty()) {
		edelib::alert(_("The program %s is not installed."), program);
		return;
	}
	edelib::run_async("%s %s", program, edelib::shell_quote(path.c_str()).c_str());
}

// folders in the file manager; files with their preferred program (never run)
void open_selected() {
	const find::Entry *e = table->entry(table->selected());
	if (!e) return;
	launch(e->folder ? "ede-launch" : "xdg-open", e->path);
}

void open_cb(Fl_Widget *, void *) { open_selected(); }

void open_folder_cb(Fl_Widget *, void *) {
	const find::Entry *e = table->entry(table->selected());
	if (e) launch("ede-launch", std::filesystem::path(e->path).parent_path().string());
}

void copy_cb(Fl_Widget *, void *) {
	const find::Entry *e = table->entry(table->selected());
	if (e) Fl::copy(e->path.c_str(), static_cast<int>(e->path.size()), 1);
}

// keys that no widget took
int shortcuts(int event) {
	if (event != FL_SHORTCUT || Fl::modal()) return 0;
	const int key = Fl::event_key();
	if (key == FL_Escape && search.running()) stop_search();
	else if (Fl::event_state(FL_CTRL) && key == 'c' && Fl::focus() == table) copy_cb(nullptr, nullptr);
	else if (Fl::event_state(FL_CTRL) && key == 'l') name_input->take_focus();
	else return 0;
	return 1;
}

// ------------------------------------------------------------------ window

void make_window() {
	win = new edelib::Window(WIN_W, WIN_H, _("Find files"));
	win->begin();
	auto *form = new Fl_Group(0, 0, WIN_W, 4 * (LINE + 4) + GAP);
	const int x = GAP + LABEL_W, w = WIN_W - x - BUTTON_W - 2 * GAP, bx = WIN_W - GAP - BUTTON_W;
	int y = GAP;
	name_input = new Field(x, y, w, LINE, _("&Name:"));
	search_button = new Fl_Button(bx, y, BUTTON_W, LINE, _("&Search"));
	edelib::button_icon(search_button, "edit-find");
	search_button->callback(search_cb);
	y += LINE + 4;
	text_input = new Field(x, y, w, LINE, _("Con&taining text:"));
	y += LINE + 4;
	folder_input = new Field(x, y, w, LINE, _("&Folder:"));
	auto *choose = new Fl_Button(bx, y, BUTTON_W, LINE, _("&Choose..."));
	edelib::button_icon(choose, "folder-open");
	choose->callback(choose_cb);
	y += LINE + 4;
	for (Field *f : {name_input, text_input}) {
		f->when(FL_WHEN_CHANGED | FL_WHEN_ENTER_KEY | FL_WHEN_NOT_CHANGED);
		f->callback(changed_cb);
	}
	folder_input->when(FL_WHEN_ENTER_KEY | FL_WHEN_NOT_CHANGED);
	folder_input->callback(enter_cb);

	type_choice = new Fl_Choice(GAP, y, 160, LINE);
	for (const char *item : {N_("Files and folders"), N_("Only files"), N_("Only folders")}) type_choice->add(_(item));
	type_choice->value(0);
	age_choice = new Fl_Choice(GAP + 160 + GAP, y, 150, LINE);
	for (const char *item : {N_("Any date"), N_("Last day"), N_("Last week"), N_("Last month"), N_("Last year")})
		age_choice->add(_(item));
	age_choice->value(0);
	int cx = GAP + 160 + GAP + 150 + GAP;
	auto check = [&cx, y](int width, const char *title) {
		auto *b = new Fl_Check_Button(cx, y, width, LINE, title);
		cx += width;
		return b;
	};
	case_check = check(110, _("Match c&ase"));
	hidden_check = check(100, _("&Hidden"));
	index_check = check(WIN_W - cx - GAP, _("Use the &index"));
	auto *space = new Fl_Box(x + w - 1, y + LINE, 1, 1);
	form->resizable(space);
	form->end();

	const int top = y + LINE + GAP;
	table = new Table(GAP, top, WIN_W - 2 * GAP, WIN_H - top - LINE - 4);
	status_line = new Fl_Box(GAP, WIN_H - LINE - 2, WIN_W - 2 * GAP, LINE);
	status_line->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);

	context_menu = new Fl_Menu_Button(0, 0, 0, 0);
	context_menu->type(Fl_Menu_Button::POPUP3);
	context_menu->add(_("Open"), 0, open_cb);
	context_menu->add(_("Open containing folder"), 0, open_folder_cb);
	context_menu->add(_("Copy path"), 0, copy_cb);
	context_menu->hide();

	win->resizable(table);
	win->size_range(660, 340);
	win->end();
}

// the index is offered with the date it was made
void set_up_index() {
	static std::string tip;
	struct stat st;
	if (plocate_program.empty() || stat(INDEX_FILE, &st) != 0) {
		plocate_program.clear();
		tip = _("plocate is not installed or has no index yet");
	} else {
		index_check->value(1);
		tip = format(_("Much faster, but only names, as they were on %s"), date_text(st.st_mtime).c_str());
	}
	index_check->tooltip(tip.c_str());
}

}  // namespace

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-find");

	int first = 1;
	Fl::args(argc, argv, first);
	const bool help = first < argc && argv[first][0] == '-';
	if (help || argc - first > 1) {
		std::printf("%s", _("Usage: ede-find [FOLDER]\n\nSearch for files in a folder (the home folder by default).\n"));
		return help && std::strcmp(argv[first], "--help") == 0 ? 0 : 1;
	}

	find_program = edelib::file_path("find");
	plocate_program = edelib::file_path("plocate");
	make_window();
	folder_input->value(first < argc ? argv[first] : home().c_str());
	if (first < argc) folder_input->value(folder_of_input().c_str());
	set_up_index();
	update_index_check();
	edelib::window_center_on_screen(win);
	win->show(1, argv);
	name_input->take_focus();
	Fl::add_handler(shortcuts);
	const int status = Fl::run();
	search.stop();
	return status;
}
