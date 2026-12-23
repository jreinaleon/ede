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
#include <FL/Fl_Hold_Browser.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Menu_Button.H>
#include <FL/Fl_Secret_Input.H>
#include <FL/Fl_Shared_Image.H>
#include <FL/fl_accessibility.H>
#include <FL/fl_draw.H>
#include <FL/platform.H>

#include <edelib/CompositorSession.h>
#include <edelib/Ede.h>
#include <edelib/Nls.h>
#include <edelib/Run.h>

#include <FL/fl_utf8.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <ctime>
#include <fstream>
#include <map>
#include <sstream>
#include <memory>
#include <unistd.h>

EDELIB_NS_USING(compositor_command)
EDELIB_NS_USING(compositor_setting_set)
EDELIB_NS_USING(run_async)
EDELIB_NS_USING(run_sync)

namespace {

enum class State { Idle, Waiting, Prompt, Starting, Cancelling };

KeyValues conf, state;
std::vector<std::string> users, layouts;
std::vector<Session> sessions;
Greetd greetd;
State status = State::Idle;
std::string password;  // typed before greetd asks for it
bool have_password;
std::string prompt_user;

Fl_Choice *user_choice, *session_choice;
Fl_Button *layout_button;
Fl_Hold_Browser *layout_list;
Fl_Input *user_input;
Fl_Secret_Input *secret;
Fl_Button *login_button;
Fl_Box *message, *clock_box, *date_box;
Fl_Widget *avatar;

void wipe(std::string &s) {
	if (!s.empty())
		explicit_bzero(s.data(), s.size());
	s.clear();
}

void say(const std::string &text) {
	message->copy_label(text.c_str());
	message->redraw();
	if (!text.empty())
		fl_accessible_announce(text.c_str());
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
		if (r.message_type == "secret" && have_password) {
			have_password = false;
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
	have_password = true;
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

void show_initial();

void user_cb(Fl_Widget *, void *) {
	if (user_choice->value() == static_cast<int>(users.size())) {  // "Other..."
		user_choice->hide();
		user_input->show();
		user_input->take_focus();
	} else {
		select_session_of(user_name());
		secret->take_focus();
	}
	show_initial();
}

void show_initial() {
	avatar->copy_label(user_name().c_str());
	avatar->window()->redraw();
}

// The "! layout" section of the xkeyboard-config rules, with the names in the user's language
std::map<std::string, std::string> layout_names() {
	std::map<std::string, std::string> names;
	std::ifstream in("/usr/share/X11/xkb/rules/evdev.lst");
	bool section = false;
	for (std::string line; std::getline(in, line);) {
		if (line.starts_with("!")) {
			section = line == "! layout";
			continue;
		}
		std::istringstream words(line);
		std::string code, name;
		if (section && words >> code && std::getline(words >> std::ws, name) && code != "custom")
			names[code] = dgettext("xkeyboard-config", name.c_str());
	}
	return names;
}

// Enter chooses in the list; FLTK would leave it to the login button
class LayoutList : public Fl_Hold_Browser {
public:
	using Fl_Hold_Browser::Fl_Hold_Browser;

	int handle(int event) override {
		if (event == FL_KEYBOARD && (Fl::event_key() == FL_Enter || Fl::event_key() == FL_KP_Enter)) {
			do_callback();
			return 1;
		}
		return Fl_Hold_Browser::handle(event);
	}
};

void close_layouts() {
	layout_list->hide();
	layout_list->window()->redraw();
	secret->take_focus();
}

// A list inside the window: a popup menu taller than the screen ends the greeter (FLTK
// cannot move a popup of a layer surface)
void layout_open_cb(Fl_Widget *, void *) {
	if (layout_list->Fl_Widget::visible())
		return close_layouts();
	layout_list->show();
	layout_list->take_focus();
	layout_list->window()->redraw();
}

void layout_cb(Fl_Widget *, void *) {
	// moving with the arrows is not choosing: a click or Enter is
	const bool enter = Fl::event() == FL_KEYBOARD && (Fl::event_key() == FL_Enter || Fl::event_key() == FL_KP_Enter);
	const int i = layout_list->value() - 1;
	if (i < 0 || !(enter || Fl::event() == FL_RELEASE))
		return;
	// a variant belongs to its layout: the new one starts without
	if (!compositor_setting_set("keyboard.variant", "") ||
	    !compositor_setting_set("keyboard.layout", layouts[i]))
		say(_("The keyboard layout could not be changed"));
	layout_button->copy_label(layout_list->text(i + 1));
	close_layouts();
}

void power_cb(Fl_Widget *, void *command) {
	if (run_sync("systemctl --no-ask-password %s", static_cast<const char *>(command)) != 0)
		say(_("The system did not allow it"));
}

void tick(void *) {
	char text[128];
	const time_t now = std::time(nullptr);
	const tm *t = std::localtime(&now);
	if (std::strftime(text, sizeof(text), "%H:%M", t))
		clock_box->copy_label(text);
	if (std::strftime(text, sizeof(text), _("%A, %e %B"), t))
		date_box->copy_label(text);
	clock_box->window()->redraw();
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

// from the settings (apply_colors); EDGE, DIM, FIELD and MARK are mixed from them
Fl_Color ACCENT, CARD, EDGE, TEXT, DIM, FIELD, MARK;

void rounded(int x, int y, int w, int h, int r, Fl_Color fill, Fl_Color edge) {
	fl_color(fill);
	fl_rounded_rectf(x, y, w, h, r);
	fl_color(edge);
	fl_rounded_rect(x, y, w, h, r);
}

void field_box(int x, int y, int w, int h, Fl_Color c) {
	rounded(x, y, w, h, 7, Fl::box_color(c), Fl::box_color(EDGE));
}

void button_box(int x, int y, int w, int h, Fl_Color c) {
	const Fl_Color fill = Fl::box_color(c);
	rounded(x, y, w, h, 7, fill, fl_darker(fill));
}

// around the widgets drawn here, when they are reached with the keyboard
void focus_ring(const Fl_Widget *w) {
	if (Fl::focus() != w)
		return;
	fl_color(ACCENT);
	fl_line_style(FL_SOLID, 2);
	fl_rounded_rect(w->x(), w->y(), w->w(), w->h(), 7);
	fl_line_style(0);
}

// a password field that says what it is while it is empty
class Password : public Fl_Secret_Input {
public:
	using Fl_Secret_Input::Fl_Secret_Input;
	const char *hint = "";

	void draw() override {
		Fl_Secret_Input::draw();
		if (size() == 0) {
			fl_font(textfont(), textsize());
			fl_color(DIM);
			fl_draw(hint, x() + 12, y(), w() - 24, h(), FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
		}
	}
};

// the initial of the chosen user in a circle
class Avatar : public Fl_Widget {
public:
	Avatar(int X, int Y, int W, int H) : Fl_Widget(X, Y, W, H) {}

	void draw() override {
		fl_color(ACCENT);
		fl_pie(x(), y(), w(), h(), 0, 360);
		std::string initial = label() ? label() : "";
		initial = initial.substr(0, initial.empty() ? 0 : fl_utf8len1(initial[0]));
		if (!initial.empty() && initial.size() == 1)
			initial[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(initial[0])));
		fl_font(FL_HELVETICA, h() / 2);
		fl_color(FL_WHITE);
		fl_draw(initial.c_str(), x(), y(), w(), h(), FL_ALIGN_CENTER, nullptr, 0);
	}
};


// a round button with a drawn symbol and its name below
class PowerButton : public Fl_Button {
public:
	enum Symbol { Sleep, Restart, Off };
	Symbol symbol;

	PowerButton(int X, int Y, Symbol s, const char *l) : Fl_Button(X, Y, 90, 76, l), symbol(s) {
		box(FL_NO_BOX);
	}

	int handle(int event) override {
		if (event == FL_ENTER || event == FL_LEAVE) {
			window()->redraw();
			Fl_Button::handle(event);
			return 1;
		}
		return Fl_Button::handle(event);
	}

	void draw() override {
		const int cx = x() + w() / 2, cy = y() + 24;
		const Fl_Color back = fl_rgb_color(Fl::belowmouse() == this ? 90 : 30);
		fl_color(back);
		fl_pie(cx - 24, cy - 24, 48, 48, 0, 360);
		fl_color(FL_WHITE);
		fl_line_style(FL_SOLID | FL_CAP_ROUND, 3);
		if (symbol == Off) {
			fl_arc(cx - 11, cy - 10, 22, 22, 125, 415);
			fl_line(cx, cy - 13, cx, cy - 1);
		} else if (symbol == Restart) {
			fl_arc(cx - 11, cy - 11, 22, 22, 90, 370);
			fl_polygon(cx - 1, cy - 17, cx + 8, cy - 11, cx - 1, cy - 5);
		} else {
			// a crescent moon
			fl_pie(cx - 12, cy - 12, 24, 24, 0, 360);
			fl_color(back);
			fl_pie(cx - 4, cy - 15, 22, 22, 0, 360);
		}
		fl_line_style(0);
		// reached with Tab: a ring around the circle
		if (Fl::focus() == this) {
			fl_color(FL_WHITE);
			fl_line_style(FL_SOLID, 2);
			fl_arc(cx - 28, cy - 28, 56, 56, 0, 360);
			fl_line_style(0);
		}
		fl_font(labelfont(), FL_NORMAL_SIZE - 1);
		fl_color(FL_WHITE);
		fl_draw(label(), x(), y() + 52, w(), 22, FL_ALIGN_CENTER);
	}
};

// Fl_Choice with a plain chevron instead of the framed arrow
class Choice : public Fl_Choice {
public:
	using Fl_Choice::Fl_Choice;

	void draw() override {
		field_box(x(), y(), w(), h(), color());
		if (const Fl_Menu_Item *item = mvalue()) {
			fl_push_clip(x() + 12, y(), w() - 40, h());
			fl_font(textfont(), textsize());
			fl_color(textcolor());
			fl_draw(item->label(), x() + 12, y(), w() - 40, h(), FL_ALIGN_LEFT | FL_ALIGN_INSIDE, nullptr, 0);
			fl_pop_clip();
		}
		const int cx = x() + w() - 18, cy = y() + h() / 2;
		fl_color(DIM);
		fl_line_style(FL_SOLID | FL_CAP_ROUND | FL_JOIN_ROUND, 2);
		fl_line(cx - 5, cy - 2, cx, cy + 3, cx + 5, cy - 2);
		fl_line_style(0);
		focus_ring(this);
	}
};

// looks like a Choice; its list is a widget of the window
class Picker : public Fl_Button {
public:
	using Fl_Button::Fl_Button;

	void draw() override {
		field_box(x(), y(), w(), h(), FIELD);
		fl_push_clip(x() + 12, y(), w() - 40, h());
		fl_font(labelfont(), FL_NORMAL_SIZE);
		fl_color(TEXT);
		fl_draw(label() ? label() : "", x() + 12, y(), w() - 40, h(), FL_ALIGN_LEFT | FL_ALIGN_INSIDE, nullptr, 0);
		fl_pop_clip();
		const int cx = x() + w() - 18, cy = y() + h() / 2;
		fl_color(DIM);
		fl_line_style(FL_SOLID | FL_CAP_ROUND | FL_JOIN_ROUND, 2);
		fl_line(cx - 5, cy - 2, cx, cy + 3, cx + 5, cy - 2);
		fl_line_style(0);
		focus_ring(this);
		draw_outside_label_above();
	}

private:
	void draw_outside_label_above() {
		if (!tooltip())
			return;
		fl_font(FL_HELVETICA, FL_NORMAL_SIZE - 1);
		fl_color(FL_WHITE);
		fl_draw(tooltip(), x(), y() - 20, w(), 18, FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
	}
};

void dress(Fl_Menu_ *c) {
	c->box(FL_DOWN_BOX);
	c->down_box(FL_BORDER_BOX);
	c->color(FIELD);
	c->selection_color(MARK);
	c->textcolor(TEXT);
	c->textsize(FL_NORMAL_SIZE);
}

void white_label(Fl_Widget *w) {
	w->labelcolor(FL_WHITE);
	w->labelsize(FL_NORMAL_SIZE - 1);
	w->align(FL_ALIGN_TOP_LEFT);
}

// ---- accessibility ----

bool in_path(const char *name) {
	const char *path = std::getenv("PATH");
	std::istringstream dirs(path ? path : "/usr/bin:/bin");
	for (std::string dir; std::getline(dirs, dir, ':');)
		if (!dir.empty() && access((dir + "/" + name).c_str(), X_OK) == 0)
			return true;
	return false;
}

void reader_cb(Fl_Widget *w, void *) {
	const Fl_Menu_Item *item = static_cast<Fl_Menu_Button *>(w)->mvalue();
	if (!item)
		return;
	if (!item->value()) {
		run_async("pkill -u %u -x orca", static_cast<unsigned>(getuid()));
		return;
	}
	if (!in_path("orca")) {
		say(_("The screen reader (Orca) is not installed"));
		return;
	}
	if (in_path("busctl"))
		run_async("busctl --user set-property org.a11y.Bus /org/a11y/bus org.a11y.Status IsEnabled b true");
	run_async("orca --replace");
}

void zoom_cb(Fl_Widget *, void *data) {
	static int step;  // each step zooms half as much again
	const char what = *static_cast<const char *>(data);
	step = what == '0' ? 0 : std::clamp(step + (what == '+' ? 1 : -1), 0, 5);
	char line[64];
	std::snprintf(line, sizeof(line), "set magnifier.factor %d.%02d", static_cast<int>(std::pow(1.5, step)),
	              static_cast<int>(std::pow(1.5, step) * 100) % 100);
	compositor_command(line);
}

void sticky_cb(Fl_Widget *w, void *) {
	const Fl_Menu_Item *item = static_cast<Fl_Menu_Button *>(w)->mvalue();
	if (item)
		compositor_command(item->value() ? "set keyboard.sticky_keys 1" : "set keyboard.sticky_keys 0");
}

// the accessibility menu; its keys work from anywhere, a text field included
Fl_Menu_Button *access_menu;

int access_keys(int event, Fl_Window *w) {
	if (event == FL_KEYBOARD && access_menu && Fl::event_state(FL_META))
		if (const Fl_Menu_Item *item = access_menu->menu()->test_shortcut()) {
			access_menu->picked(item);
			return 1;
		}
	return Fl::handle_(event, w);
}

class Screen : public Fl_Double_Window {
	std::unique_ptr<Fl_Image> scaled_;

public:
	Fl_Image *source = nullptr;
	Fl_Group *panel = nullptr, *bottom = nullptr, *corner = nullptr;
	Fl_Widget *list = nullptr, *access = nullptr;
	using Fl_Double_Window::Fl_Double_Window;

	// the panel stays in the middle and the buttons in the corner at any screen size
	void resize(int X, int Y, int W, int H) override {
		Fl_Double_Window::resize(X, Y, W, H);
		if (panel) {
			panel->position((W - panel->w()) / 2, std::max(150, (H - panel->h()) / 2 + 40));
			clock_box->resize(0, panel->y() - 140, W, 84);
			date_box->resize(0, panel->y() - 54, W, 26);
		}
		if (bottom)
			bottom->position(W - bottom->w() - 24, H - bottom->h() - 16);
		if (corner)
			corner->position(24, H - corner->h() - 30);
		if (access)
			access->position(W - access->w() - 24, 24);
		if (list) {
			const int height = std::min(360, H - 120);
			list->resize(236, H - 30 - (FL_NORMAL_SIZE + 24) - 8 - height, 260, height);
		}
		if (source && W > 0 && H > 0) {
			// cover the screen keeping the proportions of the image
			const double k = std::max(double(W) / source->w(), double(H) / source->h());
			scaled_.reset(source->copy(int(source->w() * k + 0.5), int(source->h() * k + 0.5)));
			// darker, so that the white text can be read over any picture
			scaled_->color_average(FL_BLACK, 1.0f - int_value(conf, "darken", 28, 0, 90) / 100.0f);
		}
		redraw();
	}

	void draw() override {
		if (damage() & ~FL_DAMAGE_CHILD) {
			fl_rectf(0, 0, w(), h(), color());
			if (scaled_)
				scaled_->draw((w() - scaled_->w()) / 2, (h() - scaled_->h()) / 2);
			if (panel) {
				// shadow of the card
				fl_color(fl_rgb_color(22));
				fl_rounded_rectf(panel->x() + 1, panel->y() + 4, panel->w(), panel->h(), 15);
				rounded(panel->x(), panel->y(), panel->w(), panel->h(), 14, CARD, CARD);
			}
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
	if (event != FL_SHORTCUT || Fl::event_key() != FL_Escape)
		return 0;
	if (layout_list && layout_list->Fl_Widget::visible())
		close_layouts();
	return 1;
}

}  // namespace

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-greeter");
	Fl::add_handler(ignore_escape);
	fl_register_images();

	conf = read_config(config_path());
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
	// with no list in the settings, every layout there is, sorted by name after the system ones
	bind_textdomain_codeset("xkeyboard-config", "UTF-8");
	const std::map<std::string, std::string> names = layout_names();
	if (value_or(conf, "keyboard_layouts", "").empty()) {
		std::vector<std::pair<std::string, std::string>> others;
		for (const auto &[code, name] : names)
			if (std::find(layouts.begin(), layouts.end(), code) == layouts.end())
				others.emplace_back(name, code);
		std::sort(others.begin(), others.end(),
		          [](const auto &a, const auto &b) { return std::strcoll(a.first.c_str(), b.first.c_str()) < 0; });
		for (const auto &other : others)
			layouts.push_back(other.second);
	}

	FL_NORMAL_SIZE = int_value(conf, "font_size", 14, 10, 24);
	const bool show_list = flag(conf, "show_user_list", true) && !users.empty();

	Screen *screen = new Screen(1024, 768, "EDE");
	const std::string image = value_or(conf, "background_image", "");
	if (!image.empty())
		if (Fl_Shared_Image *img = Fl_Shared_Image::get(image.c_str()); img && img->w() > 0)
			screen->source = img;

	Fl_Color colors[4];
	for (int i = 0; i < 4; i++)
		colors[i] = color_of(value_or(conf, LOGIN_COLORS[i].first, ""), color_of(LOGIN_COLORS[i].second, FL_BLACK));
	screen->color(colors[0]);
	CARD = colors[1];
	TEXT = colors[2];
	ACCENT = colors[3];
	FIELD = fl_color_average(FL_WHITE, CARD, fl_contrast(FL_WHITE, TEXT) == FL_WHITE ? 0.85f : 0.05f);
	EDGE = fl_color_average(TEXT, CARD, 0.2f);
	DIM = fl_color_average(TEXT, CARD, 0.65f);
	MARK = fl_color_average(ACCENT, FIELD, 0.2f);

	Fl::set_boxtype(FL_UP_BOX, button_box, 2, 2, 4, 4);
	Fl::set_boxtype(FL_DOWN_BOX, field_box, 8, 2, 16, 4);

	clock_box = new Fl_Box(0, 0, 1024, 84);
	clock_box->labelsize(72);
	clock_box->labelcolor(FL_WHITE);
	date_box = new Fl_Box(0, 90, 1024, 26);
	date_box->labelsize(FL_NORMAL_SIZE + 4);
	date_box->labelcolor(FL_WHITE);
	if (!flag(conf, "show_clock", true)) {
		clock_box->hide();
		date_box->hide();
	}

	const int field_h = FL_NORMAL_SIZE + 24;
	Fl_Group *panel = new Fl_Group(0, 0, 360, 310);
		avatar = new Avatar(136, 24, 88, 88);
		int y = flag(conf, "show_avatar", true) ? 134 : 30;
		user_choice = new Choice(40, y, 280, field_h);
		dress(user_choice);
		for (const std::string &u : users)
			add_item(user_choice, u);
		add_item(user_choice, _("Other..."));
		user_choice->callback(user_cb);
		fl_accessible_name(user_choice, _("User"));
		user_input = new Fl_Input(40, y, 280, field_h);
		user_input->box(FL_DOWN_BOX);
		fl_accessible_name(user_input, _("User"));
		user_input->textsize(FL_NORMAL_SIZE);
		user_input->color(FIELD);
		user_input->textcolor(TEXT);
		user_input->callback([](Fl_Widget *, void *) { show_initial(); });
		user_input->when(FL_WHEN_CHANGED);
		y += field_h + 12;
		Password *pw = new Password(40, y, 280, field_h);
		pw->hint = _("Password");
		pw->box(FL_DOWN_BOX);
		pw->textsize(FL_NORMAL_SIZE);
		pw->color(FIELD);
		pw->textcolor(TEXT);
		secret = pw;
		fl_accessible_name(pw, pw->hint);
		y += field_h + 16;
		login_button = new Fl_Button(40, y, 280, field_h, _("Log in"));
		login_button->shortcut(FL_Enter);
		login_button->color(ACCENT);
		login_button->down_color(fl_darker(ACCENT));
		login_button->labelcolor(FL_WHITE);
		login_button->labelfont(FL_HELVETICA_BOLD);
		login_button->labelsize(FL_NORMAL_SIZE);
		login_button->callback(login_cb);
		y += field_h + 6;
		message = new Fl_Box(20, y, 320, 40);
		message->align(FL_ALIGN_CENTER | FL_ALIGN_INSIDE | FL_ALIGN_WRAP);
		message->labelcolor(0xb3261e00);
		message->labelsize(FL_NORMAL_SIZE - 1);
	panel->end();
	panel->resizable(nullptr);
	panel->size(panel->w(), y + 46);
	screen->panel = panel;

	Fl_Group *corner = new Fl_Group(0, 0, 472, field_h);
		session_choice = new Choice(0, 0, 200, field_h, _("Session"));
		dress(session_choice);
		white_label(session_choice);
		for (const Session &s : sessions)
			add_item(session_choice, s.name);
		if (!sessions.empty())
			session_choice->value(0);
		layout_button = new Picker(212, 0, 260, field_h);
		layout_button->tooltip(_("Keyboard"));
		fl_accessible_description(layout_button, _("Keyboard"));
		layout_button->callback(layout_open_cb);
	corner->end();
	screen->corner = corner;

	// help to use this screen, also by keys: the compositor has no bindings of its own here
	auto *access = new Fl_Menu_Button(0, 0, 200, field_h, _("Accessibility"));
	dress(access);
	access->box(FL_DOWN_BOX);
	access->add(_("Screen reader"), FL_META + FL_ALT + 's', reader_cb, nullptr, FL_MENU_TOGGLE);
	access->add(_("Zoom in"), FL_META + '=', zoom_cb, const_cast<char *>("+"));
	access->add(_("Zoom out"), FL_META + '-', zoom_cb, const_cast<char *>("-"));
	access->add(_("Normal size"), FL_META + '0', zoom_cb, const_cast<char *>("0"));
	access->add(_("Sticky keys"), 0, sticky_cb, nullptr, FL_MENU_TOGGLE);
	screen->access = access;
	access_menu = access;
	Fl::event_dispatch(access_keys);

	Fl_Group *bottom = new Fl_Group(0, 0, 282, 76);
		auto *suspend = new PowerButton(0, 0, PowerButton::Sleep, _("Suspend"));
		suspend->callback(power_cb, const_cast<char *>("suspend"));
		auto *reboot = new PowerButton(96, 0, PowerButton::Restart, _("Restart"));
		reboot->callback(power_cb, const_cast<char *>("reboot"));
		auto *off = new PowerButton(192, 0, PowerButton::Off, _("Shut down"));
		off->callback(power_cb, const_cast<char *>("poweroff"));
	bottom->end();
	screen->bottom = bottom;

	// last, so that it is drawn over everything else
	layout_list = new LayoutList(236, 100, 260, 360);
	layout_list->box(FL_DOWN_BOX);
	layout_list->color(FIELD);
	layout_list->selection_color(MARK);
	layout_list->textcolor(TEXT);
	layout_list->textsize(FL_NORMAL_SIZE);
	layout_list->format_char(0);
	layout_list->when(FL_WHEN_RELEASE_ALWAYS);
	layout_list->callback(layout_cb);
	layout_list->hide();
	for (const std::string &l : layouts)
		layout_list->add((names.contains(l) ? names.at(l) : l).c_str());
	if (!layouts.empty()) {
		layout_list->value(1);
		layout_button->copy_label(layout_list->text(1));
	}
	screen->list = layout_list;
	screen->end();

	if (!flag(conf, "show_avatar", true))
		avatar->hide();
	if (!flag(conf, "show_session", true))
		session_choice->hide();
	if (!flag(conf, "show_keyboard", true))
		layout_button->hide();
	if (!flag(conf, "show_suspend", true))
		bottom->child(0)->hide();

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
	show_initial();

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
