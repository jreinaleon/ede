// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// ede-remote: connects to other computers. RDP is done by FreeRDP's client, VNC by a window
// of our own (ede-remote --vnc-view) over libvncclient.

#include <edelib/Window.h>
#include <edelib/ToolBar.h>
#include <edelib/Child.h>
#include <edelib/IconLoader.h>
#include <edelib/MessageBox.h>
#include <edelib/Nls.h>
#include <edelib/Util.h>
#include <config.h>

#include "connection.h"
#include "viewer.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Hold_Browser.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Return_Button.H>
#include <FL/fl_ask.H>

#include <edelib/Ede.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <sys/mman.h>
#include <unistd.h>
#include <vector>

using remote::Connection;
using remote::Protocol;

namespace {

constexpr double POLL_TIME = 0.2;
// a session that fails sooner than this never got to work
constexpr auto TOO_SHORT = std::chrono::seconds(5);

struct Session {
	edelib::Child child;
	std::string name;
	bool rdp = false;
	std::chrono::steady_clock::time_point started;
};

Fl_Double_Window *win;
Fl_Hold_Browser *list;
Fl_Input *name_input, *address_input, *user_input, *domain_input;
Fl_Choice *protocol_choice;
Fl_Check_Button *full_box, *clipboard_box, *share_box, *sound_box, *view_box;
Fl_Button *new_button, *delete_button, *save_button, *connect_button;
Fl_Box *status_line;

std::vector<Connection> saved;
int current = -1;  // of `saved`; -1 is a new one
std::vector<std::unique_ptr<Session>> sessions;

std::string file_path() { return edelib::user_config_dir() + "/ede/remote-connections"; }

// '@' starts a format code in a browser and a symbol in a label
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

std::string rdp_client() {
	// wlfreerdp is being dropped by FreeRDP, so the SDL one comes first; never the X11 one
	for (const char *name : {"sdl-freerdp3", "sdl-freerdp", "wlfreerdp3", "wlfreerdp"})
		if (edelib::have_program(name)) return name;
	return {};
}

void enable(Fl_Widget *w, bool on) {
	if (on) w->activate();
	else w->deactivate();
}

void update_controls() {
	const bool rdp = protocol_choice->value() == 0;
	enable(domain_input, rdp);
	enable(share_box, rdp);
	enable(sound_box, rdp);
	enable(view_box, !rdp);
	enable(delete_button, current >= 0);
	enable(connect_button, *address_input->value() != '\0');
}

Connection from_form() {
	Connection c;
	c.name = name_input->value();
	c.protocol = protocol_choice->value() == 0 ? Protocol::RDP : Protocol::VNC;
	c.address = address_input->value();
	c.user = user_input->value();
	c.domain = domain_input->value();
	c.full_screen = full_box->value();
	c.clipboard = clipboard_box->value();
	c.share_home = share_box->value();
	c.sound = sound_box->value();
	c.view_only = view_box->value();
	if (c.name.empty()) c.name = c.address;
	return c;
}

void to_form(const Connection &c) {
	name_input->value(c.name.c_str());
	protocol_choice->value(c.protocol == Protocol::RDP ? 0 : 1);
	address_input->value(c.address.c_str());
	user_input->value(c.user.c_str());
	domain_input->value(c.domain.c_str());
	full_box->value(c.full_screen);
	clipboard_box->value(c.clipboard);
	share_box->value(c.share_home);
	sound_box->value(c.sound);
	view_box->value(c.view_only);
	update_controls();
}

void fill_list() {
	list->clear();
	for (const Connection &c : saved) list->add(label_safe(c.name).c_str());
	if (current >= 0) list->value(current + 1);
	update_controls();
}

bool check(const Connection &c) {
	if (remote::valid(c)) return true;
	edelib::alert(_("Write the address of the other computer, for example 192.168.1.20 or office:5900."));
	address_input->take_focus();
	return false;
}

void save_cb(Fl_Widget *, void *) {
	const Connection c = from_form();
	if (!check(c)) return;
	std::vector<Connection> next = saved;
	const auto same = std::ranges::find(next, c.name, &Connection::name);
	int index;
	if (current >= 0) {
		if (same != next.end() && same - next.begin() != current) {
			edelib::alert(_("There is already a connection with this name."));
			return;
		}
		next[std::size_t(current)] = c;
		index = current;
	} else if (same != next.end()) {
		if (!edelib::ask(_("Replace the saved connection with the same name?"))) return;
		*same = c;
		index = int(same - next.begin());
	} else {
		next.push_back(c);
		index = int(next.size()) - 1;
	}
	if (!remote::save_file(file_path(), next)) {
		edelib::alert(_("The connection could not be saved."));
		return;
	}
	saved = std::move(next);
	current = index;
	name_input->value(c.name.c_str());
	fill_list();
	say(_("Saved."));
}

void delete_cb(Fl_Widget *, void *) {
	if (current < 0 || !edelib::ask(_("Delete this saved connection?"))) return;
	std::vector<Connection> next = saved;
	next.erase(next.begin() + current);
	if (!remote::save_file(file_path(), next)) {
		edelib::alert(_("The connection could not be deleted."));
		return;
	}
	saved = std::move(next);
	current = -1;
	fill_list();
	to_form(Connection());
}

void report_rdp(const Session &session) {
	const std::string output = session.child.errors() + session.child.output();
	remote::RdpError error = remote::rdp_error(output);
	// the client's exit status is not zero after many normal endings: only a short life counts
	if (error == remote::RdpError::NONE && !session.child.succeeded() &&
	    std::chrono::steady_clock::now() - session.started < TOO_SHORT &&
	    output.find("ERRCONNECT_CONNECT_CANCELLED") == std::string::npos)
		error = remote::RdpError::OTHER;
	const char *text = nullptr;
	switch (error) {
		case remote::RdpError::NONE: return;
		case remote::RdpError::LOGON: text = _("The other computer did not accept the user or the password."); break;
		case remote::RdpError::UNREACHABLE: text = _("The other computer can't be reached."); break;
		case remote::RdpError::CERTIFICATE:
			text = _("The certificate of the other computer has changed, so the connection was refused. "
			         "If this is expected, remove its file from ~/.config/freerdp/server.");
			break;
		case remote::RdpError::OTHER: text = _("The connection failed."); break;
	}
	edelib::alert("%s\n\n%s", session.name.c_str(), text);
}

void poll_cb(void *) {
	for (std::size_t i = 0; i < sessions.size();) {
		if (!sessions[i]->child.poll()) {
			++i;
			continue;
		}
		// taken out first: the alert runs the loop again
		const std::unique_ptr<Session> ended = std::move(sessions[i]);
		sessions.erase(sessions.begin() + long(i));
		say("");
		if (ended->rdp) report_rdp(*ended);
		i = 0;
	}
	if (!sessions.empty()) Fl::repeat_timeout(POLL_TIME, poll_cb);
}

std::string own_program() {
	char path[4096];
	const ssize_t n = readlink("/proc/self/exe", path, sizeof(path) - 1);
	return n > 0 ? std::string(path, std::size_t(n)) : std::string("ede-remote");
}

// Not closed on exec: the child reads it by its number
int memory_file(const std::string &text) {
	const int fd = memfd_create("ede-remote", 0);
	if (fd < 0) return -1;
	if (write(fd, text.data(), text.size()) != ssize_t(text.size()) || lseek(fd, 0, SEEK_SET) != 0) {
		close(fd);
		return -1;
	}
	return fd;
}

void connect_cb(Fl_Widget *, void *) {
	const Connection c = from_form();
	if (!check(c)) return;
	auto session = std::make_unique<Session>();
	session->name = c.name;
	session->rdp = c.protocol == Protocol::RDP;
	std::vector<std::string> argv;
	std::string input;
	int arguments = -1;  // the file in memory FreeRDP reads them from
	if (session->rdp) {
		const std::string client = rdp_client();
		if (client.empty()) {
			edelib::alert(_("The FreeRDP client is not installed (package freerdp3-sdl)."));
			return;
		}
		const std::string question = std::string(_("Password for")) + " " + (c.user.empty() ? c.address : c.user) + ":";
		const char *password = fl_password("%s", "", question.c_str());
		if (!password) return;
		// a window that fits on this screen, with room for its title
		int sx, sy, sw, sh;
		Fl::screen_work_area(sx, sy, sw, sh);
		std::string text = remote::rdp_arguments(c, password, edelib::dir_home(), std::clamp(sw - 40, 640, 1920),
		                                         std::clamp(sh - 80, 480, 1080));
		if (text.empty()) {
			edelib::alert(_("The password has characters that can't be used."));
			return;
		}
		arguments = memory_file(text);
		std::fill(text.begin(), text.end(), '\0');
		if (arguments < 0) {
			edelib::alert(_("The connection could not be started."));
			return;
		}
		argv = {client, "/args-from:fd:" + std::to_string(arguments)};
		// a question asked on a terminal (a certificate that changed) gets "no", never a wait
		input = "n\nn\nn\n";
	} else {
		input = remote::write_connections({c});
		argv = {own_program(), "--vnc-view"};
	}
	session->started = std::chrono::steady_clock::now();
	const bool started = session->child.start(argv, input);
	if (arguments >= 0) close(arguments);
	if (!started) {
		edelib::alert(_("The connection could not be started."));
		return;
	}
	if (sessions.empty()) Fl::add_timeout(POLL_TIME, poll_cb);
	sessions.push_back(std::move(session));
	say(std::string(_("Connecting to")) + " " + c.name + "...");
}

void list_cb(Fl_Widget *, void *) {
	const int line = list->value();
	if (line <= 0 || line > int(saved.size())) {
		if (current >= 0) list->value(current + 1);
		return;
	}
	current = line - 1;
	to_form(saved[std::size_t(current)]);
	say("");
	if (Fl::event_clicks() > 0) {
		Fl::event_clicks(0);
		connect_cb(nullptr, nullptr);
	}
}

void build_window() {
	win = new edelib::Window(620, 410, _("Remote Desktop"));
	list = new Fl_Hold_Browser(10, 10, 190, 355);
	list->callback(list_cb);
	list->when(FL_WHEN_RELEASE_ALWAYS);
	new_button = new Fl_Button(10, 372, 92, 28, _("New"));
	edelib::button_icon(new_button, "list-add");
	delete_button = new Fl_Button(108, 372, 92, 28, _("Delete"));
	edelib::button_icon(delete_button, "edit-delete");

	const int x = 320, w = 290;
	name_input = new Fl_Input(x, 10, w, 26, _("Name:"));
	protocol_choice = new Fl_Choice(x, 44, w, 26, _("Protocol:"));
	protocol_choice->add("Windows (RDP)");
	protocol_choice->add("VNC");
	address_input = new Fl_Input(x, 78, w, 26, _("Address:"));
	address_input->tooltip(_("Name or IP address, with :port if it is not the usual one"));
	user_input = new Fl_Input(x, 112, w, 26, _("User:"));
	domain_input = new Fl_Input(x, 146, w, 26, _("Domain:"));
	full_box = new Fl_Check_Button(x, 182, w, 24, _("Full screen"));
	clipboard_box = new Fl_Check_Button(x, 206, w, 24, _("Share the clipboard"));
	sound_box = new Fl_Check_Button(x, 230, w, 24, _("Hear its sound"));
	share_box = new Fl_Check_Button(x, 254, w, 24, _("Let it use my home folder"));
	view_box = new Fl_Check_Button(x, 278, w, 24, _("Only watch"));
	status_line = new Fl_Box(210, 305, 400, 60);
	status_line->align(Fl_Align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_WRAP));
	save_button = new Fl_Button(390, 372, 100, 28, _("Save"));
	edelib::button_icon(save_button, "document-save");
	connect_button = new Fl_Return_Button(500, 372, 110, 28, _("Connect"));
	edelib::button_icon(connect_button, "network-connect");
	win->end();

	save_button->callback(save_cb);
	delete_button->callback(delete_cb);
	connect_button->callback(connect_cb);
	new_button->callback([](Fl_Widget *, void *) {
		current = -1;
		list->value(0);
		to_form(Connection());
		say("");
		address_input->take_focus();
	});
	protocol_choice->callback([](Fl_Widget *, void *) { update_controls(); });
	address_input->callback([](Fl_Widget *, void *) { update_controls(); });
	address_input->when(FL_WHEN_CHANGED);
	// sessions still open keep the program alive, out of sight (see main)
	win->callback([](Fl_Widget *, void *) { win->hide(); });
}

}

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-remote");
	// for the SDL client: Wayland, never XWayland
	setenv("SDL_VIDEODRIVER", "wayland", 1);
	setenv("SDL_VIDEO_DRIVER", "wayland", 1);
	edelib::IconLoader::init();

	if (argc > 1 && std::strcmp(argv[1], "--vnc-view") == 0) {
		std::string text;
		char buf[4096];
		ssize_t n;
		while (text.size() < sizeof(buf) * 4 && (n = read(0, buf, sizeof(buf))) > 0) text.append(buf, std::size_t(n));
		const std::vector<Connection> given = remote::read_connections(text);
		return given.size() == 1 ? run_viewer(given.front()) : 1;
	}

	Connection asked;
	const bool from_url = argc > 1 && remote::parse_url(argv[1], asked);
	if (argc > 1 && !from_url) {
		std::fprintf(stderr, "%s\n", _("Usage: ede-remote [vnc://host[:port] | rdp://[user@]host[:port]]"));
		return 1;
	}

	saved = remote::load_file(file_path());
	build_window();
	fill_list();
	// an address given from outside only fills the form: connecting is the user's choice
	if (from_url) to_form(asked);
	else if (!saved.empty()) {
		current = 0;
		list->value(1);
		to_form(saved.front());
	} else to_form(Connection());
	win->show(1, argv);
	while (win->shown() || !sessions.empty()) Fl::wait(1.0);
	return 0;
}
