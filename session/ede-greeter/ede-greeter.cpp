// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
// ede-greeter: the graphical login of EDE, run by greetd inside ede-compositor.
#include "Greetd.h"
#include "LoginConfig.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Return_Button.H>
#include <FL/Fl_Secret_Input.H>
#include <FL/Fl_Shared_Image.H>
#include <FL/fl_draw.H>
#include <FL/platform.H>

#include <edelib/CompositorSession.h>
#include <edelib/Ede.h>
#include <edelib/Nls.h>
#include <edelib/Run.h>

#include <algorithm>
#include <ctime>
#include <memory>
#include <unistd.h>

EDELIB_NS_USING(compositor_command)
EDELIB_NS_USING(compositor_setting_set)
EDELIB_NS_USING(run_sync)

namespace {

enum class State { Idle, Waiting, Prompt, Starting, Cancelling };

KeyValues conf, state;
std::vector<std::string> users, layouts;
std::vector<Session> sessions;
Greetd greetd;
State status = State::Idle;
std::string password;  // typed before greetd asks for it
std::string prompt_user;

Fl_Choice *user_choice, *session_choice, *layout_choice;
Fl_Input *user_input;
Fl_Secret_Input *secret;
Fl_Button *login_button;
Fl_Box *message, *clock_box;

void wipe(std::string &s) {
	if (!s.empty())
		explicit_bzero(s.data(), s.size());
	s.clear();
}

void say(const std::string &text) {
	message->copy_label(text.c_str());
	message->redraw();
}

void busy(bool on) {
	if (on) {
		login_button->deactivate();
		secret->deactivate();
	} else {
		login_button->activate();
		secret->activate();
		secret->take_focus();
	}
}

void clear_secret() {
	const int n = secret->size();
	if (n > 0)
		secret->replace(0, n, std::string(n, '\0').c_str(), n);
	secret->value("");
}

std::string user_name() {
	if (user_input->visible())
		return user_input->value();
	const int i = user_choice->value();
	return i >= 0 && i < static_cast<int>(users.size()) ? users[i] : "";
}

const Session *chosen_session() {
	const int i = session_choice->value();
	return i >= 0 && i < static_cast<int>(sessions.size()) ? &sessions[i] : nullptr;
}

void remember() {
	const Session *s = chosen_session();
	if (flag(conf, "remember_user", true))
		state["user"] = prompt_user;
	else
		state.erase("user");
	if (s)
		state["session." + prompt_user] = s->id;
	save_file(state_path(), write_key_values(state), 0600);
}

void start() {
	const Session *s = chosen_session();
	if (!s) {
		say(_("There is no session to start"));
		status = State::Cancelling;
		greetd.cancel_session();
		return;
	}
	status = State::Starting;
	greetd.start_session({s->exec}, {"XDG_SESSION_TYPE=wayland", "XDG_SESSION_DESKTOP=" + s->id});
}

void reply(const Greetd::Reply &r) {
	if (status == State::Cancelling) {
		status = State::Idle;
		busy(false);
		return;
	}
	if (r.type == "auth_message") {
		if (r.message_type == "secret" && !password.empty()) {
			greetd.respond(&password);
			wipe(password);
		} else if (r.message_type == "secret" || r.message_type == "visible") {
			// a further question (a new password, a code): wait for Enter
			say(r.text);
			status = State::Prompt;
			busy(false);
		} else {
			say(r.text);
			greetd.respond(nullptr);
		}
	} else if (r.type == "success") {
		if (status == State::Starting) {
			remember();
			// greetd starts the session when the greeter and its compositor are gone
			if (!compositor_command("exit"))
				say(_("The session will start when the login screen closes"));
			std::exit(0);
		}
		start();
	} else {
		wipe(password);
		say(r.error_type == "auth_error" ? _("Wrong user name or password") : r.text);
		status = State::Cancelling;
		greetd.cancel_session();
	}
}

void login_cb(Fl_Widget *, void *) {
	if (status == State::Prompt) {
		std::string answer = secret->value();
		clear_secret();
		status = State::Waiting;
		busy(true);
		greetd.respond(&answer);
		wipe(answer);
		return;
	}
	if (status != State::Idle)
		return;
	prompt_user = user_name();
	if (prompt_user.empty()) {
		say(_("Type a user name"));
		return;
	}
	wipe(password);
	password = secret->value();
	clear_secret();
	say("");
	status = State::Waiting;
	busy(true);
	greetd.create_session(prompt_user);
}

void select_session_of(const std::string &user) {
	const std::string id = value_or(state, "session." + user, value_or(conf, "default_session", "ede"));
	for (size_t i = 0; i < sessions.size(); i++)
		if (sessions[i].id == id)
			session_choice->value(static_cast<int>(i));
}

void user_cb(Fl_Widget *, void *) {
	if (user_choice->value() == static_cast<int>(users.size())) {  // "Other..."
		user_choice->hide();
		user_input->show();
		user_input->take_focus();
	} else {
		select_session_of(user_name());
		secret->take_focus();
	}
	user_choice->window()->redraw();
}

void layout_cb(Fl_Widget *, void *) {
	const int i = layout_choice->value();
	if (i >= 0)
		compositor_setting_set("keyboard.layout", layouts[i]);
	secret->take_focus();
}

void power_cb(Fl_Widget *, void *command) {
	if (run_sync("systemctl --no-ask-password %s", static_cast<const char *>(command)) != 0)
		say(_("The system did not allow it"));
}

void tick(void *) {
	char text[128];
	const time_t now = std::time(nullptr);
	if (std::strftime(text, sizeof(text), "%A %e %B, %H:%M", std::localtime(&now)))
		clock_box->copy_label(text);
	clock_box->parent()->redraw();
	Fl::repeat_timeout(5.0, tick);
}

Fl_Color color_of(const std::string &hex, Fl_Color dflt) {
	unsigned r, g, b;
	if (hex.size() == 7 && std::sscanf(hex.c_str(), "#%2x%2x%2x", &r, &g, &b) == 3)
		return fl_rgb_color(r, g, b);
	return dflt;
}

// '/', '&' and '_' mean something in a menu label: replace() takes the text as it is
void add_item(Fl_Choice *c, const std::string &label) {
	c->replace(c->add("x"), label.c_str());
}

class Screen : public Fl_Double_Window {
	std::unique_ptr<Fl_Image> scaled_;

public:
	Fl_Image *source = nullptr;
	Fl_Group *panel = nullptr, *bottom = nullptr;
	using Fl_Double_Window::Fl_Double_Window;

	// the panel stays in the middle and the buttons in the corner at any screen size
	void resize(int X, int Y, int W, int H) override {
		Fl_Double_Window::resize(X, Y, W, H);
		if (panel)
			panel->position((W - panel->w()) / 2, (H - panel->h()) / 2);
		if (bottom)
			bottom->position(W - bottom->w() - 15, H - bottom->h() - 15);
		if (clock_box)
			clock_box->resize(0, std::max(10, (H - 300) / 2 - 60), W, 30);
		if (source && W > 0 && H > 0) {
			// cover the screen keeping the proportions of the image
			const double k = std::max(double(W) / source->w(), double(H) / source->h());
			scaled_.reset(source->copy(int(source->w() * k + 0.5), int(source->h() * k + 0.5)));
		}
		redraw();
	}

	void draw() override {
		if (damage() & ~FL_DAMAGE_CHILD) {
			fl_rectf(0, 0, w(), h(), color());
			if (scaled_)
				scaled_->draw((w() - scaled_->w()) / 2, (h() - scaled_->h()) / 2);
			for (int i = 0; i < children(); i++) {
				draw_child(*child(i));
				draw_outside_label(*child(i));
			}
		} else {
			Fl_Double_Window::draw();
		}
	}
};

int ignore_escape(int event) {
	return event == FL_SHORTCUT && Fl::event_key() == FL_Escape;
}

}  // namespace

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-greeter");
	Fl::add_handler(ignore_escape);
	fl_register_images();

	conf = read_key_values(config_path());
	state = read_key_values(state_path());
	sessions = wayland_sessions();
	const std::vector<std::string> hidden = split_list(value_or(conf, "hidden_users", ""));
	for (const std::string &u : login_users())
		if (std::find(hidden.begin(), hidden.end(), u) == hidden.end())
			users.push_back(u);

	const char *system_layout = std::getenv("XKB_DEFAULT_LAYOUT");
	layouts = split_list(value_or(conf, "keyboard_layouts", ""));
	const std::vector<std::string> mine = split_list(system_layout ? system_layout : "");
	for (auto it = mine.rbegin(); it != mine.rend(); ++it)
		if (std::find(layouts.begin(), layouts.end(), *it) == layouts.end())
			layouts.insert(layouts.begin(), *it);

	FL_NORMAL_SIZE = int_value(conf, "font_size", 14, 10, 24);
	const bool show_list = flag(conf, "show_user_list", true) && !users.empty();

	Screen *screen = new Screen(1024, 768, "EDE");
	screen->color(color_of(value_or(conf, "background_color", ""), fl_rgb_color(0x2e, 0x3b, 0x4e)));
	const std::string image = value_or(conf, "background_image", "");
	if (!image.empty())
		if (Fl_Shared_Image *img = Fl_Shared_Image::get(image.c_str()); img && img->w() > 0)
			screen->source = img;

	clock_box = new Fl_Box(0, 100, 1024, 30);
	clock_box->labelsize(FL_NORMAL_SIZE + 6);
	clock_box->labelcolor(FL_WHITE);
	if (!flag(conf, "show_clock", true))
		clock_box->hide();

	Fl_Group *panel = new Fl_Group(0, 0, 420, 270);
	panel->box(FL_UP_BOX);
		static char host[128] = "";
		gethostname(host, sizeof(host) - 1);
		Fl_Box *title = new Fl_Box(10, 12, 400, 30);
		title->copy_label(host);
		title->labelfont(FL_HELVETICA_BOLD);
		title->labelsize(FL_NORMAL_SIZE + 6);

		user_choice = new Fl_Choice(140, 55, 260, 28, _("User:"));
		for (const std::string &u : users)
			add_item(user_choice, u);
		add_item(user_choice, _("Other..."));
		user_choice->callback(user_cb);
		user_input = new Fl_Input(140, 55, 260, 28, _("User:"));
		secret = new Fl_Secret_Input(140, 90, 260, 28, _("Password:"));
		session_choice = new Fl_Choice(140, 125, 260, 28, _("Session:"));
		for (const Session &s : sessions)
			add_item(session_choice, s.name);
		if (!sessions.empty())
			session_choice->value(0);
		layout_choice = new Fl_Choice(140, 160, 260, 28, _("Keyboard:"));
		for (const std::string &l : layouts)
			add_item(layout_choice, l);
		if (!mine.empty())
			layout_choice->value(0);
		layout_choice->callback(layout_cb);
		message = new Fl_Box(10, 193, 400, 30);
		message->align(FL_ALIGN_CENTER | FL_ALIGN_INSIDE | FL_ALIGN_WRAP);
		login_button = new Fl_Return_Button(290, 228, 110, 30, _("Log in"));
		login_button->callback(login_cb);
	panel->end();
	screen->panel = panel;

	Fl_Group *bottom = new Fl_Group(0, 0, 370, 30);
		Fl_Button *suspend = new Fl_Button(0, 0, 120, 30, _("Suspend"));
		suspend->callback(power_cb, const_cast<char *>("suspend"));
		Fl_Button *reboot = new Fl_Button(125, 0, 120, 30, _("Restart"));
		reboot->callback(power_cb, const_cast<char *>("reboot"));
		Fl_Button *off = new Fl_Button(250, 0, 120, 30, _("Shut down"));
		off->callback(power_cb, const_cast<char *>("poweroff"));
	bottom->end();
	screen->bottom = bottom;
	screen->end();

	if (show_list) {
		user_input->hide();
		const std::string last = value_or(state, "user", "");
		const auto it = std::find(users.begin(), users.end(), last);
		user_choice->value(it == users.end() ? 0 : static_cast<int>(it - users.begin()));
		select_session_of(user_name());
	} else {
		user_choice->hide();
		user_input->value(value_or(state, "user", "").c_str());
		select_session_of(user_input->value());
	}

	// a layer surface over the whole output, with the keyboard
	fl_wl_layer_window(screen, FL_WL_LAYER_TOP,
	                   FL_WL_ANCHOR_TOP | FL_WL_ANCHOR_BOTTOM | FL_WL_ANCHOR_LEFT | FL_WL_ANCHOR_RIGHT,
	                   -1, FL_WL_KEYBOARD_EXCLUSIVE, "ede-greeter");
	screen->show();
	if (user_input->visible() && user_input->size() == 0)
		user_input->take_focus();
	else
		secret->take_focus();

	if (!greetd.open(reply)) {
		say(_("Cannot reach greetd"));
		login_button->deactivate();
	}
	if (clock_box->visible())
		tick(nullptr);
	return Fl::run();
}
