// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// ede-notes: the list of notes and the text of the chosen one. A note is saved by itself, a
// moment after it is written and before anything else is done with it.

#include <edelib/Handle.h>
#include <edelib/ToolBar.h>
#include <edelib/Nls.h>
#include <config.h>

#include "notes.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Hold_Browser.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Menu_Bar.H>
#include <FL/Fl_Native_File_Chooser.H>
#include <FL/Fl_Text_Buffer.H>
#include <FL/Fl_Text_Editor.H>
#include <FL/platform.H>

#include <edelib/Ede.h>
#include <edelib/MessageBox.h>
#include <edelib/SingleInstance.h>
#include <edelib/Util.h>
#include <edelib/Window.h>
#include <edelib/WindowUtils.h>

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <string>
#include <unistd.h>
#include <vector>

namespace fs = std::filesystem;
using notes::Note;
using notes::Saved;

namespace {

constexpr double SAVE_AFTER = 1.0;  // seconds without typing

std::unique_ptr<notes::Store> store;
std::vector<Note> all;            // what is listed, with the note being edited
std::vector<std::string> listed;  // the ids of the lines of the list
notes::Draft draft;               // the note being edited
std::optional<Note> deleted;      // the last one deleted

edelib::Window *win;
Fl_Input *search;
Fl_Hold_Browser *list;
Fl_Text_Editor *editor;
std::unique_ptr<Fl_Text_Buffer> buffer;
Fl_Box *status_line;
int signal_pipe[2] = {-1, -1};

void save_later(void *);

// A '@' in a title or a path is not a symbol of FLTK's labels
std::string plain(const std::string &text) {
	std::string out;
	for (char c : text) {
		if (c == '@') out += '@';
		out += c;
	}
	return out;
}

void say(const std::string &text) {
	status_line->copy_label(plain(text).c_str());
	status_line->redraw();
}

std::string date_text(std::time_t when) {
	std::tm tm{};
	localtime_r(&when, &tm);
	char buf[128];
	if (!std::strftime(buf, sizeof buf, "%x %H:%M", &tm)) buf[0] = 0;
	return buf;
}

std::string current_text() {
	const edelib::MallocPtr<char> raw(buffer->text());
	return raw ? raw.get() : "";
}

Note *find(const std::string &id) {
	for (auto &n : all)
		if (n.id == id) return &n;
	return nullptr;
}

std::string line_of(const Note &n) {
	const std::string t = notes::title(n.text);
	return t.empty() ? _("(new note)") : t;
}

// The list as the search leaves it (the editor keeps its note even when it is not there)
void fill_list() {
	const int top = list->topline();
	list->clear();
	listed.clear();
	for (const auto &n : all) {
		if (!notes::matches(n.text, search->value())) continue;
		list->add(line_of(n).c_str());
		listed.push_back(n.id);
		if (n.id == draft.id) list->value(int(listed.size()));
	}
	if (top > 0 && top <= list->size()) list->topline(top);
}

// Saves what is being edited. False if it could not be: it stays in the window.
bool flush() {
	Fl::remove_timeout(save_later);
	const std::string text = current_text(), before = draft.id;
	std::string error;
	const Saved result = store->save(draft, text, error);
	if (result == Saved::Failed) {
		say(std::string(_("The note is not saved: ")) + error);
		return false;
	}
	if (result == Saved::Unchanged) return true;
	if (result == Saved::Copied) {
		// the other text keeps the old file; ours is now a note of its own
		if (Note *n = find(before)) {
			if (auto theirs = store->read(before)) *n = *theirs;
			else n->id = draft.id;
		}
		if (!find(draft.id)) all.insert(all.begin(), Note{draft.id, text, std::time(nullptr)});
		say(_("Another program changed this note, so yours was saved as a new one."));
	} else {
		if (draft.id != before)
			if (Note *n = find(before)) n->id = draft.id;
		if (Note *n = find(draft.id)) {
			n->text = text;
			n->changed = std::time(nullptr);
		}
		say(result == Saved::Removed ? _("Empty notes are not kept.") : _("Saved."));
	}
	fill_list();
	return true;
}

void save_later(void *) { flush(); }

void text_changed(int, int inserted, int removed, int, const char *, void *) {
	if (!inserted && !removed) return;
	Fl::remove_timeout(save_later);
	Fl::add_timeout(SAVE_AFTER, save_later);
	// the title follows what is written
	const std::string text = current_text();
	if (Note *n = find(draft.id)) {
		n->text = text;
		const auto at = std::find(listed.begin(), listed.end(), draft.id);
		if (at != listed.end()) list->text(int(at - listed.begin()) + 1, line_of(*n).c_str());
	}
}

// A new buffer, so that undo never brings back the text of another note
void set_text(const std::string &text) {
	auto next = std::make_unique<Fl_Text_Buffer>();
	next->text(text.c_str());
	next->canUndo(0);
	next->canUndo(1);
	next->add_modify_callback(text_changed, nullptr);
	editor->buffer(next.get());
	buffer = std::move(next); /* the old one goes once the editor shows the new one */
	editor->insert_position(0);
	editor->show_insert_position();
	editor->redraw();
}

// Leaves the note being edited. False if it cannot be saved.
bool leave() {
	if (!flush()) return false;
	// a note with no file does not stay in the list
	if (!draft.known) std::erase_if(all, [](const Note &n) { return n.id == draft.id; });
	return true;
}

void show_note(const std::string &id) {
	const Note *n = find(id);
	if (!n) return;
	draft = {n->id, n->text};
	const std::time_t changed = n->changed;
	set_text(n->text);
	say(std::string(_("Changed: ")) + date_text(changed));
	fill_list();
}

void start_new() {
	draft = {store->new_id(), std::nullopt};
	all.insert(all.begin(), Note{draft.id, "", std::time(nullptr)});
	set_text("");
	say("");
	fill_list();
	editor->take_focus();
}

void new_note() {
	search->value("");
	if (!draft.known && notes::blank(current_text())) {
		fill_list();
		editor->take_focus();
		return;
	}
	if (leave()) start_new();
}

// Reads the directory again, for what other programs did
void rescan() {
	if (Fl::modal() || !flush()) return;
	std::size_t skipped = 0;
	all = store->load(&skipped);
	const Note *n = find(draft.id);
	if (!draft.known) {
		all.insert(all.begin(), Note{draft.id, current_text(), std::time(nullptr)});
	} else if (!n) {
		// deleted elsewhere
		if (all.empty()) start_new();
		else show_note(all.front().id);
		return;
	} else if (n->text != *draft.known) {
		show_note(draft.id);
		return;
	}
	fill_list();
}

void list_cb(Fl_Widget *, void *) {
	const int line = list->value();
	if (line <= 0 || line > int(listed.size())) {
		fill_list();  // a click below the last line keeps the choice
		return;
	}
	const std::string id = listed[line - 1];
	if (id == draft.id) return;
	if (leave()) show_note(id);
	else fill_list();
}

void search_cb(Fl_Widget *, void *) { fill_list(); }

void new_cb(Fl_Widget *, void *) { new_note(); }

void delete_cb(Fl_Widget *, void *) {
	const std::string text = current_text();
	if (!draft.known && notes::blank(text)) return;
	const std::string name = plain(notes::title(text));
	if (!edelib::ask(_("Delete the note \"%s\"?"), name.c_str())) return;
	flush();  // if ours cannot be written, the file holds the previous text
	std::string error;
	if (draft.known && !store->remove(draft.id, error)) {
		edelib::alert(_("Can't delete the note: %s"), plain(error).c_str());
		return;
	}
	Fl::remove_timeout(save_later);
	deleted = Note{draft.id, text, std::time(nullptr)};
	std::erase_if(all, [](const Note &n) { return n.id == draft.id; });
	if (all.empty()) start_new();
	else show_note(all.front().id);
	say(_("Note deleted. It can be restored from the Note menu until Notes is closed."));
}

// Adds a note with this text and shows it
void add_note(const std::string &text) {
	if (!leave()) return;
	const std::string id = store->new_id();
	std::string error;
	if (!store->write(id, text, error)) {
		edelib::alert(_("Can't save the note: %s"), plain(error).c_str());
		if (all.empty()) start_new();
		else show_note(all.front().id);
		return;
	}
	search->value("");
	all.insert(all.begin(), Note{id, text, std::time(nullptr)});
	show_note(id);
}

void restore_cb(Fl_Widget *, void *) {
	if (!deleted) {
		say(_("There is no deleted note to restore."));
		return;
	}
	const std::string text = deleted->text;
	deleted.reset();
	add_note(text);
}

void import_cb(Fl_Widget *, void *) {
	Fl_Native_File_Chooser chooser(Fl_Native_File_Chooser::BROWSE_FILE);
	chooser.title(_("Import a text file"));
	if (chooser.show() != 0) return;
	const auto text = notes::read_text(chooser.filename());
	if (!text || notes::blank(*text)) {
		edelib::alert(_("%s is not a text file of at most 1 MiB with something in it."),
		              plain(chooser.filename()).c_str());
		return;
	}
	add_note(*text);
}

void export_cb(Fl_Widget *, void *) {
	const std::string text = current_text();
	if (notes::blank(text)) {
		say(_("There is nothing to export."));
		return;
	}
	Fl_Native_File_Chooser chooser(Fl_Native_File_Chooser::BROWSE_SAVE_FILE);
	chooser.title(_("Export the note"));
	chooser.options(Fl_Native_File_Chooser::SAVEAS_CONFIRM | Fl_Native_File_Chooser::USE_FILTER_EXT);
	std::string name = notes::title(text);
	std::replace(name.begin(), name.end(), '/', '-');
	name += ".txt";
	chooser.preset_file(name.c_str());
	if (chooser.show() != 0) return;
	std::ofstream out(chooser.filename(), std::ios::binary);
	out << text;
	out.close();
	if (!out) edelib::alert(_("Can't write %s: %s"), plain(chooser.filename()).c_str(), std::strerror(errno));
	else say(std::string(_("Exported to ")) + chooser.filename());
}

void quit_cb(Fl_Widget *, void *) {
	if (!flush() && !edelib::ask(_("The note could not be saved. Close and lose the changes?"))) return;
	Fl::remove_timeout(save_later);
	win->hide();
	while (Fl::first_window()) Fl::first_window()->hide();
}

// The window manager, and Escape, which only empties the search
void close_cb(Fl_Widget *, void *) {
	if (Fl::event() == FL_SHORTCUT && Fl::event_key() == FL_Escape) {
		if (search->size()) {
			search->value("");
			fill_list();
			editor->take_focus();
		}
		return;
	}
	quit_cb(nullptr, nullptr);
}

void undo_cb(Fl_Widget *, void *) { Fl_Text_Editor::kf_undo(0, editor); }
void redo_cb(Fl_Widget *, void *) { Fl_Text_Editor::kf_redo(0, editor); }
void cut_cb(Fl_Widget *, void *) { Fl_Text_Editor::kf_cut(0, editor); }
void copy_cb(Fl_Widget *, void *) { Fl_Text_Editor::kf_copy(0, editor); }
void paste_cb(Fl_Widget *, void *) { Fl_Text_Editor::kf_paste(0, editor); }
void select_all_cb(Fl_Widget *, void *) { Fl_Text_Editor::kf_select_all(0, editor); }
void find_cb(Fl_Widget *, void *) {
	search->take_focus();
	search->insert_position(search->size(), 0);
}

Fl_Menu_Item menu[] = {
	{N_("&Note"), 0, nullptr, nullptr, FL_SUBMENU},
	{N_("&New"), FL_CTRL + 'n', new_cb},
	{N_("&Delete..."), FL_CTRL + 'd', delete_cb},
	{N_("&Restore the deleted note"), 0, restore_cb, nullptr, FL_MENU_DIVIDER},
	{N_("&Import..."), FL_CTRL + 'o', import_cb},
	{N_("&Export..."), FL_CTRL + 'e', export_cb, nullptr, FL_MENU_DIVIDER},
	{N_("&Quit"), FL_CTRL + 'q', quit_cb},
	{nullptr},
	{N_("&Edit"), 0, nullptr, nullptr, FL_SUBMENU},
	{N_("&Undo"), FL_CTRL + 'z', undo_cb},
	{N_("&Redo"), FL_CTRL + FL_SHIFT + 'z', redo_cb, nullptr, FL_MENU_DIVIDER},
	{N_("Cu&t"), FL_CTRL + 'x', cut_cb},
	{N_("&Copy"), FL_CTRL + 'c', copy_cb},
	{N_("&Paste"), FL_CTRL + 'v', paste_cb},
	{N_("Select &all"), FL_CTRL + 'a', select_all_cb, nullptr, FL_MENU_DIVIDER},
	{N_("&Search the notes"), FL_CTRL + 'f', find_cb},
	{nullptr},
	{nullptr}};

// Comes back to the window: another program may have changed the files
class NotesWindow : public edelib::Window {
public:
	using edelib::Window::Window;
	int handle(int event) override {
		const int used = edelib::Window::handle(event);
		if (event == FL_FOCUS && !active_) {
			active_ = true;
			Fl::add_timeout(0, [](void *) { rescan(); });
		}
		if (event == FL_UNFOCUS && active_) {
			active_ = false;
			Fl::add_timeout(0, save_later);
		}
		return used;
	}

private:
	bool active_ = true;
};

void make_window() {
	constexpr int W = 720, H = 460, MH = 25, TB = edelib::ToolBar::HEIGHT, LW = 220, SH = 24;
	constexpr int Y = MH + TB;
	win = new NotesWindow(W, H, _("Notes"));
	auto *bar = new Fl_Menu_Bar(0, 0, W, MH);
	ede_translate_menu(menu);
	bar->menu(menu);

	auto *tools = new edelib::ToolBar(0, MH, W);
	tools->add_text(_("New note"), _("New note (Ctrl+N)"), new_cb, nullptr, "document-new");
	tools->add("edit-delete", _("Delete (Ctrl+D)"), delete_cb, nullptr, _("Delete"));
	tools->gap();
	tools->add("edit-undo", _("Undo (Ctrl+Z)"), undo_cb, nullptr, _("Undo"));
	tools->add("edit-redo", _("Redo (Ctrl+Shift+Z)"), redo_cb, nullptr, _("Redo"));
	tools->gap();
	tools->add("edit-cut", _("Cut (Ctrl+X)"), cut_cb, nullptr, _("Cut"));
	tools->add("edit-copy", _("Copy (Ctrl+C)"), copy_cb, nullptr, _("Copy"));
	tools->add("edit-paste", _("Paste (Ctrl+V)"), paste_cb, nullptr, _("Paste"));
	tools->finish();

	auto *body = new Fl_Group(0, Y, W, H - Y - SH);
	auto *left = new Fl_Group(0, Y, LW, H - Y - SH);
	search = new Fl_Input(70, Y + 4, LW - 74, 25, _("Search:"));
	search->when(FL_WHEN_CHANGED);
	search->callback(search_cb);
	list = new Fl_Hold_Browser(4, Y + 33, LW - 8, H - Y - SH - 33 - 4);
	list->format_char(0);  // a title is never a format
	list->column_char(0);
	list->callback(list_cb);
	left->resizable(list);
	left->end();
	editor = new Fl_Text_Editor(LW, Y + 4, W - LW - 4, H - Y - SH - 6);
	editor->wrap_mode(Fl_Text_Display::WRAP_AT_BOUNDS, 0);
	editor->textfont(FL_HELVETICA);
	editor->textsize(FL_NORMAL_SIZE);
	editor->tooltip(nullptr);
	body->resizable(editor);
	body->end();

	status_line = new Fl_Box(6, H - SH, W - 12, SH);
	status_line->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
	win->end();
	win->resizable(body);
	win->size_range(460, 260);
	win->callback(close_cb);
}

// The session ends: what is written is saved first
void on_signal(int) {
	const char c = 1;
	if (write(signal_pipe[1], &c, 1) < 0) {
	}
}

void watch_signals() {
	if (pipe2(signal_pipe, O_CLOEXEC | O_NONBLOCK) != 0) return;
	Fl::add_fd(signal_pipe[0], FL_READ, [](FL_SOCKET, void *) {
		flush();
		std::exit(0);
	});
	for (int number : {SIGINT, SIGTERM, SIGHUP}) std::signal(number, on_signal);
}

bool asks_new(int argc, const char *const *argv) {
	for (int i = 0; i < argc; i++)
		if (std::strcmp(argv[i], "--new") == 0) return true;
	return false;
}

// argv: the arguments of the later instance, without the program's name
void another_instance(int argc, const char *const *argv, void *) {
	win->show();
	edelib::toplevel_raise("ede-notes");
	if (asks_new(argc, argv)) new_note();
}

void usage() {
	std::printf("%s", _("Usage: ede-notes [--new]\n\n"
	                    "Short notes, saved as they are written. With --new it starts with an\n"
	                    "empty note.\n"));
}

}  // namespace

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-notes");

	for (int i = 1; i < argc; i++) {
		if (std::strcmp(argv[i], "--new") == 0) continue;
		usage();
		return std::strcmp(argv[i], "--help") == 0 ? 0 : 1;
	}
	if (!edelib::single_instance("ede-notes", argc, argv)) return 0;

	const std::string data = edelib::user_data_dir();
	if (data.empty()) {
		std::fprintf(stderr, "%s\n", _("There is no folder for the notes."));
		return 1;
	}
	store = std::make_unique<notes::Store>(fs::path(data) / "ede" / "notes");

	fl_open_display();
	make_window();
	buffer = std::make_unique<Fl_Text_Buffer>();
	editor->buffer(buffer.get());

	std::size_t skipped = 0;
	all = store->load(&skipped);
	if (all.empty() || asks_new(argc - 1, argv + 1)) start_new();
	else show_note(all.front().id);
	if (skipped) say(_("Some files of the notes folder are not text notes and are not listed."));

	edelib::single_instance_callback(another_instance);
	watch_signals();
	edelib::window_center_on_screen(win);
	win->show();
	editor->take_focus();

	const int status = Fl::run();
	editor->buffer(static_cast<Fl_Text_Buffer *>(nullptr));
	delete win;
	buffer.reset();
	return status;
}
