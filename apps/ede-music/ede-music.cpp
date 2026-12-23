// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// ede-music: a front end of the Music Player Daemon (library, queue and playlists). The music
// is played by mpd, so it goes on when the window is closed.

#include <edelib/ToolBar.h>
#include <edelib/Window.h>
#include <edelib/Nls.h>
#include <config.h>

#include "mpd.h"
#include "server.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Menu_Bar.H>
#include <FL/Fl_Multi_Browser.H>
#include <FL/Fl_Native_File_Chooser.H>
#include <FL/Fl_Return_Button.H>
#include <FL/Fl_Secret_Input.H>
#include <FL/Fl_Slider.H>
#include <FL/Fl_Tabs.H>
#include <FL/fl_ask.H>
#include <FL/platform.H>

#include <edelib/Db.h>
#include <edelib/Ede.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

namespace {

// mpd always writes a dot, whatever the locale; 0 for text that is not a number
double seconds(const std::string &text) {
	double value = 0;
	std::from_chars(text.data(), text.data() + text.size(), value);
	return value;
}

using mpd::Pairs;

mpd::Client client;
std::string server_setting, folder_setting, password;
bool own_server = false;

// What one line of a list stands for
struct Row {
	enum Kind { Up, Folder, Song, List } kind;
	std::string uri;  // path in the library or name of a playlist
	int pos = -1;     // queue
	int id = -1;
};

Fl_Double_Window *win;
Fl_Tabs *tabs;
Fl_Group *library_tab, *queue_tab, *lists_tab;
Fl_Multi_Browser *library, *queue, *lists;
Fl_Input *search;
Fl_Box *now_playing, *time_label, *status_line;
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
Fl_Check_Button *random_check, *repeat_check;
std::vector<Row> library_rows, queue_rows, list_rows;
std::string directory;  // shown in the library
std::string queue_version, playing_state, song_id;
double duration = 0;
bool updating_db = false;

void refresh_status();
void refresh_library();
void refresh_queue();
void refresh_lists();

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

// A command of the user: an error of the server goes to the status line
bool send(const std::string &line, Pairs *out = nullptr) {
	if (client.command(line, out)) return true;
	if (!client.error().empty()) say(client.error());
	return false;
}

std::string clock_text(double seconds) {
	const long s = seconds > 0 ? std::lround(std::floor(seconds)) : 0;
	char buf[32];
	if (s >= 3600) std::snprintf(buf, sizeof buf, "%ld:%02ld:%02ld", s / 3600, s / 60 % 60, s % 60);
	else std::snprintf(buf, sizeof buf, "%ld:%02ld", s / 60, s % 60);
	return buf;
}

std::string base_name(const std::string &uri) {
	const std::size_t slash = uri.rfind('/');
	return slash == std::string::npos ? uri : uri.substr(slash + 1);
}

// "Artist - Title", or the file name of a song without tags
std::string song_text(const Pairs &song) {
	const std::string title = mpd::value(song, "Title"), artist = mpd::value(song, "Artist");
	if (title.empty()) return base_name(mpd::value(song, "file"));
	return artist.empty() ? title : artist + " - " + title;
}

// A line of a browser: no format codes and no columns
void add_line(Fl_Multi_Browser *b, std::string text) {
	for (char &c : text)
		if (c == '\t' || c == '\n') c = ' ';
	b->add(("@." + text).c_str());
}

void refresh_library() {
	library->clear();
	library_rows.clear();
	if (!client.connected()) return;
	Pairs answer;
	const std::string needle = search->value();
	if (!needle.empty()) {
		if (!send("search any " + mpd::quote(needle) + " window 0:2000", &answer)) return;
	} else {
		if (!send("lsinfo " + mpd::quote(directory), &answer)) {
			directory.clear();
			return;
		}
		if (!directory.empty()) {
			add_line(library, "[..]");
			const std::size_t slash = directory.rfind('/');
			library_rows.push_back({Row::Up, slash == std::string::npos ? "" : directory.substr(0, slash)});
		}
	}
	auto found = mpd::records(answer, {"file", "directory", "playlist"});
	// folders first
	std::stable_partition(found.begin(), found.end(), [](const Pairs &r) { return r.front().first == "directory"; });
	for (const Pairs &r : found) {
		if (r.front().first == "directory") {
			add_line(library, "[" + base_name(r.front().second) + "]");
			library_rows.push_back({Row::Folder, r.front().second});
		} else if (r.front().first == "file") {
			std::string text = song_text(r);
			const double d = seconds(mpd::value(r, "duration"));
			if (d > 0) text += "   " + clock_text(d);
			add_line(library, text);
			library_rows.push_back({Row::Song, r.front().second});
		}
	}
}

void refresh_queue() {
	const int top = queue->topline();
	queue->clear();
	queue_rows.clear();
	Pairs answer;
	if (!client.connected() || !send("playlistinfo", &answer)) return;
	for (const Pairs &r : mpd::records(answer, {"file"})) {
		const int pos = std::atoi(mpd::value(r, "Pos").c_str()), id = std::atoi(mpd::value(r, "Id").c_str());
		const bool current = mpd::value(r, "Id") == song_id;
		std::string text = (current ? "> " : "   ") + song_text(r);
		const double d = seconds(mpd::value(r, "duration"));
		if (d > 0) text += "   " + clock_text(d);
		add_line(queue, text);
		queue_rows.push_back({Row::Song, mpd::value(r, "file"), pos, id});
	}
	queue->topline(top);
}

void refresh_lists() {
	lists->clear();
	list_rows.clear();
	Pairs answer;
	if (!client.connected() || !client.command("listplaylists", &answer)) return;
	for (const Pairs &r : mpd::records(answer, {"playlist"})) {
		add_line(lists, r.front().second);
		list_rows.push_back({Row::List, r.front().second});
	}
}

// ---- connection ----

std::string setting(const char *key) {
	edelib::Db db;
	return db.open_default() ? db.get(key, "") : "";
}

std::string music_folder() { return folder_setting.empty() ? music::default_music_folder() : folder_setting; }

// Tries the configured server; without one, those that may be running and then an own one
bool open_server() {
	own_server = false;
	if (!server_setting.empty()) return client.connect(server_setting, password);
	const char *host = std::getenv("MPD_HOST");
	if (host && *host && client.connect(host, password)) return true;
	if (client.connect(music::socket_path(), password)) {
		own_server = true;
		return true;
	}
	const char *run = std::getenv("XDG_RUNTIME_DIR");
	// The system-wide server some distributions run is not tried: its library is not the user's
	// (it can be chosen in the settings)
	if (run && client.connect(std::string(run) + "/mpd/socket", password)) return true;
	std::string error;
	std::error_code ec;
	const std::string folder = music_folder();
	std::filesystem::create_directories(folder, ec);
	if (!music::start_server(folder, error)) {
		say(std::string(_("Can't start the music server: ")) + error);
		return false;
	}
	for (int i = 0; i < 30; i++) {
		if (client.connect(music::socket_path())) {
			own_server = true;
			client.command("update");
			return true;
		}
		Fl::wait(0.1);
	}
	say(std::string(_("The music server does not answer: ")) + client.error());
	return false;
}

void connect_server() {
	say(_("Connecting..."));
	Fl::check();
	if (open_server()) say("");
	else if (!server_setting.empty()) say(std::string(_("Can't connect to the music server: ")) + client.error());
	queue_version.clear();
	directory.clear();
	refresh_status();
	refresh_library();
	refresh_lists();
}

// ---- the state of the player ----

void set_idle() {
	now_playing->copy_label(client.connected() ? _("Nothing is playing") : _("No music server"));
	time_label->copy_label("");
	seek->value(0);
	show_play(false);
}

void refresh_status() {
	Pairs st;
	if (!client.connected() || !client.command("status", &st)) {
		set_idle();
		return;
	}
	playing_state = mpd::value(st, "state");
	const std::string id = mpd::value(st, "songid"), version = mpd::value(st, "playlist");
	const bool song_changed = id != song_id;
	song_id = id;
	if (version != queue_version || song_changed) {
		queue_version = version;
		refresh_queue();
	}
	show_play(playing_state == "play");
	if (!Fl::pushed() || Fl::pushed() != volume) {
		const std::string v = mpd::value(st, "volume");
		if (v.empty() || v == "-1") volume->deactivate();
		else {
			volume->activate();
			volume->value(std::atoi(v.c_str()));
		}
	}
	random_check->value(mpd::value(st, "random") == "1");
	repeat_check->value(mpd::value(st, "repeat") == "1");
	const bool was_updating = updating_db;
	updating_db = !mpd::value(st, "updating_db").empty();
	if (updating_db && !was_updating) say(_("Reading the music folder..."));
	if (!updating_db && was_updating) {
		say("");
		refresh_library();
	}
	const std::string error = mpd::value(st, "error");
	if (!error.empty()) {
		say(error);
		client.command("clearerror");
	}
	if (playing_state == "stop" || id.empty()) {
		set_idle();
		return;
	}
	Pairs song;
	if (song_changed || std::string(now_playing->label()).empty() || now_playing->label() == std::string(_("Nothing is playing")))
		if (client.command("currentsong", &song)) now_playing->copy_label(literal(song_text(song)).c_str());
	const double elapsed = seconds(mpd::value(st, "elapsed"));
	duration = seconds(mpd::value(st, "duration"));
	seek->range(0, duration > 0 ? duration : 1);
	if (Fl::pushed() != seek) seek->value(elapsed);
	time_label->copy_label((clock_text(elapsed) + " / " + clock_text(duration)).c_str());
}

void tick(void *) {
	// a server that stopped is looked for again only when asked (Music, Reconnect)
	const bool was = client.connected();
	refresh_status();
	if (was && !client.connected()) say(_("The connection with the music server was lost."));
	Fl::repeat_timeout(0.5, tick);
}

// ---- actions ----

std::vector<const Row *> chosen(Fl_Multi_Browser *b, const std::vector<Row> &rows) {
	std::vector<const Row *> out;
	for (int i = 1; i <= b->size() && i <= int(rows.size()); i++)
		if (b->selected(i)) out.push_back(&rows[i - 1]);
	return out;
}

void add_selection(bool play) {
	Pairs st;
	if (!client.command("status", &st)) return;
	const int first_new = std::atoi(mpd::value(st, "playlistlength").c_str());
	int added = 0;
	for (const Row *r : chosen(library, library_rows))
		if (r->kind == Row::Folder || r->kind == Row::Song) added += send("add " + mpd::quote(r->uri));
	if (play && added) send("play " + std::to_string(first_new));
	refresh_status();
}

void library_cb(Fl_Widget *, void *) {
	const int line = library->value();
	if (Fl::event_clicks() == 0 || line < 1 || line > int(library_rows.size())) return;
	Fl::event_clicks(0);
	const Row r = library_rows[line - 1];
	if (r.kind == Row::Up || r.kind == Row::Folder) {
		directory = r.uri;
		refresh_library();
	} else
		add_selection(true);
}

void queue_cb(Fl_Widget *, void *) {
	const int line = queue->value();
	if (Fl::event_clicks() == 0 || line < 1 || line > int(queue_rows.size())) return;
	Fl::event_clicks(0);
	send("playid " + std::to_string(queue_rows[line - 1].id));
	refresh_status();
}

void load_list(bool replace) {
	const auto c = chosen(lists, list_rows);
	if (c.empty()) return;
	if (replace) send("clear");
	for (const Row *r : c) send("load " + mpd::quote(r->uri));
	if (replace) send("play");
	refresh_status();
}

void lists_cb(Fl_Widget *, void *) {
	if (Fl::event_clicks() == 0 || lists->value() < 1) return;
	Fl::event_clicks(0);
	load_list(true);
}

void add_cb(Fl_Widget *, void *) { add_selection(false); }
void play_now_cb(Fl_Widget *, void *) { add_selection(true); }
void remove_cb(Fl_Widget *, void *) {
	for (const Row *r : chosen(queue, queue_rows)) send("deleteid " + std::to_string(r->id));
	refresh_status();
}
void clear_cb(Fl_Widget *, void *) {
	send("clear");
	refresh_status();
}
void save_list_cb(Fl_Widget *, void *) {
	if (queue_rows.empty()) return;
	const char *name = fl_input("%s", "", _("Name of the playlist:"));
	if (!name || !*name) return;
	const std::string n = name;
	Pairs none;
	if (!client.command("save " + mpd::quote(n), &none)) {
		if (fl_choice(_("The playlist \"%s\" exists. Replace it?"), fl_cancel, _("Replace"), nullptr, n.c_str()) != 1) return;
		send("rm " + mpd::quote(n));
		send("save " + mpd::quote(n));
	}
	refresh_lists();
}
void load_cb(Fl_Widget *, void *) { load_list(true); }
void append_cb(Fl_Widget *, void *) { load_list(false); }
void delete_list_cb(Fl_Widget *, void *) {
	const auto c = chosen(lists, list_rows);
	if (c.empty()) return;
	if (fl_choice(_("Delete the playlist \"%s\"?"), fl_cancel, _("Delete"), nullptr, c.front()->uri.c_str()) != 1) return;
	for (const Row *r : c) send("rm " + mpd::quote(r->uri));
	refresh_lists();
}

void play_cb(Fl_Widget *, void *) {
	send(playing_state == "play" ? "pause 1" : "play");
	refresh_status();
}
void stop_cb(Fl_Widget *, void *) {
	send("stop");
	refresh_status();
}
void prev_cb(Fl_Widget *, void *) {
	send("previous");
	refresh_status();
}
void next_cb(Fl_Widget *, void *) {
	send("next");
	refresh_status();
}
void seek_cb(Fl_Widget *, void *) {
	if (duration > 0) send("seekcur " + std::to_string(std::lround(seek->value())));
}
void volume_cb(Fl_Widget *, void *) { send("setvol " + std::to_string(std::lround(volume->value()))); }
void random_cb(Fl_Widget *, void *) { send(random_check->value() ? "random 1" : "random 0"); }
void repeat_cb(Fl_Widget *, void *) { send(repeat_check->value() ? "repeat 1" : "repeat 0"); }
void search_cb(Fl_Widget *, void *) { refresh_library(); }
void update_cb(Fl_Widget *, void *) {
	send("update");
	refresh_status();
}
void reconnect_cb(Fl_Widget *, void *) { connect_server(); }
void stop_server_cb(Fl_Widget *, void *) {
	if (!own_server) {
		fl_message("%s", _("This music server was not started by ede-music."));
		return;
	}
	client.close();
	std::string error;
	if (!music::stop_server(error)) say(error);
	else say(_("The music server was stopped."));
}
void quit_cb(Fl_Widget *, void *) { win->hide(); }

// ---- settings ----

void settings_cb(Fl_Widget *, void *) {
	Fl_Double_Window d(460, 190, _("Settings"));
	Fl_Input server(150, 10, 300, 25, _("Server:"));
	Fl_Secret_Input pass(150, 45, 300, 25, _("Password:"));
	Fl_Input folder(150, 80, 215, 25, _("Music folder:"));
	Fl_Button browse(370, 80, 80, 25, _("Choose..."));
	Fl_Box hint(10, 112, 440, 30, _("Leave the server empty to use a music server of your own."));
	hint.align(FL_ALIGN_INSIDE | FL_ALIGN_WRAP);
	Fl_Return_Button ok(240, 150, 100, 28, fl_ok);
	Fl_Button cancel(350, 150, 100, 28, fl_cancel);
	d.end();
	d.set_modal();
	server.value(server_setting.c_str());
	pass.value(password.c_str());
	folder.value(music_folder().c_str());
	server.tooltip(_("A socket path or host:port"));
	pass.tooltip(_("Kept only while the program runs"));
	browse.callback(
	    [](Fl_Widget *, void *p) {
		    Fl_Native_File_Chooser fc;
		    fc.title(_("Music folder"));
		    fc.type(Fl_Native_File_Chooser::BROWSE_DIRECTORY);
		    if (fc.show() == 0) static_cast<Fl_Input *>(p)->value(fc.filename());
	    },
	    &folder);
	bool accepted = false;
	ok.callback([](Fl_Widget *w, void *p) { *static_cast<bool *>(p) = true; w->window()->hide(); }, &accepted);
	cancel.callback([](Fl_Widget *w, void *) { w->window()->hide(); });
	d.show();
	while (d.shown()) Fl::wait();
	if (!accepted) return;

	const std::string new_server = server.value(), new_folder = folder.value();
	edelib::Db db;
	if (!db.open_default(true) || !db.set("music.server", new_server) ||
	    !db.set("music.folder", new_folder == music::default_music_folder() ? "" : new_folder)) {
		fl_alert(_("Can't save the setting:\n%s"), db.error().c_str());
		return;
	}
	const bool folder_changed = new_folder != music_folder();
	server_setting = new_server;
	folder_setting = new_folder == music::default_music_folder() ? "" : new_folder;
	password = pass.value();
	// the own server reads its folder only when it starts
	if (folder_changed && own_server) {
		client.close();
		std::string error;
		music::stop_server(error);
		for (int i = 0; i < 20; i++) Fl::wait(0.05);
		if (!music::start_server(music_folder(), error)) say(error);
		for (int i = 0; i < 20; i++) Fl::wait(0.05);
	}
	connect_server();
}

Fl_Menu_Item menu[] = {
    {N_("&Music"), 0, nullptr, nullptr, FL_SUBMENU},
    {N_("&Settings..."), 0, settings_cb},
    {N_("&Update the library"), FL_F + 5, update_cb},
    {N_("&Reconnect"), 0, reconnect_cb},
    {N_("S&top the music server"), 0, stop_server_cb, nullptr, FL_MENU_DIVIDER},
    {N_("&Quit"), FL_CTRL + 'q', quit_cb},
    {nullptr},
    {N_("&Playback"), 0, nullptr, nullptr, FL_SUBMENU},
    {N_("&Play or pause"), FL_CTRL + 'p', play_cb},
    {N_("&Stop"), FL_CTRL + 's', stop_cb},
    {N_("P&revious"), FL_CTRL + FL_Left, prev_cb},
    {N_("&Next"), FL_CTRL + FL_Right, next_cb},
    {nullptr},
    {nullptr}};

Fl_Button *button(int x, int y, int w, const char *label, Fl_Callback *cb, const char *tip = nullptr) {
	auto *b = new Fl_Button(x, y, w, 26, label);
	b->callback(cb);
	if (tip) b->tooltip(tip);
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
	EDE_APPLICATION("ede-music");

	int first = 1;
	Fl::args(argc, argv, first);
	if (first < argc) {
		std::printf(_("Usage: ede-music\n\nLibrary, queue and playlists of the Music Player Daemon (mpd).\n"));
		return std::strcmp(argv[first], "--help") == 0 ? 0 : 1;
	}
	server_setting = setting("music.server");
	folder_setting = setting("music.folder");

	fl_open_display();
	constexpr int W = 640, H = 480, MB = 25, BOTTOM = 104;
	win = new edelib::Window(W, H, _("Music"));
	auto *bar = new Fl_Menu_Bar(0, 0, W, MB);
	ede_translate_menu(menu);
	bar->menu(menu);

	const int TY = MB + 4, TH = H - MB - 4 - BOTTOM, CY = TY + 24, CH = TH - 24;
	tabs = new Fl_Tabs(0, TY, W, TH);

	library_tab = new Fl_Group(0, CY, W, CH, _("Library"));
	search = new Fl_Input(80, CY + 4, W - 85, 25, _("Search:"));
	search->when(FL_WHEN_CHANGED);
	search->callback(search_cb);
	library = new Fl_Multi_Browser(5, CY + 33, W - 10, CH - 66);
	library->callback(library_cb);
	auto *lb = new Fl_Group(0, CY + CH - 30, W, 30);
	edelib::button_icon(button(5, CY + CH - 29, 130, _("Add to queue"), add_cb), "list-add");
	edelib::button_icon(button(140, CY + CH - 29, 130, _("Play now"), play_now_cb), "media-playback-start");
	auto *lbs = new Fl_Box(275, CY + CH - 29, W - 280, 26);
	lb->resizable(lbs);
	lb->end();
	library_tab->resizable(library);
	library_tab->end();

	queue_tab = new Fl_Group(0, CY, W, CH, _("Queue"));
	queue = new Fl_Multi_Browser(5, CY + 4, W - 10, CH - 37);
	queue->callback(queue_cb);
	auto *qb = new Fl_Group(0, CY + CH - 30, W, 30);
	edelib::button_icon(button(5, CY + CH - 29, 130, _("Remove"), remove_cb), "list-remove");
	edelib::button_icon(button(140, CY + CH - 29, 130, _("Clear"), clear_cb), "edit-clear");
	edelib::button_icon(button(275, CY + CH - 29, 150, _("Save as playlist..."), save_list_cb), "document-save");
	auto *qbs = new Fl_Box(430, CY + CH - 29, W - 435, 26);
	qb->resizable(qbs);
	qb->end();
	queue_tab->resizable(queue);
	queue_tab->end();

	lists_tab = new Fl_Group(0, CY, W, CH, _("Playlists"));
	lists = new Fl_Multi_Browser(5, CY + 4, W - 10, CH - 37);
	lists->callback(lists_cb);
	auto *pb = new Fl_Group(0, CY + CH - 30, W, 30);
	edelib::button_icon(button(5, CY + CH - 29, 130, _("Play"), load_cb), "media-playback-start");
	edelib::button_icon(button(140, CY + CH - 29, 130, _("Add to queue"), append_cb), "list-add");
	edelib::button_icon(button(275, CY + CH - 29, 130, _("Delete"), delete_list_cb), "edit-delete");
	auto *pbs = new Fl_Box(410, CY + CH - 29, W - 415, 26);
	pb->resizable(pbs);
	pb->end();
	lists_tab->resizable(lists);
	lists_tab->end();
	tabs->end();

	const int BY = H - BOTTOM;
	auto *bottom = new Fl_Group(0, BY, W, BOTTOM);
	now_playing = new Fl_Box(8, BY + 4, W - 16, 20);
	now_playing->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
	now_playing->labelfont(FL_HELVETICA_BOLD);
	seek = new Fl_Slider(8, BY + 28, W - 130, 16);
	seek->type(FL_HOR_NICE_SLIDER);
	seek->visible_focus(0);
	seek->callback(seek_cb);
	seek->when(FL_WHEN_RELEASE);
	time_label = new Fl_Box(W - 118, BY + 26, 110, 20);
	time_label->align(FL_ALIGN_INSIDE | FL_ALIGN_RIGHT);
	auto *controls = new Fl_Group(0, BY + 50, W, 28);
	icon(button(8, BY + 50, 34, "@|<", prev_cb, _("Previous")), "media-skip-backward");
	play_button = icon(button(44, BY + 50, 44, "@>", play_cb, _("Play or pause")), "media-playback-start");
	icon(button(90, BY + 50, 34, "@square", stop_cb, _("Stop")), "media-playback-stop");
	icon(button(126, BY + 50, 34, "@>|", next_cb, _("Next")), "media-skip-forward");
	random_check = new Fl_Check_Button(170, BY + 50, 100, 26, _("Random"));
	random_check->callback(random_cb);
	repeat_check = new Fl_Check_Button(272, BY + 50, 100, 26, _("Repeat"));
	repeat_check->callback(repeat_cb);
	auto *space = new Fl_Box(375, BY + 50, W - 375 - 190, 26);
	volume = new Fl_Slider(W - 128, BY + 55, 120, 16, _("Volume:"));
	volume->align(FL_ALIGN_LEFT);
	volume->type(FL_HOR_NICE_SLIDER);
	volume->visible_focus(0);
	volume->range(0, 100);
	volume->step(1);
	volume->callback(volume_cb);
	controls->resizable(space);
	controls->end();
	status_line = new Fl_Box(8, BY + 82, W - 16, 18);
	status_line->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
	auto *stretch = new Fl_Box(200, BY + 28, 100, 1);
	bottom->resizable(stretch);
	bottom->end();

	win->resizable(tabs);
	win->size_range(520, 340);
	win->end();
	win->callback([](Fl_Widget *, void *) {
		if (Fl::event() == FL_SHORTCUT && Fl::event_key() == FL_Escape) return;
		win->hide();
	});
	set_idle();
	win->show(argc, argv);
	connect_server();
	Fl::add_timeout(0.5, tick);
	return Fl::run();
}
