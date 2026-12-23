// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// ede-screenshot: pictures of the screen, of a window or of a region. A front end: grim takes
// the picture, slurp lets the user choose the window or the region and wl-copy puts it in the
// clipboard. The list of windows comes from the EDE compositor.

#include <edelib/Child.h>
#include <edelib/CompositorSession.h>
#include <edelib/Nls.h>
#include <config.h>

#include "capture.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Native_File_Chooser.H>
#include <FL/Fl_PNG_Image.H>
#include <FL/Fl_Radio_Round_Button.H>
#include <FL/Fl_Spinner.H>
#include <FL/platform.H>

#include <edelib/Ede.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <memory>
#include <string>
#include <unistd.h>

namespace {

namespace fs = std::filesystem;

enum class Mode { SCREEN, WINDOW, REGION };

// The window has to be gone, and slurp's frame after it, before the picture is taken
constexpr double HIDE_TIME = 0.35;
constexpr double POLL_TIME = 0.03;
constexpr int MAX_DELAY = 60;

Fl_Double_Window *win;
Fl_Radio_Round_Button *screen_radio, *window_radio, *region_radio;
Fl_Spinner *delay_spinner;
Fl_Check_Button *pointer_check;
Fl_Button *take_button, *save_button, *copy_button;
Fl_Box *preview, *status_line;

edelib::Child selector, grabber, copier;
std::unique_ptr<Fl_PNG_Image> picture;
std::string picture_file;  // the last picture, in the runtime folder
std::string geometry;      // empty: the whole screen
Mode mode = Mode::SCREEN;
std::time_t taken_at = 0;
bool busy = false, quitting = false;

// FLTK reads '@' in a label as the start of a symbol
std::string literal(const std::string &text) {
	std::string out;
	for (char c : text) {
		out += c;
		if (c == '@') out += '@';
	}
	return out;
}

void say(const std::string &text) {
	status_line->copy_label(literal(text).c_str());
	win->redraw();
}

std::string first_line(const std::string &text) { return text.substr(0, text.find('\n')); }

void update_buttons() {
	if (picture_file.empty()) {
		save_button->deactivate();
		copy_button->deactivate();
	} else {
		save_button->activate();
		if (edelib::have_program("wl-copy")) copy_button->activate();
	}
}

void show_window() {
	busy = false;
	update_buttons();
	win->show();
}

void fail(const std::string &text) {
	show_window();
	say(text);
}

void show_picture() {
	preview->image(nullptr);
	picture = std::make_unique<Fl_PNG_Image>(picture_file.c_str());
	if (picture->fail()) {
		picture.reset();
		preview->label(_("The picture can't be shown."));
		return;
	}
	const int width = picture->data_w(), height = picture->data_h();
	picture->scale(preview->w() - 8, preview->h() - 8, 1, 0);
	preview->label(nullptr);
	preview->image(picture.get());
	char text[64];
	std::snprintf(text, sizeof(text), "%d x %d", width, height);
	status_line->copy_label(text);
	win->redraw();
}

void grab_poll(void *) {
	if (!grabber.poll()) {
		Fl::repeat_timeout(POLL_TIME, grab_poll);
		return;
	}
	if (!grabber.succeeded()) {
		std::error_code ec;
		fs::remove(picture_file, ec);
		picture_file.clear();
		preview->image(nullptr);
		preview->label(nullptr);
		picture.reset();
		// grim's own words: the usual one is a compositor that does not allow captures
		fail(std::string(_("Can't take the picture: ")) + first_line(grabber.errors()));
		return;
	}
	show_window();
	show_picture();
}

std::string temporary_file() {
	const char *run = std::getenv("XDG_RUNTIME_DIR");
	std::string name = std::string(run && *run ? run : "/tmp") + "/ede-screenshot-XXXXXX.png";
	const int fd = mkstemps(name.data(), 4);
	if (fd < 0) return {};
	close(fd);
	return name;
}

void grab(void *) {
	if (picture_file.empty()) picture_file = temporary_file();
	if (picture_file.empty()) {
		fail(_("Can't create a temporary file."));
		return;
	}
	std::vector<std::string> argv = {"grim"};
	argv.reserve(8);  // also keeps GCC 13 from a false -Warray-bounds
	if (pointer_check->value()) argv.push_back("-c");
	if (!geometry.empty()) {
		argv.push_back("-g");
		argv.push_back(geometry);
	}
	argv.push_back(picture_file);
	taken_at = std::time(nullptr);
	if (!grabber.start(argv)) {
		fail(_("Can't run grim."));
		return;
	}
	Fl::add_timeout(POLL_TIME, grab_poll);
}

void wait_and_grab() {
	// after slurp its own frame has to go; the delay asked for is never shorter than that
	Fl::add_timeout(std::max(HIDE_TIME, delay_spinner->value()), grab);
}

void select_poll(void *) {
	if (!selector.poll()) {
		Fl::repeat_timeout(POLL_TIME, select_poll);
		return;
	}
	geometry = first_line(selector.output());
	if (!selector.succeeded() || !shot::valid_geometry(geometry)) {
		show_window();  // cancelled with Escape
		return;
	}
	wait_and_grab();
}

void select(void *) {
	std::vector<std::string> argv = {"slurp"};
	std::string boxes;
	if (mode == Mode::WINDOW) {
		std::string reply;
		std::vector<std::string> windows;
		edelib::compositor_command("windows", &reply);
		if (!shot::parse_windows(reply, windows)) {
			fail(_("The compositor did not give the list of windows."));
			return;
		}
		if (windows.empty()) {
			fail(_("There are no windows."));
			return;
		}
		for (const std::string &w : windows) boxes += w + "\n";
		argv.push_back("-r");  // only the rectangles given can be chosen
	}
	if (!selector.start(argv, boxes)) {
		fail(_("Can't run slurp."));
		return;
	}
	Fl::add_timeout(POLL_TIME, select_poll);
}

void take() {
	if (busy) return;
	busy = true;
	geometry.clear();
	mode = window_radio->value() ? Mode::WINDOW : region_radio->value() ? Mode::REGION : Mode::SCREEN;
	win->hide();
	if (mode == Mode::SCREEN)
		wait_and_grab();
	else
		Fl::add_timeout(HIDE_TIME, select);
}

void take_cb(Fl_Widget *, void *) { take(); }

void save_cb(Fl_Widget *, void *) {
	const char *home = std::getenv("HOME");
	const char *config = std::getenv("XDG_CONFIG_HOME");
	const std::string dir = shot::pictures_dir(home ? home : "", config ? config : "");
	// a full path: the chooser of FLTK takes the folder from it
	const std::string name = dir + "/" + shot::file_name(taken_at);
	const std::string filter = std::string(_("PNG images")) + "\t*.png\n";
	Fl_Native_File_Chooser fc;
	fc.title(_("Save the picture"));
	fc.type(Fl_Native_File_Chooser::BROWSE_SAVE_FILE);
	fc.options(Fl_Native_File_Chooser::SAVEAS_CONFIRM | Fl_Native_File_Chooser::NEW_FOLDER);
	fc.filter(filter.c_str());
	fc.preset_file(name.c_str());
	if (fc.show() != 0) return;
	std::string target = fc.filename();
	if (target.size() < 4 || strcasecmp(target.c_str() + target.size() - 4, ".png") != 0) target += ".png";
	std::error_code ec;
	fs::copy_file(picture_file, target, fs::copy_options::overwrite_existing, ec);
	if (ec)
		say(std::string(_("Can't save the file: ")) + ec.message());
	else
		say(std::string(_("Saved: ")) + target);
}

void copy_poll(void *) {
	if (!copier.poll()) {
		Fl::repeat_timeout(POLL_TIME, copy_poll);
		return;
	}
	say(copier.succeeded() ? _("Copied to the clipboard.") : _("Can't copy the picture."));
}

void copy_cb(Fl_Widget *, void *) {
	if (copier.running()) return;
	if (!copier.start({"wl-copy", "--type", "image/png"}, {}, picture_file, false)) {
		say(_("Can't copy the picture."));
		return;
	}
	Fl::add_timeout(POLL_TIME, copy_poll);
}

void close_cb(Fl_Widget *, void *) {
	quitting = true;
	win->hide();
}

void make_window() {
	constexpr int W = 460, H = 420;
	win = new Fl_Double_Window(W, H, _("Screenshot"));
	preview = new Fl_Box(FL_DOWN_BOX, 8, 8, W - 16, 240, nullptr);
	preview->align(FL_ALIGN_INSIDE | FL_ALIGN_CENTER | FL_ALIGN_CLIP | FL_ALIGN_WRAP);

	auto *modes = new Fl_Group(8, 254, 260, 72);
	screen_radio = new Fl_Radio_Round_Button(8, 254, 260, 24, _("&Whole screen"));
	window_radio = new Fl_Radio_Round_Button(8, 278, 260, 24, _("A w&indow"));
	region_radio = new Fl_Radio_Round_Button(8, 302, 260, 24, _("A &region"));
	modes->end();
	delay_spinner = new Fl_Spinner(W - 68, 254, 60, 24, _("Delay in seconds:"));
	delay_spinner->range(0, MAX_DELAY);
	delay_spinner->step(1);
	delay_spinner->value(0);
	pointer_check = new Fl_Check_Button(280, 282, W - 288, 24, _("Include the &pointer"));

	status_line = new Fl_Box(8, 330, W - 16, 44);
	status_line->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_WRAP | FL_ALIGN_CLIP);

	const int BY = H - 36;
	take_button = new Fl_Button(8, BY, 140, 28, _("&Take picture"));
	take_button->callback(take_cb);
	save_button = new Fl_Button(154, BY, 96, 28, _("&Save..."));
	save_button->callback(save_cb);
	save_button->shortcut(FL_CTRL + 's');
	copy_button = new Fl_Button(256, BY, 96, 28, _("&Copy"));
	copy_button->callback(copy_cb);
	copy_button->shortcut(FL_CTRL + 'c');
	auto *close_button = new Fl_Button(W - 96, BY, 88, 28, _("Close"));
	close_button->callback(close_cb);
	win->end();
	win->callback(close_cb);

	screen_radio->setonly();
}

// Without a program or a compositor that answers, what needs it is off and says why
void check_programs() {
	if (!edelib::have_program("grim")) {
		take_button->deactivate();
		say(_("Pictures need the program grim, which is not installed."));
	}
	const bool slurp = edelib::have_program("slurp");
	if (!slurp) region_radio->deactivate();
	if (!slurp || !edelib::compositor_session()) window_radio->deactivate();
	if (!slurp) window_radio->tooltip(_("Needs the program slurp."));
	else if (!window_radio->active()) window_radio->tooltip(_("Only on the EDE compositor."));
	if (!slurp) region_radio->tooltip(_("Needs the program slurp."));
	if (!edelib::have_program("wl-copy")) copy_button->tooltip(_("Needs the program wl-copy (wl-clipboard)."));
}

void usage() {
	std::printf("%s", _("Usage: ede-screenshot [--screen | --window | --region] [--delay SECONDS]\n\n"
	                    "Takes a picture of the screen. With --screen, --window or --region it is\n"
	                    "taken at once.\n"));
}

}  // namespace

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-screenshot");

	enum { NOTHING, SCREEN, WINDOW, REGION } at_once = NOTHING;
	long delay = 0;
	for (int i = 1; i < argc; i++) {
		if (std::strcmp(argv[i], "--help") == 0) {
			usage();
			return 0;
		}
		if (std::strcmp(argv[i], "--screen") == 0) at_once = SCREEN;
		else if (std::strcmp(argv[i], "--window") == 0) at_once = WINDOW;
		else if (std::strcmp(argv[i], "--region") == 0) at_once = REGION;
		else if (std::strcmp(argv[i], "--delay") == 0 && i + 1 < argc) {
			char *end = nullptr;
			delay = std::strtol(argv[++i], &end, 10);
			if (!*argv[i] || *end || delay < 0 || delay > MAX_DELAY) {
				usage();
				return 1;
			}
		} else {
			usage();
			return 1;
		}
	}

	fl_open_display();
	make_window();
	delay_spinner->value(double(delay));
	check_programs();
	update_buttons();

	if (at_once != NOTHING) {
		Fl_Radio_Round_Button *chosen = at_once == WINDOW ? window_radio : at_once == REGION ? region_radio : screen_radio;
		if (chosen->active() && take_button->active()) {
			chosen->setonly();
			// no window to hide yet: it appears with the picture
			busy = true;
			mode = at_once == WINDOW ? Mode::WINDOW : at_once == REGION ? Mode::REGION : Mode::SCREEN;
			if (mode == Mode::SCREEN) Fl::add_timeout(double(delay), grab);
			else Fl::add_timeout(0, select);
		} else
			win->show();
	} else
		win->show();

	// not Fl::run(): the window is hidden while the picture is taken
	while (!quitting && (busy || win->shown())) Fl::wait(1.0);

	selector.stop();
	grabber.stop();
	std::error_code ec;
	if (!picture_file.empty()) fs::remove(picture_file, ec);
	preview->image(nullptr);
	picture.reset();
	delete win;
	return 0;
}
