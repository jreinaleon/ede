// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// ede-screenshot: pictures and videos of the screen, of a window or of a region. A front end:
// grim takes the picture, wf-recorder records the video, slurp lets the user choose the window,
// the region or the screen and wl-copy puts the picture in the clipboard. The list of windows
// comes from the EDE compositor.

#include <edelib/Window.h>
#include <edelib/ToolBar.h>
#include <edelib/Child.h>
#include <edelib/CompositorSession.h>
#include <edelib/Nls.h>
#include <config.h>

#include "capture.h"
#include "record.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Native_File_Chooser.H>
#include <FL/Fl_PNG_Image.H>
#include <FL/Fl_Radio_Round_Button.H>
#include <FL/Fl_Spinner.H>
#include <FL/platform.H>

#include <edelib/Ede.h>

#include <algorithm>
#include <csignal>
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
constexpr double WATCH_TIME = 0.1;
// Safeguard: a recorder that has not finished its file by then is killed
constexpr int STOP_WAIT = 30;

// PREPARING: choosing what to record and waiting; STOPPING: the video is being finished
enum class Rec { OFF, PREPARING, RECORDING, STOPPING };
enum Sound { NO_SOUND, COMPUTER_SOUND, MICROPHONE };

Fl_Double_Window *win;
Fl_Radio_Round_Button *screen_radio, *window_radio, *region_radio;
Fl_Spinner *delay_spinner;
Fl_Check_Button *pointer_check;
Fl_Button *take_button, *save_button, *copy_button;
Fl_Box *preview, *status_line;
Fl_Group *mode_group;
Fl_Button *record_button;
Fl_Choice *sound_choice;

edelib::Child recorder, sound_probe;
Rec rec = Rec::OFF;
std::string video_file, sound_source;
std::time_t recording_since = 0, stopping_since = 0;
long shown_seconds = -1;
int lock_fd = -1;
volatile std::sig_atomic_t stop_asked = 0, quit_asked = 0;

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

void set_active(Fl_Widget *widget, bool active) {
	if (active) widget->activate();
	else widget->deactivate();
}

void update_buttons() {
	const bool idle = rec == Rec::OFF;
	set_active(mode_group, idle);
	set_active(delay_spinner, idle);
	set_active(pointer_check, idle);
	set_active(sound_choice, idle);
	set_active(take_button, idle && edelib::have_program("grim"));
	set_active(record_button, (idle && edelib::have_program("wf-recorder")) || rec == Rec::RECORDING);
	record_button->label(rec == Rec::RECORDING ? _("S&top recording") : _("&Record video"));
	if (!idle || picture_file.empty()) {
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

void select(void *);
void select_poll(void *);
void prepare_sound(void *);
void sound_poll(void *);
void start_recorder(void *);
void minimize(void *);

std::string runtime_dir() {
	const char *run = std::getenv("XDG_RUNTIME_DIR");
	return run && *run ? run : "/tmp";
}

std::string lock_path() { return runtime_dir() + "/ede-screenshot-record.lock"; }

// Back to the window as it was before recording, saying what happened
void end_recording(const std::string &text) {
	rec = Rec::OFF;
	if (lock_fd >= 0) close(lock_fd);
	lock_fd = -1;
	win->copy_label(_("Screenshot"));
	// a window the compositor minimized is only brought back by showing it anew
	win->hide();
	show_window();
	say(text);
}

void record_finished() {
	std::error_code ec;
	const std::uintmax_t size = fs::file_size(video_file, ec);
	const bool written = !ec && size > 0;
	if (written && recorder.succeeded()) {
		end_recording(std::string(_("Saved: ")) + video_file);
	} else {
		// what was written is kept: it may still be of use
		if (!written) fs::remove(video_file, ec);
		end_recording(std::string(_("The recording failed: ")) + shot::last_line(recorder.errors()));
	}
	if (quit_asked) quitting = true;
}

// Stops what is being done for a video, at whatever step it is
void stop_recording() {
	if (rec == Rec::PREPARING) {
		Fl::remove_timeout(select);
		Fl::remove_timeout(select_poll);
		Fl::remove_timeout(prepare_sound);
		Fl::remove_timeout(sound_poll);
		Fl::remove_timeout(minimize);
		Fl::remove_timeout(start_recorder);
		selector.stop();
		sound_probe.stop();
		end_recording(_("Recording cancelled."));
		if (quit_asked) quitting = true;
	} else if (rec == Rec::RECORDING) {
		rec = Rec::STOPPING;
		stopping_since = std::time(nullptr);
		update_buttons();
		recorder.interrupt();
	}
}

void watch(void *) {
	if (quit_asked || stop_asked) {
		stop_asked = 0;
		stop_recording();
		if (rec == Rec::OFF && quit_asked) quitting = true;
	}
	if (rec == Rec::RECORDING || rec == Rec::STOPPING) {
		if (recorder.poll()) {
			record_finished();
		} else if (rec == Rec::RECORDING) {
			const long seconds = long(std::time(nullptr) - recording_since);
			if (seconds != shown_seconds) {
				shown_seconds = seconds;
				say(std::string(_("Recording: ")) + shot::elapsed(seconds));
			}
		} else if (std::time(nullptr) - stopping_since > STOP_WAIT) {
			recorder.stop();
			record_finished();
		}
	}
	Fl::repeat_timeout(WATCH_TIME, watch);
}

void start_recorder(void *) {
	const char *home = std::getenv("HOME");
	const char *config = std::getenv("XDG_CONFIG_HOME");
	video_file = shot::video_path(shot::videos_dir(home ? home : "", config ? config : ""), std::time(nullptr));
	const bool sound = sound_choice->value() != NO_SOUND;
	if (!recorder.start(shot::recorder_command(video_file, geometry, sound, sound_source))) {
		end_recording(_("Can't run wf-recorder."));
		return;
	}
	rec = Rec::RECORDING;
	recording_since = std::time(nullptr);
	shown_seconds = -1;
	update_buttons();
}

// Only a window already on the screen is minimized by the compositor
void minimize(void *) {
	win->iconize();
	Fl::add_timeout(HIDE_TIME, start_recorder);
}

// The window goes to the panel, out of the video, and then the recording begins
void minimize_and_record() {
	win->copy_label(_("Recording the screen"));
	say(_("Recording is about to start."));
	update_buttons();
	win->show();
	Fl::add_timeout(HIDE_TIME, minimize);
}

void sound_poll(void *) {
	if (!sound_probe.poll()) {
		Fl::repeat_timeout(POLL_TIME, sound_poll);
		return;
	}
	const std::string sink = sound_probe.output().substr(0, sound_probe.output().find('\n'));
	if (!sound_probe.succeeded() || sink.empty()) {
		end_recording(_("Can't find the sound of the computer."));
		return;
	}
	sound_source = sink + ".monitor";
	minimize_and_record();
}

// The last step before wf-recorder: the sound of the computer is the monitor of its output
void prepare_sound(void *) {
	sound_source.clear();
	if (sound_choice->value() != COMPUTER_SOUND) {
		minimize_and_record();
		return;
	}
	if (!sound_probe.start({"pactl", "get-default-sink"})) {
		end_recording(_("Recording the sound of the computer needs the program pactl."));
		return;
	}
	Fl::add_timeout(POLL_TIME, sound_poll);
}

void wait_and_grab() {
	// after slurp its own frame has to go; the delay asked for is never shorter than that
	const double wait = std::max(HIDE_TIME, delay_spinner->value());
	if (rec == Rec::PREPARING) Fl::add_timeout(wait, prepare_sound);
	else Fl::add_timeout(wait, grab);
}

// A choice that can't be made ends what was being done
void abandon(const std::string &text) {
	if (rec == Rec::PREPARING) end_recording(text);
	else fail(text);
}

void select_poll(void *) {
	if (!selector.poll()) {
		Fl::repeat_timeout(POLL_TIME, select_poll);
		return;
	}
	geometry = first_line(selector.output());
	if (rec == Rec::PREPARING) geometry = shot::even_geometry(geometry);
	if (!selector.succeeded() || !shot::valid_geometry(geometry)) {
		// cancelled with Escape
		if (rec == Rec::PREPARING) end_recording(_("Recording cancelled."));
		else show_window();
		return;
	}
	wait_and_grab();
}

void select(void *) {
	std::vector<std::string> argv = {"slurp"};
	argv.reserve(4);  // also keeps GCC 13 from a false -Warray-bounds
	std::string boxes;
	if (mode == Mode::WINDOW) {
		std::string reply;
		std::vector<std::string> windows;
		edelib::compositor_command("windows", &reply);
		if (!shot::parse_windows(reply, windows)) {
			abandon(_("The compositor did not give the list of windows."));
			return;
		}
		if (windows.empty()) {
			abandon(_("There are no windows."));
			return;
		}
		for (const std::string &w : windows) boxes += w + "\n";
		argv.push_back("-r");  // only the rectangles given can be chosen
	} else if (mode == Mode::SCREEN) {
		argv.push_back("-o");  // one of the screens
	}
	if (!selector.start(argv, boxes)) {
		abandon(_("Can't run slurp."));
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

// Takes the lock and goes through the steps of a picture, ending in wf-recorder
void record(bool window_shown) {
	if (rec != Rec::OFF || busy) return;
	lock_fd = shot::lock_recording(lock_path());
	if (lock_fd < 0) {
		show_window();
		say(_("Another recording is going on."));
		return;
	}
	rec = Rec::PREPARING;
	stop_asked = 0;
	geometry.clear();
	mode = window_radio->value() ? Mode::WINDOW : region_radio->value() ? Mode::REGION : Mode::SCREEN;
	if (window_shown) win->hide();
	// a video is of one screen: with several, the user says which
	const bool choose = mode != Mode::SCREEN || Fl::screen_count() > 1;
	if (choose && !edelib::have_program("slurp")) {
		end_recording(_("Needs the program slurp."));
		return;
	}
	if (choose) Fl::add_timeout(window_shown ? HIDE_TIME : 0, select);
	else wait_and_grab();
}

void record_cb(Fl_Widget *, void *) {
	if (rec == Rec::OFF) record(true);
	else stop_recording();
}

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
	// closing ends the recording first, so the video is whole
	if (rec != Rec::OFF) {
		quit_asked = 1;
		return;
	}
	quitting = true;
	win->hide();
}

void make_window() {
	constexpr int W = 460, H = 454;
	win = new edelib::Window(W, H, _("Screenshot"));
	preview = new Fl_Box(FL_DOWN_BOX, 8, 8, W - 16, 240, nullptr);
	preview->align(FL_ALIGN_INSIDE | FL_ALIGN_CENTER | FL_ALIGN_CLIP | FL_ALIGN_WRAP);

	mode_group = new Fl_Group(8, 254, 260, 72);
	screen_radio = new Fl_Radio_Round_Button(8, 254, 260, 24, _("&Whole screen"));
	window_radio = new Fl_Radio_Round_Button(8, 278, 260, 24, _("A w&indow"));
	region_radio = new Fl_Radio_Round_Button(8, 302, 260, 24, _("A &region"));
	mode_group->end();
	delay_spinner = new Fl_Spinner(W - 68, 254, 60, 24, _("Delay in seconds:"));
	delay_spinner->range(0, MAX_DELAY);
	delay_spinner->step(1);
	delay_spinner->value(0);
	pointer_check = new Fl_Check_Button(280, 282, W - 288, 24, _("Include the &pointer"));

	status_line = new Fl_Box(8, 330, W - 16, 48);
	status_line->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_WRAP | FL_ALIGN_CLIP);

	record_button = new Fl_Button(8, H - 70, 140, 28, _("&Record video"));
	edelib::button_icon(record_button, "media-record");
	record_button->callback(record_cb);
	sound_choice = new Fl_Choice(226, H - 70, W - 234, 28, _("Sound:"));
	sound_choice->add(_("None"));
	sound_choice->add(_("Of the computer"));
	sound_choice->add(_("Microphone"));
	sound_choice->value(NO_SOUND);

	const int BY = H - 36;
	take_button = new Fl_Button(8, BY, 140, 28, _("&Take picture"));
	edelib::button_icon(take_button, "camera-photo");
	take_button->callback(take_cb);
	save_button = new Fl_Button(154, BY, 96, 28, _("&Save..."));
	edelib::button_icon(save_button, "document-save");
	save_button->callback(save_cb);
	save_button->shortcut(FL_CTRL + 's');
	copy_button = new Fl_Button(256, BY, 96, 28, _("&Copy"));
	edelib::button_icon(copy_button, "edit-copy");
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
	if (!edelib::have_program("wf-recorder")) record_button->tooltip(_("Needs the program wf-recorder."));
	const bool slurp = edelib::have_program("slurp");
	if (!slurp) region_radio->deactivate();
	if (!slurp || !edelib::compositor_session()) window_radio->deactivate();
	if (!slurp) window_radio->tooltip(_("Needs the program slurp."));
	else if (!window_radio->active()) window_radio->tooltip(_("Only on the EDE compositor."));
	if (!slurp) region_radio->tooltip(_("Needs the program slurp."));
	if (!edelib::have_program("wl-copy")) copy_button->tooltip(_("Needs the program wl-copy (wl-clipboard)."));
}

void usage() {
	std::printf("%s", _("Usage: ede-screenshot [--screen | --window | --region] [--record] [--delay SECONDS]\n\n"
	                    "Takes a picture of the screen or records it. With --screen, --window or\n"
	                    "--region the picture is taken at once. With --record a video is started at\n"
	                    "once, or the one being recorded is stopped.\n"));
}

}  // namespace

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-screenshot");

	enum { NOTHING, SCREEN, WINDOW, REGION } at_once = NOTHING;
	long delay = 0;
	bool video = false;
	for (int i = 1; i < argc; i++) {
		if (std::strcmp(argv[i], "--help") == 0) {
			usage();
			return 0;
		}
		if (std::strcmp(argv[i], "--screen") == 0) at_once = SCREEN;
		else if (std::strcmp(argv[i], "--window") == 0) at_once = WINDOW;
		else if (std::strcmp(argv[i], "--region") == 0) at_once = REGION;
		else if (std::strcmp(argv[i], "--record") == 0) video = true;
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

	std::signal(SIGUSR1, [](int) { stop_asked = 1; });
	for (int number : {SIGINT, SIGTERM, SIGHUP}) std::signal(number, [](int) { quit_asked = 1; });
	// pressed again while recording: stop that one
	if (video) {
		const pid_t other = shot::recording_process(lock_path());
		if (other > 0) return kill(other, SIGUSR1) == 0 ? 0 : 1;
	}

	fl_open_display();
	make_window();
	delay_spinner->value(double(delay));
	check_programs();
	update_buttons();
	Fl::add_timeout(WATCH_TIME, watch);

	if (video) {
		Fl_Radio_Round_Button *chosen = at_once == WINDOW ? window_radio : at_once == REGION ? region_radio : screen_radio;
		if (chosen->active() && record_button->active()) {
			chosen->setonly();
			record(false);
		} else
			win->show();
	} else if (at_once != NOTHING) {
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
	while (!quitting && (busy || rec != Rec::OFF || win->shown())) Fl::wait(1.0);

	// left the loop while recording (the display is gone): the video is still finished
	if (recorder.running()) {
		recorder.interrupt();
		for (int i = 0; i < STOP_WAIT * 100 && !recorder.poll(); i++) usleep(10000);
	}
	recorder.stop();
	sound_probe.stop();
	selector.stop();
	grabber.stop();
	std::error_code ec;
	if (!picture_file.empty()) fs::remove(picture_file, ec);
	preview->image(nullptr);
	picture.reset();
	delete win;
	return 0;
}
