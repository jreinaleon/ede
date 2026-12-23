// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// ede-camera: photos and videos with the computer's camera (Video4Linux2, ffmpeg).

#include <edelib/Window.h>
#include <edelib/ToolBar.h>
#include <edelib/Child.h>
#include <edelib/IconLoader.h>
#include <edelib/MessageBox.h>
#include <edelib/Nls.h>
#include <edelib/SingleInstance.h>
#include <edelib/UserDirs.h>
#include <config.h>

#include "camera.h"
#include "record.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_RGB_Image.H>
#include <FL/fl_draw.H>
#include <FL/platform.H>

#include <edelib/Ede.h>

#include <algorithm>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <system_error>
#include <unistd.h>
#include <vector>

namespace fs = std::filesystem;

namespace {

constexpr double TICK = 0.2;
constexpr double SEARCH_TIME = 2.0;
// a camera that gives nothing for this long is said to
constexpr double SILENT_TIME = 5.0;
constexpr int DELAYS[] = {0, 3, 10};

using Clock = std::chrono::steady_clock;

double since(Clock::time_point start) { return std::chrono::duration<double>(Clock::now() - start).count(); }

Fl_Double_Window *win;
Fl_Choice *camera_choice, *size_choice, *delay_choice;
Fl_Check_Button *mirror_check, *sound_check;
Fl_Button *photo_button, *video_button, *open_button, *folder_button;
Fl_Box *status_line;

camera::Device device;
camera::Frame frame;  // as the camera gives it, not mirrored
std::vector<camera::Info> cameras;
std::vector<camera::Mode> modes;
camera::Recorder recorder;

bool have_frame = false, have_ffmpeg = false, stopping = false, closing = false;
int countdown = 0;  // seconds left before the photo
std::string last_file, video_file;
Clock::time_point video_start, opened_at;

// '@' starts a symbol in FLTK labels
std::string label_safe(const std::string &text) {
	std::string out;
	for (char ch : text) {
		if (ch == '@') out += '@';
		out += ch;
	}
	return out;
}

void say(const std::string &text) {
	status_line->copy_label(label_safe(text).c_str());
	win->redraw();
}

void add_entry(Fl_Choice *choice, const std::string &text) {
	std::string shown_text;
	for (char ch : text) {
		if (ch == '&') shown_text += '&';
		shown_text += ch;
	}
	const int i = choice->add("?", 0, nullptr, nullptr, 0);
	// add() returns the same entry for a repeated label: this one is renamed at once
	choice->replace(i, shown_text.c_str());
}

std::string home_dir() {
	const char *home = std::getenv("HOME");
	return home && *home ? home : "/";
}

// Where photos or videos go: a Camera folder in the user's one
std::string media_dir(const char *variable, const char *name) {
	const char *config = std::getenv("XDG_CONFIG_HOME");
	const std::string dir =
	    edelib::user_media_dir(variable, name, home_dir(), config ? config : "") + "/" + _("Camera");
	std::error_code error;
	fs::create_directories(dir, error);
	return error ? std::string() : dir;
}

class View : public Fl_Widget {
public:
	View(int x, int y, int w, int h) : Fl_Widget(x, y, w, h, nullptr) {}

	std::string message;  // shown when there is no picture

	void draw() override {
		fl_push_clip(x(), y(), w(), h());
		fl_rectf(x(), y(), w(), h(), FL_BLACK);
		if (have_frame) {
			camera::Frame copy;
			const camera::Frame *shown = &frame;
			if (mirror_check->value()) {
				copy = frame;
				camera::mirror(copy);
				shown = &copy;
			}
			Fl_RGB_Image image(shown->rgb.data(), shown->width, shown->height, 3);
			// the pixels are kept, so a scaled screen is sharp
			image.scale(w(), h(), 1, 1);
			image.draw(x() + (w() - image.w()) / 2, y() + (h() - image.h()) / 2);
		} else {
			fl_color(FL_WHITE);
			fl_font(FL_HELVETICA, FL_NORMAL_SIZE);
			fl_draw(message.c_str(), x() + 20, y() + 20, w() - 40, h() - 40,
			        Fl_Align(FL_ALIGN_CENTER | FL_ALIGN_WRAP), nullptr, 0);
		}
		if (countdown > 0) big_text(std::to_string(countdown));
		if (recorder.active() && !stopping) {
			const int seconds = int(since(video_start));
			char text[32];
			std::snprintf(text, sizeof(text), "%d:%02d", seconds / 60, seconds % 60);
			fl_color(FL_BLACK);
			fl_rectf(x() + 10, y() + 10, 92, 28);
			fl_color(FL_RED);
			fl_pie(x() + 18, y() + 17, 14, 14, 0, 360);
			fl_color(FL_WHITE);
			fl_font(FL_HELVETICA_BOLD, FL_NORMAL_SIZE);
			fl_draw(text, x() + 40, y() + 10, 60, 28, FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
		}
		fl_pop_clip();
	}

private:
	void big_text(const std::string &text) {
		fl_font(FL_HELVETICA_BOLD, 96);
		fl_color(FL_BLACK);
		fl_draw(text.c_str(), x() + 3, y() + 3, w(), h(), FL_ALIGN_CENTER);
		fl_color(FL_WHITE);
		fl_draw(text.c_str(), x(), y(), w(), h(), FL_ALIGN_CENTER);
	}
};

View *view;

void enable(Fl_Widget *w, bool on) {
	if (on) w->activate();
	else w->deactivate();
}

void update_controls() {
	const bool recording = recorder.active();
	const bool idle = !recording && countdown == 0;
	enable(camera_choice, idle && !cameras.empty());
	enable(size_choice, idle && !modes.empty());
	enable(delay_choice, idle);
	enable(photo_button, have_frame && !stopping);
	photo_button->label(countdown > 0 ? _("&Cancel") : _("Take &photo"));
	enable(video_button, recording ? !stopping : have_frame && have_ffmpeg && countdown == 0);
	video_button->label(recording ? _("S&top recording") : _("&Record video"));
	enable(sound_check, idle && have_ffmpeg);
	enable(open_button, !last_file.empty() && !recording);
	win->redraw();
}

void open_path(const std::string &path) {
	static edelib::Child opener;
	const std::vector<std::string> argv = {edelib::have_program("xdg-open") ? "xdg-open" : "ede-launch", path};
	// its output is not kept: what it opens would hold the pipe open
	if (!opener.running() || opener.poll()) {
		if (!opener.start(argv, {}, {}, false)) say(std::string(_("Can't open: ")) + path);
	}
}

// -- the camera --------------------------------------------------------------------------

void search_timeout(void *);
void frame_ready(FL_SOCKET, void *);
void stop_recording();

void close_camera() {
	if (device.fd() >= 0) Fl::remove_fd(device.fd());
	device.close();
	have_frame = false;
}

void no_picture(const std::string &why) {
	close_camera();
	view->message = why;
	countdown = 0;
	update_controls();
}

std::string why_not(camera::Error error) {
	switch (error) {
		case camera::Error::BUSY: return _("Another program is using the camera. Close it and it will start here.");
		case camera::Error::DENIED:
			return _("You may not use the camera. Your user has to be in the group \"video\".");
		default: return _("The camera does not work.");
	}
}

void open_mode() {
	close_camera();
	const int c = camera_choice->value(), s = size_choice->value();
	if (c < 0 || c >= int(cameras.size()) || s < 0 || s >= int(modes.size())) return;
	const camera::Error error = device.open(cameras[c].path, modes[s]);
	if (error != camera::Error::NONE) {
		no_picture(why_not(error));
		Fl::remove_timeout(search_timeout);
		Fl::add_timeout(SEARCH_TIME, search_timeout);
		return;
	}
	view->message = _("Starting the camera...");
	opened_at = Clock::now();
	Fl::add_fd(device.fd(), FL_READ, frame_ready);
	update_controls();
}

void choose_camera() {
	const int c = camera_choice->value();
	modes.clear();
	size_choice->clear();
	if (c < 0 || c >= int(cameras.size())) return;
	camera::Error error = camera::Error::NONE;
	modes = camera::Device::modes(cameras[c].path, error);
	for (const camera::Mode &m : modes) add_entry(size_choice, std::to_string(m.width) + " x " + std::to_string(m.height));
	if (modes.empty()) {
		no_picture(why_not(error));
		Fl::remove_timeout(search_timeout);
		Fl::add_timeout(SEARCH_TIME, search_timeout);
		return;
	}
	size_choice->value(int(camera::preferred_mode(modes)));
	open_mode();
}

void find_cameras() {
	cameras = camera::list();
	camera_choice->clear();
	for (const camera::Info &info : cameras) add_entry(camera_choice, info.name);
	if (cameras.empty()) {
		modes.clear();
		size_choice->clear();
		no_picture(_("No camera found. Connect one and it will appear here."));
		Fl::remove_timeout(search_timeout);
		Fl::add_timeout(SEARCH_TIME, search_timeout);
		return;
	}
	camera_choice->value(0);
	choose_camera();
}

// while there is no picture, the cameras are looked for again
void search_timeout(void *) {
	if (device.fd() < 0) find_cameras();
}

void camera_lost() {
	if (recorder.active()) stop_recording();
	no_picture(_("The camera is gone."));
	cameras.clear();
	camera_choice->clear();
	modes.clear();
	size_choice->clear();
	Fl::remove_timeout(search_timeout);
	Fl::add_timeout(SEARCH_TIME, search_timeout);
	update_controls();
}

void frame_ready(FL_SOCKET, void *) {
	const camera::Got got = device.read(frame);
	if (got == camera::Got::LOST) {
		camera_lost();
		return;
	}
	if (got != camera::Got::FRAME) return;
	const bool first = !have_frame;
	have_frame = true;
	opened_at = Clock::now();
	if (recorder.active() && !stopping) recorder.add(frame);
	if (first) {
		update_controls();
		// the space bar then takes the photo, instead of opening a list
		photo_button->take_focus();
	}
	view->redraw();
}

// -- photos and videos -------------------------------------------------------------------

void take_photo() {
	if (!have_frame) return;
	const std::string dir = media_dir("XDG_PICTURES_DIR", "Pictures");
	const std::string path =
	    dir.empty() ? std::string() : camera::new_file(dir, _("Photo"), ".jpg", std::time(nullptr));
	if (path.empty() || !camera::save_jpeg(path, frame)) {
		say(_("Can't save the photo."));
		return;
	}
	last_file = path;
	say(std::string(_("Saved: ")) + path);
	update_controls();
}

void countdown_timeout(void *) {
	if (countdown <= 0) return;
	if (--countdown == 0) {
		take_photo();
		update_controls();
	} else
		Fl::repeat_timeout(1.0, countdown_timeout);
	view->redraw();
}

void photo_cb(Fl_Widget *, void *) {
	if (countdown > 0) {
		countdown = 0;
		Fl::remove_timeout(countdown_timeout);
	} else {
		const int d = std::clamp(delay_choice->value(), 0, int(std::size(DELAYS)) - 1);
		if (DELAYS[d] == 0) take_photo();
		else {
			countdown = DELAYS[d];
			Fl::add_timeout(1.0, countdown_timeout);
		}
	}
	update_controls();
}

void recording_tick(void *) {
	if (!recorder.poll()) {
		view->redraw();
		Fl::repeat_timeout(TICK, recording_tick);
		return;
	}
	const bool asked = stopping;
	stopping = false;
	std::error_code error;
	const bool written = fs::file_size(video_file, error) > 0 && !error;
	if (recorder.succeeded() && written && asked) {
		last_file = video_file;
		say(std::string(_("Saved: ")) + video_file);
	} else {
		std::string text = _("The video could not be recorded.");
		if (sound_check->value()) text += std::string(" ") + _("Try again without sound.");
		if (!recorder.error().empty()) text += "\n" + recorder.error();
		// a file that was not completed cannot be played
		fs::remove(video_file, error);
		say(text);
	}
	update_controls();
	if (closing) win->hide();
}

void stop_recording() {
	if (!recorder.active() || stopping) return;
	stopping = true;
	recorder.finish();
	say(_("Saving the video..."));
	update_controls();
}

void start_recording() {
	if (!have_frame || recorder.active()) return;
	const std::string dir = media_dir("XDG_VIDEOS_DIR", "Videos");
	if (!dir.empty()) video_file = camera::new_file(dir, _("Video"), ".mp4", std::time(nullptr));
	const camera::Mode &mode = device.mode();
	if (dir.empty() || !recorder.start(camera::video_command(mode.width, mode.height, mode.fps,
	                                                         sound_check->value() != 0, video_file))) {
		say(_("The video could not be recorded."));
		return;
	}
	stopping = false;
	video_start = Clock::now();
	say(_("Recording..."));
	Fl::add_timeout(TICK, recording_tick);
	update_controls();
}

void video_cb(Fl_Widget *, void *) {
	if (recorder.active()) stop_recording();
	else start_recording();
}

// -- the window --------------------------------------------------------------------------

void camera_cb(Fl_Widget *, void *) { choose_camera(); }
void size_cb(Fl_Widget *, void *) { open_mode(); }
void mirror_cb(Fl_Widget *, void *) { view->redraw(); }
void open_cb(Fl_Widget *, void *) {
	if (!last_file.empty()) open_path(last_file);
}

void folder_cb(Fl_Widget *, void *) {
	const std::string dir = media_dir("XDG_PICTURES_DIR", "Pictures");
	if (!dir.empty()) open_path(dir);
}

void silent_check(void *) {
	if (device.fd() >= 0 && !recorder.active() && since(opened_at) > SILENT_TIME) {
		have_frame = false;
		view->message = _("The camera gives no picture.");
		update_controls();
	}
	Fl::repeat_timeout(1.0, silent_check);
}

void close_cb(Fl_Widget *, void *) {
	// the video being recorded is saved first
	if (recorder.active()) {
		closing = true;
		stop_recording();
		return;
	}
	win->hide();
}

void make_window() {
	constexpr int W = 720, H = 560;
	win = new edelib::Window(W, H, _("Camera"));
	view = new View(0, 0, W, H - 150);

	auto *bottom = new Fl_Group(0, H - 150, W, 150);
	camera_choice = new Fl_Choice(10, H - 126, 320, 26, _("Camera"));
	camera_choice->align(FL_ALIGN_TOP_LEFT);
	camera_choice->callback(camera_cb);
	size_choice = new Fl_Choice(340, H - 126, 180, 26, _("Size"));
	size_choice->align(FL_ALIGN_TOP_LEFT);
	size_choice->callback(size_cb);
	delay_choice = new Fl_Choice(530, H - 126, W - 540, 26, _("Self-timer"));
	delay_choice->align(FL_ALIGN_TOP_LEFT);
	add_entry(delay_choice, _("Off"));
	add_entry(delay_choice, _("3 seconds"));
	add_entry(delay_choice, _("10 seconds"));
	delay_choice->value(0);

	mirror_check = new Fl_Check_Button(10, H - 92, 250, 24, _("&Mirror the view"));
	mirror_check->value(1);
	mirror_check->callback(mirror_cb);
	sound_check = new Fl_Check_Button(270, H - 92, 300, 24, _("Record so&und"));
	sound_check->value(1);

	photo_button = new Fl_Button(10, H - 62, 170, 30, "");
	photo_button->shortcut(' ');
	photo_button->callback(photo_cb);
	edelib::button_icon(photo_button, "camera-photo");
	video_button = new Fl_Button(190, H - 62, 170, 30, "");
	video_button->shortcut(FL_CTRL + 'r');
	video_button->callback(video_cb);
	edelib::button_icon(video_button, "media-record");
	open_button = new Fl_Button(W - 300, H - 62, 140, 30, _("&Open last"));
	edelib::button_icon(open_button, "document-open");
	open_button->callback(open_cb);
	folder_button = new Fl_Button(W - 150, H - 62, 140, 30, _("Open &folder"));
	edelib::button_icon(folder_button, "folder-open");
	folder_button->callback(folder_cb);
	status_line = new Fl_Box(10, H - 30, W - 20, 30);
	status_line->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_WRAP | FL_ALIGN_CLIP);
	status_line->labelsize(FL_NORMAL_SIZE - 2);
	bottom->end();
	bottom->resizable(nullptr);

	win->end();
	win->resizable(view);
	win->size_range(W, 420);
	win->callback(close_cb);
}

void usage() {
	std::printf("%s", _("Usage: ede-camera\n\n"
	                    "Takes photos and records videos with the computer's camera.\n"));
}

}  // namespace

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-camera");

	for (int i = 1; i < argc; i++) {
		usage();
		return std::strcmp(argv[i], "--help") == 0 ? 0 : 1;
	}
	if (!edelib::single_instance("ede-camera", argc, argv)) return 0;
	// an ffmpeg that ends early must not end the program
	std::signal(SIGPIPE, SIG_IGN);

	fl_open_display();
	edelib::IconLoader::init();
	make_window();
	have_ffmpeg = edelib::have_program("ffmpeg");
	if (!have_ffmpeg) say(_("Recording video needs the program ffmpeg, which is not installed."));
	update_controls();
	win->show();
	find_cameras();
	Fl::add_timeout(1.0, silent_check);

	Fl::run();

	close_camera();
	delete win;
	edelib::IconLoader::shutdown();
	return 0;
}
