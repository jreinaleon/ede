// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// ede-sheet: the spreadsheet of EDE, tables and formulas in CSV files.

#include <edelib/ToolBar.h>
#include <edelib/LocalPath.h>
#include <edelib/MessageBox.h>
#include <edelib/Nls.h>
#include <edelib/Window.h>
#include <edelib/WindowUtils.h>
#include <config.h>

#include "grid.h"
#include "model.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Menu_Bar.H>
#include <FL/Fl_Menu_Button.H>
#include <FL/Fl_Native_File_Chooser.H>
#include <FL/fl_ask.H>

#include <edelib/Ede.h>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <locale>
#include <stdexcept>
#include <string>

namespace {

constexpr int WIN_W = 820, WIN_H = 560, MENU_H = 25, BAR_H = 30, LINE = 24, GAP = 4, NAME_W = 80;

using sheetapp::Area;

sheetapp::Model model;
edelib::Window *win;
Grid *grid;
Fl_Menu_Bar *menu;
Fl_Input *name_box;   // the cell of the cursor; type one to go there
Fl_Input *entry;      // the text of the cell
Fl_Box *status_line;
bool editing = false;
int edit_row = 0, edit_col = 0;
std::string shown_title;

// what was last copied here, to keep the formulas when it is pasted back
struct {
	std::string text;   // as it went to the clipboard
	ede::Table block;
	Area from;
	bool cut = false;
	bool valid = false;
} copied;

std::string format(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
std::string format(const char *fmt, ...) {
	char text[1024];
	va_list ap;
	va_start(ap, fmt);
	std::vsnprintf(text, sizeof(text), fmt, ap);
	va_end(ap);
	return text;
}

std::string cell_name(int row, int col) { return ede::column_name(col) + std::to_string(row + 1); }

// ------------------------------------------------------------------ what is shown

void show_title() {
	std::string name = model.path().empty() ? std::string(_("Untitled"))
	                                        : std::filesystem::path(model.path()).filename().string();
	const std::string title = (model.modified() ? "*" : "") + name + " - " + _("Spreadsheet");
	if (title == shown_title) return;
	shown_title = title;
	win->copy_label(title.c_str());
}

const char *error_words(const std::string &value) {
	if (value == ede::ERR_SYNTAX) return _("The formula is not written correctly.");
	if (value == ede::ERR_NAME) return _("The formula names a function that does not exist.");
	if (value == ede::ERR_REF) return _("The formula refers to a cell that is not there.");
	if (value == ede::ERR_VALUE) return _("The formula calculates with a text.");
	if (value == ede::ERR_DIV) return _("The formula divides by zero.");
	if (value == ede::ERR_CYCLE) return _("The formula depends on its own result.");
	if (value == ede::ERR_NUM) return _("The result is not a number that can be written.");
	return nullptr;
}

// the sum of the selection, or what is wrong with the formula of one cell
void show_status() {
	std::string text;
	const Area a = grid->area();
	if (a.rows() > 1 || a.cols() > 1) {
		double sum = 0, number = 0;
		long count = 0;
		for (int r = a.top; r <= a.bottom && r < model.used_rows(); r++)
			for (int c = a.left; c <= a.right && c < model.used_cols(); c++)
				if (ede::parse_number(model.value(r, c), number)) sum += number, count++;
		if (count)
			text = format(_("Sum: %s    Average: %s    Numbers: %ld"), ede::format_number(sum).c_str(),
			              ede::format_number(sum / count).c_str(), count);
	} else {
		const std::string &typed = model.text(a.top, a.left);
		const char *words = typed.starts_with('=') ? error_words(model.value(a.top, a.left)) : nullptr;
		if (words) text = words;
	}
	if (status_line->label() && text == status_line->label()) return;
	status_line->copy_label(text.c_str());
	status_line->parent()->redraw();
}

// the name and the text of the cell of the cursor
void show_cell() {
	const Area a = grid->area();
	std::string name = cell_name(a.top, a.left);
	if (a.rows() > 1 || a.cols() > 1) name += ":" + cell_name(a.bottom, a.right);
	name_box->value(name.c_str());
	if (!editing) entry->value(model.text(grid->row(), grid->col()).c_str());
	show_status();
}

void changed() {
	grid->refresh();
	show_cell();
	show_title();
}

void too_large() { edelib::alert("%s", _("That does not fit: the sheet would be too large.")); }

// ------------------------------------------------------------------ editing a cell

// "1,5" typed where the decimal mark is a comma is the number 1.5: the file and
// the formulas use the point
std::string typed_number(const std::string &text) {
	static const bool comma = [] {
		try {
			return std::use_facet<std::numpunct<char>>(std::locale("")).decimal_point() == ',';
		} catch (const std::runtime_error &) {
			return false;
		}
	}();
	const std::size_t at = text.find(',');
	if (!comma || at == std::string::npos || text.find('.') != std::string::npos) return text;
	std::string number = text;
	number[at] = '.';
	double value;
	return ede::parse_number(number, value) ? number : text;
}

// what is being typed goes into its cell
void commit() {
	if (!editing) return;
	editing = false;
	// a cell opened and left as it was is not converted
	const std::string text = entry->value();
	if (text != model.text(edit_row, edit_col) && !model.set(edit_row, edit_col, typed_number(text))) too_large();
	changed();
}

void cancel() {
	editing = false;
	show_cell();
	grid->redraw();
}

void begin_edit(bool keep) {
	edit_row = grid->row();
	edit_col = grid->col();
	entry->value(keep ? model.text(edit_row, edit_col).c_str() : "");
	entry->take_focus();
	entry->insert_position(entry->size());
	editing = true;
	grid->redraw();
	// the key that started it is the first one written
	if (!keep) {
		entry->handle(FL_KEYBOARD);
		grid->redraw();
	}
}

class Entry : public Fl_Input {
public:
	using Fl_Input::Fl_Input;
	int handle(int event) override {
		if (event == FL_KEYBOARD) {
			const int key = Fl::event_key();
			const bool shift = Fl::event_state(FL_SHIFT) != 0;
			// FLTK's input would swallow the function keys
			if (key > FL_F && key <= FL_F_Last) return 0;
			int drow = 0, dcol = 0;
			switch (key) {
				case FL_Escape:
					cancel();
					grid->take_focus();
					return 1;
				case FL_Enter:
				case FL_KP_Enter: drow = shift ? -1 : 1; break;
				case FL_Tab: dcol = shift ? -1 : 1; break;
				case FL_Up: drow = -1; break;
				case FL_Down: drow = 1; break;
				default: return Fl_Input::handle(event);
			}
			commit();
			grid->take_focus();
			grid->go(grid->row() + drow, grid->col() + dcol);
			return 1;
		}
		return Fl_Input::handle(event);
	}
};

void entry_changed(Fl_Widget *, void *) {
	if (!editing) {
		editing = true;
		edit_row = grid->row();
		edit_col = grid->col();
	}
	grid->redraw();
}

void go_to(Fl_Widget *, void *) {
	// "B12" or "A1:C3"
	const std::string text = name_box->value();
	auto parse = [](const std::string &s, int &row, int &col) {
		std::size_t i = 0;
		long c = 0, r = 0;
		while (i < s.size() && std::isalpha(static_cast<unsigned char>(s[i])) && i < 3)
			c = c * 26 + (std::toupper(static_cast<unsigned char>(s[i++])) - 'A' + 1);
		const std::size_t digits = i;
		while (i < s.size() && std::isdigit(static_cast<unsigned char>(s[i])) && i - digits < 7)
			r = r * 10 + (s[i++] - '0');
		if (!c || !r || i != s.size() || c > sheetapp::MAX_COLS || r > sheetapp::MAX_ROWS) return false;
		row = static_cast<int>(r) - 1;
		col = static_cast<int>(c) - 1;
		return true;
	};
	const std::size_t colon = text.find(':');
	Area a;
	bool ok = parse(text.substr(0, colon), a.top, a.left);
	a.bottom = a.top;
	a.right = a.left;
	if (ok && colon != std::string::npos) ok = parse(text.substr(colon + 1), a.bottom, a.right);
	grid->take_focus();
	if (ok) {
		if (a.top > a.bottom) std::swap(a.top, a.bottom);
		if (a.left > a.right) std::swap(a.left, a.right);
		grid->select(a);
	} else {
		show_cell();
	}
}

// ------------------------------------------------------------------ the file

bool save_to(const std::string &path) {
	std::string why;
	if (model.save(path, why) != sheetapp::Error::None) {
		edelib::alert("%s\n%s", _("The file could not be saved."), why.c_str());
		return false;
	}
	show_title();
	return true;
}

bool save_as() {
	commit();
	Fl_Native_File_Chooser chooser;
	chooser.type(Fl_Native_File_Chooser::BROWSE_SAVE_FILE);
	chooser.options(Fl_Native_File_Chooser::NEW_FOLDER);
	chooser.title(_("Save the sheet"));
	const std::string filter = std::string(_("CSV files")) + "\t*.csv\n";
	chooser.filter(filter.c_str());
	const std::filesystem::path now(model.path());
	const std::string folder = now.parent_path().string();
	if (!folder.empty()) chooser.directory(folder.c_str());
	const std::string preset = model.path().empty() ? std::string(_("sheet.csv")) : now.filename().string();
	chooser.preset_file(preset.c_str());
	if (chooser.show() != 0) return false;
	std::filesystem::path path(chooser.filename());
	if (path.extension().empty()) path += ".csv";
	std::error_code error;
	// asked here: the chooser does not know of the extension added above
	if (std::filesystem::exists(path, error) &&
	    fl_choice(_("\"%s\" already exists. Replace it?"), _("Cancel"), _("Replace"), nullptr,
	              path.filename().c_str()) != 1)
		return false;
	return save_to(path.string());
}

bool save() {
	commit();
	return model.path().empty() ? save_as() : save_to(model.path());
}

// false: keep the sheet on the screen
bool may_discard() {
	commit();
	if (!model.modified()) return true;
	const int answer = fl_choice("%s", _("Cancel"), _("Save"), _("Discard"),
	                             _("The changes have not been saved."));
	if (answer == 1) return save();
	return answer == 2;
}

void open_path(const std::string &path) {
	std::string why;
	switch (model.load(path, why)) {
		case sheetapp::Error::None:
			copied.valid = false;
			grid->reset();
			changed();
			return;
		case sheetapp::Error::NotAFile: edelib::alert(_("\"%s\" is not a file."), path.c_str()); return;
		case sheetapp::Error::TooLarge:
			edelib::alert(_("\"%s\" is too large to be opened here."), path.c_str());
			return;
		case sheetapp::Error::Binary: edelib::alert(_("\"%s\" is not a CSV file."), path.c_str()); return;
		default: edelib::alert("%s\n%s", _("The file could not be opened."), why.c_str()); return;
	}
}

void new_cb(Fl_Widget *, void *) {
	if (!may_discard()) return;
	model.new_sheet();
	copied.valid = false;
	grid->reset();
	changed();
}

void open_cb(Fl_Widget *, void *) {
	if (!may_discard()) return;
	Fl_Native_File_Chooser chooser;
	chooser.type(Fl_Native_File_Chooser::BROWSE_FILE);
	chooser.title(_("Open a sheet"));
	const std::string filter = std::string(_("CSV files")) + "\t*.csv\n";
	chooser.filter(filter.c_str());
	const std::string folder = std::filesystem::path(model.path()).parent_path().string();
	if (!folder.empty()) chooser.directory(folder.c_str());
	if (chooser.show() != 0) return;
	open_path(chooser.filename());
}

void save_cb(Fl_Widget *, void *) { save(); }
void save_as_cb(Fl_Widget *, void *) { save_as(); }

void quit_cb(Fl_Widget *, void *) {
	// Escape does not close the window
	if (Fl::event() == FL_SHORTCUT && Fl::event_key() == FL_Escape) return;
	if (may_discard()) win->hide();
}

// ------------------------------------------------------------------ the selection

// the selection without the empty rows and columns after the data
Area used_part(Area a) {
	a.bottom = std::max(a.top, std::min(a.bottom, model.used_rows() - 1));
	a.right = std::max(a.left, std::min(a.right, model.used_cols() - 1));
	return a;
}

void copy(bool cut) {
	const Area a = used_part(grid->area());
	if (static_cast<std::size_t>(a.rows()) * static_cast<std::size_t>(a.cols()) > sheetapp::MAX_CELLS) {
		too_large();
		return;
	}
	copied.text = sheetapp::tsv_write(model.block(a, true));
	copied.block = model.block(a, false);
	copied.from = a;
	copied.cut = cut;
	copied.valid = true;
	Fl::copy(copied.text.data(), static_cast<int>(copied.text.size()), 1);
	if (cut) {
		model.clear(a);
		changed();
	}
}

void paste_text(const char *text) {
	commit();
	const std::string given = text ? text : "";
	if (given.empty()) return;
	const Area a = grid->area();
	ede::Table block;
	bool ok;
	int rows, cols;
	if (copied.valid && given == copied.text) {
		block = copied.block;
		rows = static_cast<int>(block.size());
		cols = static_cast<int>(block[0].size());
		// a cut moves the formulas as they are
		ok = model.paste(a, block, a.top - copied.from.top, a.left - copied.from.left, !copied.cut);
	} else {
		block = sheetapp::tsv_parse(given);
		rows = static_cast<int>(block.size());
		cols = 0;
		for (const auto &row : block) cols = std::max(cols, static_cast<int>(row.size()));
		ok = model.paste(a, block);
	}
	if (!ok) {
		too_large();
		return;
	}
	if (rows && cols && (rows > a.rows() || cols > a.cols()))
		grid->select({a.top, a.left, a.top + rows - 1, a.left + cols - 1});
	changed();
}

void undo_or_redo(bool undo) {
	commit();
	Area a;
	if (undo ? model.undo(&a) : model.redo(&a)) {
		copied.cut = false;
		grid->refresh();
		grid->select(a);
		changed();
	}
}

void undo_cb(Fl_Widget *, void *) { undo_or_redo(true); }
void redo_cb(Fl_Widget *, void *) { undo_or_redo(false); }
void cut_cb(Fl_Widget *, void *) { commit(); copy(true); }
void copy_cb(Fl_Widget *, void *) { commit(); copy(false); }
void paste_cb(Fl_Widget *, void *) { Fl::paste(*grid, 1); }

void clear_cells() {
	commit();
	model.clear(grid->area());
	changed();
}
void clear_cb(Fl_Widget *, void *) { clear_cells(); }
void select_all_cb(Fl_Widget *, void *) { commit(); grid->select_all(); }

void fill_cb(Fl_Widget *, void *down) {
	commit();
	Area a = grid->area();
	// one row or column alone takes the one before it
	if (down) {
		if (a.rows() == 1 && a.top > 0) a.top--;
		if (!model.fill_down(a)) too_large();
	} else {
		if (a.cols() == 1 && a.left > 0) a.left--;
		if (!model.fill_right(a)) too_large();
	}
	changed();
}

// as many rows or columns as the selection has
void insert_cb(Fl_Widget *, void *rows) {
	commit();
	const Area a = grid->area();
	const int at = rows ? a.top : a.left, count = rows ? a.rows() : a.cols();
	if (!model.insert(rows != nullptr, at, count)) {
		too_large();
		return;
	}
	if (!rows) grid->columns_inserted(at, count);
	copied.cut = false;
	changed();
}

void delete_cb(Fl_Widget *, void *rows) {
	commit();
	const Area a = grid->area();
	const int at = rows ? a.top : a.left, count = rows ? a.rows() : a.cols();
	model.remove(rows != nullptr, at, count);
	if (!rows) grid->columns_removed(at, count);
	copied.cut = false;
	changed();
}

void *const ROWS = reinterpret_cast<void *>(1);

struct Command {
	const char *label;
	int shortcut;
	Fl_Callback *callback;
	void *data;
	int flags;
};

// built when the program runs, so that it is translated
template <typename Menu> void add_edit_commands(Menu *m, const std::string &prefix) {
	const Command commands[] = {
	    {_("&Undo"), FL_COMMAND + 'z', undo_cb, nullptr, 0},
	    {_("&Redo"), FL_COMMAND + 'y', redo_cb, nullptr, FL_MENU_DIVIDER},
	    {_("Cu&t"), FL_COMMAND + 'x', cut_cb, nullptr, 0},
	    {_("&Copy"), FL_COMMAND + 'c', copy_cb, nullptr, 0},
	    {_("&Paste"), FL_COMMAND + 'v', paste_cb, nullptr, 0},
	    {_("C&lear"), 0, clear_cb, nullptr, 0},
	    {_("Select &All"), FL_COMMAND + 'a', select_all_cb, nullptr, FL_MENU_DIVIDER},
	    {_("Fill &Down"), FL_COMMAND + 'd', fill_cb, ROWS, 0},
	    {_("Fill R&ight"), FL_COMMAND + 'r', fill_cb, nullptr, FL_MENU_DIVIDER},
	    {_("Insert Ro&ws"), 0, insert_cb, ROWS, 0},
	    {_("Insert Colu&mns"), 0, insert_cb, nullptr, 0},
	    {_("Delete Row&s"), 0, delete_cb, ROWS, 0},
	    {_("Delete Colum&ns"), 0, delete_cb, nullptr, 0},
	};
	for (const Command &c : commands) m->add((prefix + c.label).c_str(), c.shortcut, c.callback, c.data, c.flags);
}

void context_menu() {
	Fl_Menu_Button popup(Fl::event_x(), Fl::event_y(), 0, 0);
	popup.type(Fl_Menu_Button::POPUP3);
	add_edit_commands(&popup, "");
	popup.popup();
}

void make_window() {
	win = new edelib::Window(WIN_W, WIN_H);
	win->begin();

	menu = new Fl_Menu_Bar(0, 0, WIN_W, MENU_H);
	const std::string file = std::string(_("&File")) + "/", edit = std::string(_("&Edit")) + "/";
	menu->add((file + _("&New")).c_str(), FL_COMMAND + 'n', new_cb);
	menu->add((file + _("&Open...")).c_str(), FL_COMMAND + 'o', open_cb);
	menu->add((file + _("&Save")).c_str(), FL_COMMAND + 's', save_cb);
	menu->add((file + _("Save &As...")).c_str(), FL_COMMAND + FL_SHIFT + 's', save_as_cb, nullptr, FL_MENU_DIVIDER);
	menu->add((file + _("&Quit")).c_str(), FL_COMMAND + 'q', quit_cb);
	add_edit_commands(menu, edit);

	auto *tools = new edelib::ToolBar(0, MENU_H, WIN_W);
	tools->add("document-new", _("New (Ctrl+N)"), new_cb, nullptr, _("New"));
	tools->add("document-open", _("Open (Ctrl+O)"), open_cb, nullptr, _("Open"));
	tools->add("document-save", _("Save (Ctrl+S)"), save_cb, nullptr, _("Save"));
	tools->gap();
	tools->add("edit-undo", _("Undo (Ctrl+Z)"), undo_cb, nullptr, _("Undo"));
	tools->add("edit-redo", _("Redo (Ctrl+Y)"), redo_cb, nullptr, _("Redo"));
	tools->gap();
	tools->add("edit-cut", _("Cut (Ctrl+X)"), cut_cb, nullptr, _("Cut"));
	tools->add("edit-copy", _("Copy (Ctrl+C)"), copy_cb, nullptr, _("Copy"));
	tools->add("edit-paste", _("Paste (Ctrl+V)"), paste_cb, nullptr, _("Paste"));
	tools->finish();

	const int line_y = MENU_H + edelib::ToolBar::HEIGHT;
	auto *bar = new Fl_Group(0, line_y, WIN_W, BAR_H);
	name_box = new Fl_Input(GAP, line_y + 3, NAME_W, LINE);
	name_box->when(FL_WHEN_ENTER_KEY_ALWAYS);
	name_box->callback(go_to);
	name_box->tooltip(_("The selected cell. Write another and press Enter to go there."));
	entry = new Entry(2 * GAP + NAME_W, line_y + 3, WIN_W - NAME_W - 3 * GAP, LINE);
	entry->when(FL_WHEN_CHANGED);
	entry->callback(entry_changed);
	entry->tooltip(_("What the cell holds. A formula starts with =, as in =SUM(A1:A5)."));
	bar->resizable(entry);
	bar->end();

	const int top = line_y + BAR_H;
	grid = new Grid(0, top, WIN_W, WIN_H - top - LINE, model);
	grid->leaving = commit;
	grid->selected = show_cell;
	grid->edit = begin_edit;
	grid->clear = clear_cells;
	grid->pasted = paste_text;
	grid->context_menu = context_menu;
	grid->typing = []() -> const char * {
		return editing && edit_row == grid->row() && edit_col == grid->col() ? entry->value() : nullptr;
	};

	auto *bottom = new Fl_Group(0, WIN_H - LINE, WIN_W, LINE);
	status_line = new Fl_Box(GAP, WIN_H - LINE, WIN_W - 2 * GAP, LINE);
	status_line->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
	bottom->end();

	win->resizable(grid);
	win->size_range(360, 240);
	win->end();
	win->callback(quit_cb);
}

} // namespace

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-sheet");

	int first = 1;
	Fl::args(argc, argv, first);
	const int given = argc - first;
	const bool help = given > 0 && std::strcmp(argv[first], "--help") == 0;
	if (help || given > 1) {
		std::printf("%s", _("Usage: ede-sheet [FILE]\n\nTables and formulas in CSV files.\n"));
		return help ? 0 : 1;
	}

	make_window();
	edelib::window_center_on_screen(win);
	win->show(1, argv);  // the file is not an option of the window
	grid->take_focus();
	changed();
	if (given) {
		std::error_code error;
		const std::string path = edelib::local_path(argv[first]);
		const std::filesystem::path whole = std::filesystem::absolute(path, error);
		const std::string name = error ? path : whole.string();
		// a file that does not exist yet is made when it is saved
		if (std::filesystem::exists(name, error)) open_path(name);
		else model.set_path(name);
		changed();
	}
	return Fl::run();
}
