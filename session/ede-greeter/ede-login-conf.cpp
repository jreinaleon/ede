// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
// ede-login-conf: settings of the graphical login. It only reads; ede-login-admin writes.
#include "LoginConfig.h"

#include <FL/Fl.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Browser.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Color_Chooser.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_File_Chooser.H>
#include <FL/Fl_Shared_Image.H>
#include <FL/Fl_Spinner.H>
#include <FL/Fl_Tabs.H>

#include <edelib/Ede.h>
#include <edelib/MessageBox.h>
#include <edelib/Nls.h>
#include <edelib/Window.h>
#include <edelib/WindowUtils.h>

#include <algorithm>
#include <csignal>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;
EDELIB_NS_USING(alert)
EDELIB_NS_USING(message)
EDELIB_NS_USING(window_center_on_screen)

namespace {

KeyValues conf;
std::vector<std::string> users;
std::vector<Session> sessions;

edelib::Window *win;
Fl_Button *color_buttons[std::size(LOGIN_COLORS)], *save_button;
Fl_Check_Button *avatar_check, *session_check, *keyboard_check, *suspend_check;
Fl_Spinner *darken_spinner;
Fl_Input *image_input, *layouts_input;
Fl_Check_Button *clock_check, *remember_check, *list_check, *autologin_check, *enabled_check;
Fl_Spinner *font_spinner;
Fl_Check_Browser *hidden_browser;
Fl_Choice *auto_choice, *session_choice;
pid_t helper = 0;

void add_item(Fl_Choice *c, const std::string &label) {
	c->replace(c->add("x"), label.c_str());
}

void color_cb(Fl_Widget *w, void *) {
	uchar r, g, b;
	Fl::get_color(w->color(), r, g, b);
	if (fl_color_chooser(w->tooltip(), r, g, b)) {
		w->color(fl_rgb_color(r, g, b));
		w->redraw();
	}
}

// FLTK's own chooser, as in the desktop settings: the native one is a GTK dialog
void browse_cb(Fl_Widget *, void *) {
	const std::string start = *image_input->value() ? image_input->value() : EDE_WALLPAPERS "/";
	if (const char *file = fl_file_chooser(_("Background picture"), "*.{png,jpg,jpeg,svg}", start.c_str()))
		image_input->value(file);
}

std::string settings() {
	KeyValues kv;
	for (size_t i = 0; i < std::size(LOGIN_COLORS); i++) {
		uchar r, g, b;
		Fl::get_color(color_buttons[i]->color(), r, g, b);
		char color[8];
		std::snprintf(color, sizeof(color), "#%02x%02x%02x", r, g, b);
		kv[LOGIN_COLORS[i].first] = color;
	}
	kv["darken"] = std::to_string(static_cast<int>(darken_spinner->value()));
	kv["show_avatar"] = avatar_check->value() ? "1" : "0";
	kv["show_session"] = session_check->value() ? "1" : "0";
	kv["show_keyboard"] = keyboard_check->value() ? "1" : "0";
	kv["show_suspend"] = suspend_check->value() ? "1" : "0";
	kv["background_image"] = image_input->value();
	kv["show_clock"] = clock_check->value() ? "1" : "0";
	kv["font_size"] = std::to_string(static_cast<int>(font_spinner->value()));
	kv["remember_user"] = remember_check->value() ? "1" : "0";
	kv["show_user_list"] = list_check->value() ? "1" : "0";
	std::string hidden;
	for (size_t i = 0; i < users.size(); i++)
		if (hidden_browser->checked(static_cast<int>(i) + 1))
			hidden += (hidden.empty() ? "" : ",") + users[i];
	kv["hidden_users"] = hidden;
	kv["autologin"] = autologin_check->value() ? "1" : "0";
	if (auto_choice->value() >= 0)
		kv["autologin_user"] = users[auto_choice->value()];
	kv["enabled"] = enabled_check->value() ? "1" : "0";
	if (session_choice->value() >= 0)
		kv["default_session"] = sessions[session_choice->value()].id;
	kv["keyboard_layouts"] = layouts_input->value();
	return write_key_values(kv);
}

// pkexec asks for the password in another process: the window keeps being drawn meanwhile
void wait_helper(void *) {
	int status = 0;
	if (waitpid(helper, &status, WNOHANG) == 0) {
		Fl::repeat_timeout(0.2, wait_helper);
		return;
	}
	helper = 0;
	save_button->activate();
	const int code = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
	if (code == 0) {
		message(_("Saved. The changes apply at the next start of the computer."));
		win->hide();
	} else if (code == 126) {
		return;  // the password dialog was cancelled
	} else if (code == 127) {
		alert(_("Not authorized. A polkit agent must be running to ask for the password."));
	} else {
		alert(_("The settings could not be saved."));
	}
}

void save_cb(Fl_Widget *, void *) {
	int fd[2];
	if (helper || pipe(fd) != 0)
		return;
	const std::string text = settings();
	posix_spawn_file_actions_t actions;
	posix_spawn_file_actions_init(&actions);
	posix_spawn_file_actions_adddup2(&actions, fd[0], 0);
	posix_spawn_file_actions_addclose(&actions, fd[1]);
	const char *argv[] = {"pkexec", EDE_GREETER_BINDIR "/ede-login-admin", "apply", nullptr};
	const int rc = posix_spawnp(&helper, argv[0], &actions, nullptr, const_cast<char **>(argv), environ);
	posix_spawn_file_actions_destroy(&actions);
	close(fd[0]);
	// the settings are far smaller than the pipe buffer: the write does not block
	const bool sent = rc == 0 && write(fd[1], text.data(), text.size()) == static_cast<ssize_t>(text.size());
	close(fd[1]);
	if (rc != 0) {
		helper = 0;
		alert(_("pkexec is not installed."));
		return;
	}
	if (!sent)
		kill(helper, SIGTERM);
	save_button->deactivate();
	Fl::add_timeout(0.2, wait_helper);
}

bool greetd_enabled() {
	return access("/etc/systemd/system/display-manager.service", F_OK) == 0;
}

Fl_Check_Button *check(int y, const char *label, bool on) {
	Fl_Check_Button *c = new Fl_Check_Button(20, y, 360, 25, label);
	c->value(on);
	return c;
}

}  // namespace

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-login-conf");
	signal(SIGPIPE, SIG_IGN);
	fl_register_images();

	conf = read_config(config_path());
	users = login_users();
	sessions = wayland_sessions();

	win = new edelib::Window(400, 380, _("Login screen"));
	Fl_Tabs *tabs = new Fl_Tabs(5, 5, 390, 330);
		Fl_Group *g = new Fl_Group(10, 30, 380, 300, _("General"));
			enabled_check = check(45, _("Graphical login at start-up"), greetd_enabled());
			session_choice = new Fl_Choice(20, 100, 360, 28, _("Default session"));
			session_choice->align(FL_ALIGN_TOP_LEFT);
			for (size_t i = 0; i < sessions.size(); i++) {
				add_item(session_choice, sessions[i].name);
				if (i == 0 || sessions[i].id == value_or(conf, "default_session", "ede"))
					session_choice->value(static_cast<int>(i));
			}
			autologin_check = check(145, _("Log in without password at start-up:"),
			                        flag(conf, "autologin", false));
			auto_choice = new Fl_Choice(40, 175, 340, 28);
			for (size_t i = 0; i < users.size(); i++) {
				add_item(auto_choice, users[i]);
				if (i == 0 || users[i] == value_or(conf, "autologin_user", ""))
					auto_choice->value(static_cast<int>(i));
			}
			layouts_input = new Fl_Input(20, 240, 360, 28, _("Keyboard layouts offered (empty: all)"));
			layouts_input->align(FL_ALIGN_TOP_LEFT);
			layouts_input->value(value_or(conf, "keyboard_layouts", "").c_str());
		g->end();
		const char *color_names[] = {_("Background colour:"), _("Card colour:"), _("Text colour:"),
		                             _("Button colour:")};
		auto make_color = [&](size_t i, int y) {
			Fl_Button *c = new Fl_Button(200, y, 80, 26, color_names[i]);
			c->align(FL_ALIGN_LEFT);
			c->tooltip(color_names[i]);
			unsigned r = 0, gr = 0, b = 0;
			const std::string hex = value_or(conf, LOGIN_COLORS[i].first, LOGIN_COLORS[i].second);
			std::sscanf(hex.c_str(), "#%2x%2x%2x", &r, &gr, &b);
			c->color(fl_rgb_color(r, gr, b));
			c->callback(color_cb);
			color_buttons[i] = c;
		};
		g = new Fl_Group(10, 30, 380, 300, _("Background"));
			make_color(0, 45);
			image_input = new Fl_Input(20, 105, 270, 28, _("Background picture (empty: colour only)"));
			image_input->align(FL_ALIGN_TOP_LEFT);
			image_input->value(value_or(conf, "background_image", "").c_str());
			Fl_Button *browse = new Fl_Button(295, 105, 85, 28, _("Browse..."));
			browse->callback(browse_cb);
			darken_spinner = new Fl_Spinner(200, 150, 80, 28, _("Darken the picture (%):"));
			darken_spinner->range(0, 90);
			darken_spinner->value(int_value(conf, "darken", 28, 0, 90));
		g->end();
		g = new Fl_Group(10, 30, 380, 300, _("Style"));
			make_color(1, 40);
			make_color(2, 70);
			make_color(3, 100);
			font_spinner = new Fl_Spinner(200, 132, 80, 26, _("Text size:"));
			font_spinner->range(10, 24);
			font_spinner->value(int_value(conf, "font_size", 14, 10, 24));
			clock_check = check(165, _("Show date and time"), flag(conf, "show_clock", true));
			avatar_check = check(190, _("Show the user's initial"), flag(conf, "show_avatar", true));
			session_check = check(215, _("Show the session list"), flag(conf, "show_session", true));
			keyboard_check = check(240, _("Show the keyboard list"), flag(conf, "show_keyboard", true));
			suspend_check = check(265, _("Show the Suspend button"), flag(conf, "show_suspend", true));
		g->end();
		g = new Fl_Group(10, 30, 380, 300, _("Users"));
			remember_check = check(40, _("Select the last user"), flag(conf, "remember_user", true));
			list_check = check(70, _("Show the list of users"), flag(conf, "show_user_list", true));
			hidden_browser = new Fl_Check_Browser(20, 125, 360, 175, _("Users not to show"));
			hidden_browser->align(FL_ALIGN_TOP_LEFT);
			const std::vector<std::string> hidden = split_list(value_or(conf, "hidden_users", ""));
			for (const std::string &u : users)
				hidden_browser->add(u.c_str(), std::find(hidden.begin(), hidden.end(), u) != hidden.end());
		g->end();
	tabs->end();
	Fl_Button *cancel = new Fl_Button(200, 345, 90, 28, _("Cancel"));
	cancel->callback([](Fl_Widget *, void *) { win->hide(); });
	save_button = new Fl_Button(300, 345, 90, 28, _("Save"));
	save_button->callback(save_cb);
	win->end();

	window_center_on_screen(win);
	win->show(argc, argv);
	return Fl::run();
}
