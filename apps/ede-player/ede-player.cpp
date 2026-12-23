// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// ede-player: the control window of mpv. mpv plays and shows the picture in a window of its
// own; this program holds the list and the controls and talks to it through its JSON IPC.

#include <edelib/ToolBar.h>
#include <edelib/Window.h>
#include <edelib/Nls.h>
#include <config.h>

#include "mpv.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Hold_Browser.H>
#include <FL/Fl_Menu_Bar.H>
#include <FL/Fl_Native_File_Chooser.H>
#include <FL/Fl_Slider.H>
#include <FL/fl_ask.H>
#include <FL/platform.H>

#include <edelib/Db.h>
#include <edelib/Ede.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <unistd.h>
#include <vector>

namespace {

using nlohmann::json;

// The list takes no keys: they are the shortcuts of the player (arrows seek, space pauses)
class PlayList : public Fl_Hold_Browser {
public:
	using Fl_Hold_Browser::Fl_Hold_Browser;
	int handle(int event) override {
		if (event == FL_FOCUS || event == FL_KEYBOARD) return 0;
		return Fl_Hold_Browser::handle(event);
	}
};

player::Mpv mpv;
std::vector<std::string> pending;  // to open once mpv answers
bool pending_replace = true;
int connect_tries = 0;

double position = 0, duration = 0, volume_now = 100;
bool paused = false, idle = true;

Fl_Double_Window *win;
Fl_Hold_Browser *list;
Fl_Slider *seek, *volume;
Fl_Button *play_button;

// the play button shows what a press would do
void show_play(bool playing) {
	static int shown = -1;
	if (shown == int(playing)) return;
	shown = int(playing);
	if (edelib::button_icon(play_button, playing ? "media-playback-pause" : "media-playback-start"))
		play_button->label(nullptr);
	else
		play_button->label(playing ? "@||" : "@>");
	play_button->redraw();
}
Fl_Box *title_box, *time_label, *status_line;

// FLTK reads '@' in a label as the start of a symbol
std::string literal(const std::string &text) {
	std::string out;
	for (char c : text) {
		out += c;
		if (c == '@') out += '@';
	}
	return out;
}

void say(const std::string &text) { status_line->copy_label(literal(text).c_str()); }

void show_time() {
	if (idle) {
		time_label->copy_label("");
		seek->value(0);
		return;
	}
	time_label->copy_label((player::clock_text(position) + " / " + player::clock_text(duration)).c_str());
	seek->range(0, duration > 0 ? duration : 1);
	if (Fl::pushed() != seek) seek->value(position);
}

void show_state() {
	show_play(!(idle || paused));
	if (idle) title_box->copy_label(_("Nothing is playing"));
	show_time();
}

void save_volume() {
	edelib::Db db;
	if (db.open_default(true)) db.set("player.volume", std::to_string(std::lround(volume_now)));
}

void show_playlist(const json &entries) {
	const int top = list->topline(), chosen = list->value();
	list->clear();
	if (entries.is_array()) {
		for (const json &e : entries) {
			if (!e.is_object()) continue;
			std::string name = e.value("title", "");
			if (name.empty()) {
				const std::string file = e.value("filename", "");
				const std::size_t slash = file.rfind('/');
				name = slash == std::string::npos ? file : file.substr(slash + 1);
			}
			std::replace(name.begin(), name.end(), '\t', ' ');
			std::replace(name.begin(), name.end(), '\n', ' ');
			// "@.": no format codes
			list->add(((e.value("current", false) ? "@." "> " : "@." "   ") + name).c_str());
		}
	}
	list->topline(top);
	if (chosen <= list->size()) list->value(chosen);
	list->redraw();
}

void on_message(const json &j) {
	const std::string event = j.value("event", "");
	if (event == "end-file" && j.value("reason", "") == "error") {
		say(std::string(_("Can't play the file: ")) + j.value("file_error", ""));
		return;
	}
	if (event == "file-loaded") say("");
	if (event != "property-change") return;
	const std::string name = j.value("name", "");
	const json data = j.contains("data") ? j["data"] : json();
	const double number = data.is_number() ? data.get<double>() : 0;
	const bool flag = data.is_boolean() && data.get<bool>();
	if (name == "time-pos") {
		position = number;
		show_time();
	} else if (name == "duration") {
		duration = number;
		show_time();
	} else if (name == "pause") {
		paused = flag;
		show_state();
	} else if (name == "idle-active") {
		idle = flag;
		show_state();
	} else if (name == "media-title") {
		if (data.is_string()) title_box->copy_label(literal(data.get<std::string>()).c_str());
	} else if (name == "volume") {
		if (data.is_number() && number != volume_now) {
			volume_now = number;
			if (Fl::pushed() != volume) volume->value(number);
		}
	} else if (name == "playlist")
		show_playlist(data);
}

void lost() {
	idle = true;
	paused = false;
	position = duration = 0;
	list->clear();
	show_state();
}

void read_cb(FL_SOCKET, void *) {
	const int fd = mpv.fd();
	if (!mpv.read(on_message)) {
		// mpv was closed from its own window: it is started again with the next file
		Fl::remove_fd(fd);
		mpv.stop();
		lost();
	}
}

void load_pending() {
	const bool replace = pending_replace;
	for (std::size_t i = 0; i < pending.size(); i++)
		mpv.command({"loadfile", pending[i], replace && i == 0 ? "replace" : "append-play"});
	if (replace && !pending.empty()) mpv.set("pause", false);
	pending.clear();
}

void connect_cb(void *) {
	if (mpv.connect()) {
		Fl::add_fd(mpv.fd(), FL_READ, read_cb);
		for (const char *p : {"time-pos", "duration", "pause", "idle-active", "media-title", "volume", "playlist"})
			mpv.observe(p);
		mpv.set("volume", volume_now);
		load_pending();
		return;
	}
	if (++connect_tries > 100 || !mpv.running()) {
		say(_("mpv did not start."));
		mpv.stop();
		pending.clear();
		return;
	}
	Fl::repeat_timeout(0.05, connect_cb);
}

std::string socket_path() {
	const char *run = std::getenv("XDG_RUNTIME_DIR");
	return std::string(run && *run ? run : "/tmp") + "/ede-player-" + std::to_string(getpid()) + ".sock";
}

void open_files(const std::vector<std::string> &files, bool replace) {
	if (files.empty()) return;
	if (mpv.connected()) {
		pending = files;
		pending_replace = replace;
		load_pending();
		return;
	}
	const bool starting = Fl::has_timeout(connect_cb);
	if (replace || !starting) {
		pending = files;
		pending_replace = true;
	} else
		pending.insert(pending.end(), files.begin(), files.end());
	if (starting) return;
	if (!mpv.start(socket_path())) {
		say(std::string(_("Can't start mpv: ")) + mpv.error());
		pending.clear();
		return;
	}
	connect_tries = 0;
	Fl::add_timeout(0.05, connect_cb);
}

std::vector<std::string> choose(const char *title) {
	Fl_Native_File_Chooser fc;
	fc.title(title);
	fc.type(Fl_Native_File_Chooser::BROWSE_MULTI_FILE);
	const std::string filter = std::string(_("Video and audio")) +
	                           "\t*.{mp4,mkv,webm,avi,mov,mpg,mpeg,ogv,m4v,wmv,flv,ts,mp3,ogg,opus,flac,wav,m4a,aac}\n";
	fc.filter(filter.c_str());
	std::vector<std::string> out;
	if (fc.show() == 0)
		for (int i = 0; i < fc.count(); i++) out.push_back(player::media_address(fc.filename(i)));
	return out;
}

// ---- actions ----

void open_cb(Fl_Widget *, void *) { open_files(choose(_("Open")), true); }
void add_cb(Fl_Widget *, void *) { open_files(choose(_("Add to the list")), false); }
void address_cb(Fl_Widget *, void *) {
	const char *a = fl_input("%s", "https://", _("Address of the video or the stream:"));
	if (!a) return;
	const std::string s = a;
	if (s.find("://") == std::string::npos || s == "https://") return;
	open_files({s}, true);
}
void subtitles_cb(Fl_Widget *, void *) {
	if (idle) return;
	Fl_Native_File_Chooser fc;
	fc.title(_("Load subtitles"));
	fc.type(Fl_Native_File_Chooser::BROWSE_FILE);
	const std::string filter = std::string(_("Subtitles")) + "\t*.{srt,ass,ssa,sub,vtt}\n";
	fc.filter(filter.c_str());
	if (fc.show() == 0) mpv.command({"sub-add", player::media_address(fc.filename())});
}
void quit_cb(Fl_Widget *, void *) { win->hide(); }
void play_cb(Fl_Widget *, void *) {
	if (idle) {
		if (list->size()) mpv.command({"playlist-play-index", std::max(0, list->value() - 1)});
		else open_cb(nullptr, nullptr);
		return;
	}
	mpv.command({"cycle", "pause"});
}
void stop_cb(Fl_Widget *, void *) { mpv.command({"stop", "keep-playlist"}); }
void prev_cb(Fl_Widget *, void *) { mpv.command({"playlist-prev"}); }
void next_cb(Fl_Widget *, void *) { mpv.command({"playlist-next"}); }
void back_cb(Fl_Widget *, void *) { mpv.command({"seek", -10}); }
void forward_cb(Fl_Widget *, void *) { mpv.command({"seek", 10}); }
void fullscreen_cb(Fl_Widget *, void *) { mpv.command({"cycle", "fullscreen"}); }
void audio_cb(Fl_Widget *, void *) { mpv.command({"cycle", "audio"}); }
void sub_cb(Fl_Widget *, void *) { mpv.command({"cycle", "sub"}); }
void mute_cb(Fl_Widget *, void *) { mpv.command({"cycle", "mute"}); }
void speed_cb(Fl_Widget *, void *data) { mpv.set("speed", double(long(data)) / 100.0); }
void remove_cb(Fl_Widget *, void *) {
	if (list->value() > 0) mpv.command({"playlist-remove", list->value() - 1});
}
void clear_cb(Fl_Widget *, void *) { mpv.command({"playlist-clear"}); }
void seek_cb(Fl_Widget *, void *) {
	if (!idle) mpv.command({"seek", seek->value(), "absolute"});
}
void volume_cb(Fl_Widget *, void *) {
	volume_now = volume->value();
	mpv.set("volume", volume_now);
}
void list_cb(Fl_Widget *, void *) {
	if (Fl::event_clicks() == 0 || list->value() < 1) return;
	Fl::event_clicks(0);
	mpv.command({"playlist-play-index", list->value() - 1});
	mpv.set("pause", false);
}

Fl_Menu_Item menu[] = {
    {N_("&File"), 0, nullptr, nullptr, FL_SUBMENU},
    {N_("&Open..."), FL_CTRL + 'o', open_cb},
    {N_("&Add to the list..."), FL_CTRL + 'd', add_cb},
    {N_("Open a&ddress..."), FL_CTRL + 'u', address_cb},
    {N_("Load &subtitles..."), 0, subtitles_cb, nullptr, FL_MENU_DIVIDER},
    {N_("&Quit"), FL_CTRL + 'q', quit_cb},
    {nullptr},
    {N_("&Playback"), 0, nullptr, nullptr, FL_SUBMENU},
    {N_("&Play or pause"), ' ', play_cb},
    {N_("&Stop"), FL_CTRL + 's', stop_cb},
    {N_("P&revious"), FL_Page_Up, prev_cb},
    {N_("&Next"), FL_Page_Down, next_cb, nullptr, FL_MENU_DIVIDER},
    {N_("&Back 10 seconds"), FL_Left, back_cb},
    {N_("&Forward 10 seconds"), FL_Right, forward_cb},
    {N_("Speed &50%"), 0, speed_cb, (void *)50L},
    {N_("Speed &100%"), 0, speed_cb, (void *)100L},
    {N_("Speed 1&50%"), 0, speed_cb, (void *)150L},
    {nullptr},
    {N_("&Picture and sound"), 0, nullptr, nullptr, FL_SUBMENU},
    {N_("&Full screen"), 'f', fullscreen_cb},
    {N_("Next &audio track"), 'a', audio_cb},
    {N_("Next &subtitle track"), 's', sub_cb},
    {N_("&Mute"), 'm', mute_cb},
    {nullptr},
    {N_("&List"), 0, nullptr, nullptr, FL_SUBMENU},
    {N_("&Remove the chosen entry"), FL_Delete, remove_cb},
    {N_("&Clear"), 0, clear_cb},
    {nullptr},
    {nullptr}};

// Files dropped on the window are opened
class PlayerWindow : public edelib::Window {
public:
	PlayerWindow(int w, int h, const char *title) : edelib::Window(w, h, title) {}
	int handle(int event) override {
		switch (event) {
		case FL_KEYBOARD:
		case FL_SHORTCUT:
			// before FLTK uses the arrows to move between buttons
			if (!Fl::event_state(FL_CTRL | FL_ALT) && (Fl::event_key() == FL_Left || Fl::event_key() == FL_Right)) {
				mpv.command({"seek", Fl::event_key() == FL_Left ? -10 : 10});
				return 1;
			}
			break;
		case FL_DND_ENTER:
		case FL_DND_DRAG:
		case FL_DND_RELEASE:
		case FL_DND_LEAVE: return 1;
		case FL_PASTE: {
			std::vector<std::string> files;
			const std::string text(Fl::event_text(), std::size_t(Fl::event_length()));
			for (std::size_t pos = 0; pos < text.size();) {
				std::size_t end = text.find('\n', pos);
				if (end == std::string::npos) end = text.size();
				std::string line = text.substr(pos, end - pos);
				pos = end + 1;
				while (!line.empty() && line.back() == '\r') line.pop_back();
				if (line.rfind("file://", 0) == 0) {
					std::vector<char> buf(line.begin(), line.end());
					buf.push_back(0);
					fl_decode_uri(buf.data());
					line = buf.data() + 7;
				}
				if (!line.empty()) files.push_back(player::media_address(line));
			}
			open_files(files, true);
			return 1;
		}
		}
		return Fl_Double_Window::handle(event);
	}
};

Fl_Button *button(int x, int y, int w, const char *label, Fl_Callback *cb, const char *tip) {
	auto *b = new Fl_Button(x, y, w, 26, label);
	b->callback(cb);
	b->tooltip(tip);
	b->visible_focus(0);
	return b;
}

// the icon of the theme instead of the symbol, when there is one
Fl_Button *icon(Fl_Button *b, const char *name) {
	if (edelib::button_icon(b, name)) b->label(nullptr);
	return b;
}

}  // namespace

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-player");

	int first = 1;
	Fl::args(argc, argv, first);
	if (first < argc && std::strcmp(argv[first], "--help") == 0) {
		std::printf(_("Usage: ede-player [FILE or ADDRESS]...\n\nPlays video and audio with mpv.\n"));
		return 0;
	}
	std::vector<std::string> files;
	for (int i = first; i < argc; i++) files.push_back(player::media_address(argv[i]));
	{
		edelib::Db db;
		if (db.open_default()) volume_now = double(std::clamp(db.get_long("player.volume", 100), 0L, 100L));
	}

	fl_open_display();
	constexpr int W = 480, H = 360, MB = 25, BOTTOM = 84;
	win = new PlayerWindow(W, H, _("Video Player"));
	auto *bar = new Fl_Menu_Bar(0, 0, W, MB);
	ede_translate_menu(menu);
	bar->menu(menu);
	list = new PlayList(5, MB + 4, W - 10, H - MB - BOTTOM - 4);
	list->callback(list_cb);

	const int BY = H - BOTTOM;
	auto *bottom = new Fl_Group(0, BY, W, BOTTOM);
	title_box = new Fl_Box(8, BY + 2, W - 16, 20);
	title_box->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
	title_box->labelfont(FL_HELVETICA_BOLD);
	seek = new Fl_Slider(8, BY + 25, W - 140, 16);
	seek->type(FL_HOR_NICE_SLIDER);
	seek->visible_focus(0);
	seek->callback(seek_cb);
	seek->when(FL_WHEN_RELEASE);
	time_label = new Fl_Box(W - 128, BY + 23, 120, 20);
	time_label->align(FL_ALIGN_INSIDE | FL_ALIGN_RIGHT);
	auto *controls = new Fl_Group(0, BY + 46, W, 28);
	icon(button(8, BY + 46, 34, "@|<", prev_cb, _("Previous")), "media-skip-backward");
	play_button = icon(button(44, BY + 46, 44, "@>", play_cb, _("Play or pause")), "media-playback-start");
	icon(button(90, BY + 46, 34, "@square", stop_cb, _("Stop")), "media-playback-stop");
	icon(button(126, BY + 46, 34, "@>|", next_cb, _("Next")), "media-skip-forward");
	edelib::button_icon(button(172, BY + 46, 90, _("Full screen"), fullscreen_cb, nullptr), "view-fullscreen");
	auto *space = new Fl_Box(265, BY + 46, W - 265 - 180, 26);
	volume = new Fl_Slider(W - 108, BY + 51, 100, 16, _("Volume:"));
	volume->align(FL_ALIGN_LEFT);
	volume->type(FL_HOR_NICE_SLIDER);
	volume->visible_focus(0);
	volume->range(0, 100);
	volume->step(1);
	volume->value(volume_now);
	volume->callback(volume_cb);
	controls->resizable(space);
	controls->end();
	status_line = new Fl_Box(8, BY + 74, W - 16, 10);
	status_line->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
	status_line->labelsize(10);
	auto *stretch = new Fl_Box(150, BY + 25, 50, 1);
	bottom->resizable(stretch);
	bottom->end();

	win->resizable(list);
	win->size_range(460, 220);
	win->end();
	win->callback([](Fl_Widget *, void *) {
		if (Fl::event() == FL_SHORTCUT && Fl::event_key() == FL_Escape) return;
		win->hide();
	});
	show_state();
	win->show(1, argv);
	open_files(files, true);
	const int rc = Fl::run();
	save_volume();
	if (mpv.fd() >= 0) Fl::remove_fd(mpv.fd());
	mpv.stop();
	return rc;
}
