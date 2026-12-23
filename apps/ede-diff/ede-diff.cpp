// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// ede-diff: two text files side by side with their differences, a front end of diff.

#include <edelib/ToolBar.h>
#include <edelib/Child.h>
#include <edelib/LocalPath.h>
#include <edelib/MessageBox.h>
#include <edelib/Nls.h>
#include <edelib/Window.h>
#include <edelib/WindowUtils.h>
#include <config.h>

#include "diff.h"
#include "view.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Native_File_Chooser.H>
#include <FL/fl_draw.H>

#include <edelib/Ede.h>

#include <cerrno>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <string>
#include <unistd.h>

namespace {

constexpr int WIN_W = 860, WIN_H = 600, GAP = 8, LINE = 24, BUTTON_H = 28, OPEN_W = 100;
constexpr double POLL = 0.02;  // while diff runs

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

void set_label(Fl_Widget *w, const std::string &text) {
	const std::string shown = literal(text);
	if (w->label() && shown == w->label()) return;
	w->copy_label(shown.c_str());
	if (w->parent()) w->parent()->redraw();
}

void set_active(Fl_Widget *w, bool active) {
	if (active) w->activate();
	else w->deactivate();
}

// ------------------------------------------------------------------ state

std::string paths[2];  // whole paths; empty: not chosen
ediff::File files[2];
edelib::Child child;
std::string outcome;    // what the comparison found
std::string notes;      // what the colours don't show
bool can_patch = false;

edelib::Window *win;
DiffView *view;
Fl_Box *name_box[2];
Fl_Button *previous_button, *next_button, *swap_button, *reload_button, *patch_button;
Fl_Check_Button *space_check, *case_check;
Fl_Box *status_line;

ediff::Options options() { return {space_check->value() != 0, case_check->value() != 0}; }

void show_status() {
	std::string text = outcome;
	if (view->differences() > 0 && view->current() >= 0)
		text = format(_("Difference %d of %d."), view->current() + 1, view->differences());
	if (!notes.empty()) text += " " + notes;
	set_label(status_line, text);
	status_line->tooltip(nullptr);
	if (!text.empty()) status_line->copy_tooltip(text.c_str());
	const bool several = view->differences() > 0;
	set_active(previous_button, several);
	set_active(next_button, several);
	set_active(patch_button, can_patch);
	set_active(swap_button, !paths[0].empty() || !paths[1].empty());
	set_active(reload_button, !paths[0].empty() && !paths[1].empty());
}

void show_names() {
	for (int side = 0; side < 2; side++) {
		const std::string &path = paths[side];
		std::string shown = path.empty() ? std::string(side == 0 ? _("First file") : _("Second file")) : path;
		// the end of a long path says more than its start
		fl_font(name_box[side]->labelfont(), name_box[side]->labelsize());
		bool cut = false;
		while (shown.size() > 4 && fl_width(((cut ? "..." : "") + shown).c_str()) > name_box[side]->w() - 8) {
			std::size_t n = 1;
			while (n < shown.size() && (static_cast<unsigned char>(shown[n]) & 0xc0) == 0x80) n++;
			shown.erase(0, n);
			cut = true;
		}
		set_label(name_box[side], (cut ? "..." : "") + shown);
		name_box[side]->tooltip(nullptr);
		if (!path.empty()) name_box[side]->copy_tooltip(path.c_str());
	}
}

// ------------------------------------------------------------------ comparing

std::string load_problem(const std::string &path, ediff::LoadError error) {
	switch (error) {
		case ediff::LoadError::Missing: return format(_("\"%s\" does not exist."), path.c_str());
		case ediff::LoadError::NotAFile: return format(_("\"%s\" is not a file."), path.c_str());
		case ediff::LoadError::TooLarge:
			return format(_("\"%s\" is too large to be compared here."), path.c_str());
		default: return format(_("\"%s\" can't be read."), path.c_str());
	}
}

void fail(const std::string &message) {
	outcome = message;
	view->show_message(message);
	show_status();
}

void finished() {
	const int code = child.exit_code();
	if (code != 0 && code != 1) {
		const std::string said = ediff::printable(child.errors().substr(0, child.errors().find('\n')));
		fail(said.empty() ? std::string(_("The files could not be compared."))
		                  : format(_("diff said: %s"), said.c_str()));
		return;
	}
	std::vector<ediff::Hunk> hunks;
	std::vector<ediff::Row> rows;
	std::vector<ediff::Block> blocks;
	if (child.truncated()) {
		fail(_("The files are too different to be shown here."));
		return;
	}
	if (!ediff::parse_hunks(child.output(), hunks) ||
	    !ediff::align(files[0].lines.size(), files[1].lines.size(), hunks, rows, blocks)) {
		fail(_("The files changed while they were being compared. Press F5 to compare them again."));
		return;
	}
	can_patch = files[0].bytes != files[1].bytes;
	if (!can_patch)
		outcome = _("The files are identical.");
	else if (blocks.empty())
		outcome = _("The files differ only in what is being ignored.");
	else
		outcome.clear();
	view->show_files(files[0], files[1], std::move(rows), std::move(blocks));
	show_status();
}

void poll_cb(void *) {
	if (child.poll()) finished();
	else Fl::repeat_timeout(POLL, poll_cb);
}

// read both files and ask diff where they differ
void compare() {
	Fl::remove_timeout(poll_cb);
	child.stop();
	can_patch = false;
	notes.clear();
	outcome.clear();
	// nothing may point into the files while they are read again
	view->show_message(_("Choose two text files to compare, or drop them here."));
	show_names();
	if (paths[0].empty() || paths[1].empty()) {
		show_status();
		return;
	}
	for (int side = 0; side < 2; side++) {
		const ediff::LoadError error = ediff::load(paths[side], files[side]);
		if (error != ediff::LoadError::None) {
			fail(load_problem(paths[side], error));
			return;
		}
	}
	if (files[0].binary || files[1].binary) {
		fail(files[0].bytes == files[1].bytes
		         ? _("The files are identical. They are not text files, so their lines can't be shown.")
		         : _("The files are different. They are not text files, so their lines can't be shown."));
		return;
	}
	if (files[0].crlf != files[1].crlf) notes = _("The line endings differ (Windows and Unix).");
	if (files[0].no_final_newline != files[1].no_final_newline) {
		if (!notes.empty()) notes += " ";
		notes += _("Only one of them ends with a line break.");
	}
	child.set_output_limit(ediff::MAX_OUTPUT);
	if (!child.start(ediff::compare_command(options(), paths[0], paths[1]))) {
		fail(edelib::have_program("diff") ? _("The files could not be compared.")
		                                  : _("The files can't be compared: diff is not installed."));
		return;
	}
	outcome = _("Comparing...");
	view->show_message(outcome);
	show_status();
	Fl::add_timeout(POLL, poll_cb);
}

void set_path(int side, const std::string &path) {
	std::error_code error;
	const auto whole = std::filesystem::absolute(path, error);
	paths[side] = error ? path : whole.lexically_normal().string();
}

// ------------------------------------------------------------------ actions

void open_side(int side) {
	Fl_Native_File_Chooser chooser;
	chooser.type(Fl_Native_File_Chooser::BROWSE_FILE);
	chooser.title(side == 0 ? _("Open the first file") : _("Open the second file"));
	// beside the file already chosen
	const std::string &near = !paths[side].empty() ? paths[side] : paths[1 - side];
	const std::string folder = near.empty() ? std::string() : std::filesystem::path(near).parent_path().string();
	if (!folder.empty()) chooser.directory(folder.c_str());
	if (chooser.show() != 0) return;
	set_path(side, chooser.filename());
	compare();
}

void open_cb(Fl_Widget *, void *side) { open_side(static_cast<int>(reinterpret_cast<std::intptr_t>(side))); }

// one dropped address goes to the side it falls on; two are both files
void dropped(int side, const std::string &text) {
	std::vector<std::string> given;
	for (std::size_t pos = 0; pos < text.size() && given.size() < 2;) {
		std::size_t end = text.find('\n', pos);
		if (end == std::string::npos) end = text.size();
		const std::string path = edelib::local_path(text.substr(pos, end - pos));
		if (!path.empty()) given.push_back(path);
		pos = end + 1;
	}
	if (given.empty()) return;
	if (given.size() == 1) set_path(side, given[0]);
	else
		for (int i = 0; i < 2; i++) set_path(i, given[static_cast<std::size_t>(i)]);
	compare();
}

void write_patch(const std::string &path, const std::string &text) {
	const int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
	bool ok = fd >= 0;
	for (std::size_t done = 0; ok && done < text.size();) {
		const ssize_t n = write(fd, text.data() + done, text.size() - done);
		if (n < 0 && errno != EINTR) ok = false;
		else if (n > 0) done += static_cast<std::size_t>(n);
	}
	int error = ok ? 0 : errno;
	if (fd >= 0 && close(fd) != 0 && ok) error = errno;
	if (error) edelib::alert("%s: %s", _("The patch could not be saved"), std::strerror(error));
}

edelib::Child patcher;
std::string patch_path;

void patch_poll_cb(void *) {
	if (!patcher.poll()) {
		Fl::repeat_timeout(POLL, patch_poll_cb);
		return;
	}
	// 1: the files differ, the patch is the output
	if (patcher.exit_code() == 1 && !patcher.truncated())
		write_patch(patch_path, patcher.output());
	else if (patcher.exit_code() == 0)
		edelib::alert("%s", _("The files are identical: there is no patch to save."));
	else
		edelib::alert("%s", _("The patch could not be saved"));
}

void patch_cb(Fl_Widget *, void *) {
	if (!can_patch || patcher.running()) return;
	const std::string a = paths[0], b = paths[1];  // drops may arrive while the dialog is open
	Fl_Native_File_Chooser chooser;
	chooser.type(Fl_Native_File_Chooser::BROWSE_SAVE_FILE);
	chooser.options(Fl_Native_File_Chooser::SAVEAS_CONFIRM | Fl_Native_File_Chooser::NEW_FOLDER);
	chooser.title(_("Save the differences as a patch"));
	const std::string preset = a + ".patch";
	chooser.preset_file(preset.c_str());
	if (chooser.show() != 0) return;
	patch_path = chooser.filename();
	// the patch is asked for before anything is written, so it may replace one of the two files
	patcher.set_output_limit(ediff::MAX_OUTPUT);
	if (!patcher.start(ediff::patch_command(a, b))) {
		edelib::alert("%s", _("The patch could not be saved"));
		return;
	}
	Fl::add_timeout(POLL, patch_poll_cb);
}

void swap_cb(Fl_Widget *, void *) {
	std::swap(paths[0], paths[1]);
	compare();
}

void reload_cb(Fl_Widget *, void *) { compare(); }

void previous_cb(Fl_Widget *, void *) { view->step(-1); }

void next_cb(Fl_Widget *, void *) { view->step(1); }

void close_cb(Fl_Widget *, void *) { win->hide(); }

int shortcuts(int event) {
	if (event != FL_SHORTCUT || Fl::first_window() != win) return 0;
	const int key = Fl::event_key();
	const bool ctrl = Fl::event_state(FL_CTRL), alt = Fl::event_state(FL_ALT);
	if (key == FL_F + 5) compare();
	else if (key == FL_F + 7 || (alt && key == FL_Up)) view->step(-1);
	else if (key == FL_F + 8 || (alt && key == FL_Down)) view->step(1);
	else if (ctrl && key == 'o') open_side(Fl::event_state(FL_SHIFT) ? 1 : 0);
	else if (ctrl && key == 's') patch_cb(nullptr, nullptr);
	else if (ctrl && key == 'c') view->copy_selection(1);
	else if (ctrl && key == 'q') win->hide();
	else return 0;
	return 1;
}

// ------------------------------------------------------------------ window

class Window : public edelib::Window {
public:
	using edelib::Window::Window;
	void resize(int X, int Y, int W, int H) override {
		const bool wider = W != w();
		edelib::Window::resize(X, Y, W, H);
		if (wider && name_box[0]) show_names();
	}
};

void make_window() {
	win = new Window(WIN_W, WIN_H, _("Compare Files"));
	win->begin();

	const int half = WIN_W / 2;
	for (int side = 0; side < 2; side++) {
		auto *group = new Fl_Group(side * half, GAP, half, LINE);
		auto *button = new Fl_Button(side * half + GAP, GAP, OPEN_W, LINE,
		                             side == 0 ? _("&Open...") : _("O&pen..."));
		edelib::button_icon(button, "document-open");
		button->callback(open_cb, reinterpret_cast<void *>(static_cast<std::intptr_t>(side)));
		button->tooltip(side == 0 ? _("Open the first file (Ctrl+O)") : _("Open the second file (Ctrl+Shift+O)"));
		name_box[side] = new Fl_Box(side * half + 2 * GAP + OPEN_W, GAP, half - OPEN_W - 3 * GAP, LINE);
		name_box[side]->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
		group->resizable(name_box[side]);
		group->end();
	}

	const int bar_y = 2 * GAP + LINE;
	auto *bar = new Fl_Group(0, bar_y, WIN_W, BUTTON_H);
	int bx = GAP;
	auto add_button = [&](const char *label, int width, Fl_Callback *cb, const char *tip) {
		auto *button = new Fl_Button(bx, bar_y, width, BUTTON_H, label);
		button->callback(cb);
		button->tooltip(tip);
		bx += width + GAP;
		return button;
	};
	previous_button = add_button(_("@8->  Pre&vious"), 100, previous_cb, _("Previous difference (F7)"));
	next_button = add_button(_("@2->  &Next"), 100, next_cb, _("Next difference (F8)"));
	swap_button = add_button(_("S&wap"), 80, swap_cb, _("Change the sides"));
	reload_button = add_button(_("&Reload"), 80, reload_cb, _("Read the files again (F5)"));
	space_check = new Fl_Check_Button(bx, bar_y, 140, BUTTON_H, _("Ignore &spaces"));
	space_check->callback(reload_cb);
	bx += 140 + GAP;
	case_check = new Fl_Check_Button(bx, bar_y, 140, BUTTON_H, _("Ignore &case"));
	case_check->callback(reload_cb);
	bx += 140 + GAP;
	auto *space = new Fl_Box(bx, bar_y, WIN_W - bx - 140 - 2 * GAP, BUTTON_H);
	patch_button = new Fl_Button(WIN_W - 140 - GAP, bar_y, 140, BUTTON_H, _("Save pa&tch..."));
	edelib::button_icon(patch_button, "document-save-as");
	patch_button->callback(patch_cb);
	patch_button->tooltip(_("Save the differences for the program patch (Ctrl+S)"));
	bar->resizable(space);
	bar->end();

	const int view_y = bar_y + BUTTON_H + GAP;
	view = new DiffView(GAP, view_y, WIN_W - 2 * GAP, WIN_H - view_y - LINE - 2);
	view->on_change = show_status;
	view->on_drop = [](int side, const std::string &text) { dropped(side, text); };

	status_line = new Fl_Box(GAP, WIN_H - LINE, WIN_W - 2 * GAP, LINE);
	status_line->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);

	win->resizable(view);
	win->size_range(800, 360);
	win->callback(close_cb);
	win->end();
	Fl::add_handler(shortcuts);
}

}  // namespace

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-diff");

	int first = 1;
	Fl::args(argc, argv, first);
	const int given = argc - first;
	const bool help = given > 0 && std::strcmp(argv[first], "--help") == 0;
	if (help || given > 2) {
		std::printf("%s", _("Usage: ede-diff [FILE [FILE]]\n\nTwo text files side by side with their differences.\n"));
		return help ? 0 : 1;
	}

	make_window();
	for (int i = 0; i < given; i++) set_path(i, edelib::local_path(argv[first + i]));
	edelib::window_center_on_screen(win);
	win->show(1, argv);  // the files are not options of the window
	view->take_focus();
	compare();
	return Fl::run();
}
