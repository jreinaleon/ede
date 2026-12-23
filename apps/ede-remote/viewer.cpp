// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "viewer.h"

#include "vnc.h"

#include <edelib/ToolBar.h>
#include <edelib/MessageBox.h>
#include <edelib/Nls.h>

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Image.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Return_Button.H>
#include <FL/Fl_Scroll.H>
#include <FL/Fl_Secret_Input.H>
#include <FL/fl_ask.H>
#include <FL/fl_draw.H>
#include <FL/fl_utf8.h>

#include <algorithm>
#include <cstdio>
#include <map>
#include <memory>
#include <string>

namespace {

constexpr double POLL_TIME = 0.02;
constexpr int BAR = 36;
constexpr std::uint32_t XK_CONTROL = 0xffe3, XK_ALT = 0xffe9, XK_DEL = 0xffff;

std::unique_ptr<remote::Vnc> vnc;
remote::Connection connection;
Fl_Double_Window *win;
Fl_Group *bar;
Fl_Scroll *area;
Fl_Check_Button *fit_button;
bool cancelled = false, updated = false, resized = false;

void leave_full_screen();

class Screen : public Fl_Widget {
public:
	Screen(int x, int y, int w, int h) : Fl_Widget(x, y, w, h, nullptr) {}

	// Where the remote screen is drawn and at what size
	void place() {
		const int rw = vnc->width(), rh = vnc->height();
		int w = rw, h = rh;
		area->scroll_to(0, 0);
		if (fit_button->value()) {
			const double factor = std::min(double(area->w()) / rw, double(area->h()) / rh);
			w = std::max(1, int(rw * factor));
			h = std::max(1, int(rh * factor));
		}
		resize(area->x() + std::max(0, (area->w() - w) / 2), area->y() + std::max(0, (area->h() - h) / 2), w, h);
		area->redraw();
	}

	void refresh() {
		if (picture_) picture_->uncache();
		redraw();
	}

	void new_size() { picture_.reset(); }

	void draw() override {
		if (vnc->width() <= 0) return;
		if (!picture_)
			picture_ = std::make_unique<Fl_RGB_Image>(vnc->pixels(), vnc->width(), vnc->height(), 4);
		picture_->scale(w(), h(), 0, 1);
		picture_->draw(x(), y());
	}

	int handle(int event) override {
		switch (event) {
			case FL_ENTER:
			case FL_LEAVE: return 1;
			case FL_FOCUS:
				// what was copied here is offered to the other computer on coming back
				if (connection.clipboard && !connection.view_only) Fl::paste(*this, 1);
				return 1;
			case FL_UNFOCUS:
				release_keys();
				return 1;
			case FL_PASTE:
				if (connection.clipboard && !connection.view_only)
					vnc->clipboard({Fl::event_text(), std::size_t(Fl::event_length())});
				return 1;
			case FL_PUSH:
				take_focus();
				[[fallthrough]];
			case FL_RELEASE:
			case FL_DRAG:
			case FL_MOVE: send_pointer(buttons()); return 1;
			case FL_MOUSEWHEEL: {
				const int button = Fl::event_dy() < 0 ? 8 : Fl::event_dy() > 0 ? 16 : Fl::event_dx() < 0 ? 32 : 64;
				send_pointer(buttons() | button);
				send_pointer(buttons());
				return 1;
			}
			case FL_KEYDOWN:
				if (Fl::event_key() == FL_F + 8) leave_full_screen();
				else key_down();
				return 1;
			case FL_KEYUP: key_up(Fl::event_key()); return 1;
			case FL_SHORTCUT: return 0;
			default: return Fl_Widget::handle(event);
		}
	}

	void release_keys() {
		for (const auto &[key, sym] : held_) vnc->key(sym, false);
		held_.clear();
	}

private:
	static int buttons() {
		int mask = 0;
		if (Fl::event_state(FL_BUTTON1)) mask |= 1;
		if (Fl::event_state(FL_BUTTON2)) mask |= 2;
		if (Fl::event_state(FL_BUTTON3)) mask |= 4;
		return mask;
	}

	void send_pointer(int mask) {
		if (connection.view_only || w() <= 0 || h() <= 0) return;
		vnc->pointer((Fl::event_x() - x()) * vnc->width() / w(), (Fl::event_y() - y()) * vnc->height() / h(), mask);
	}

	// What VNC is to be sent for the key of this event
	static std::uint32_t keysym() {
		const int key = Fl::event_key();
		// Ctrl and Super give control characters or nothing as text: the key itself is sent
		if (!Fl::event_state(FL_CTRL | FL_META) && Fl::event_length() > 0 && (key < FL_KP || key > FL_KP_Last)) {
			unsigned length = 0;
			const char *text = Fl::event_text();
			const unsigned c = fl_utf8decode(text, text + Fl::event_length(), reinterpret_cast<int *>(&length));
			if (c >= 0x20 && c != 0x7f) return remote::keysym_of_char(c);
		}
		// FLTK's codes of the other keys are X keysyms; those of plain keys are characters
		if (key >= 0xfd00) return std::uint32_t(key);
		return remote::keysym_of_char(std::uint32_t(key));
	}

	void key_down() {
		if (connection.view_only) return;
		const std::uint32_t sym = keysym();
		if (sym == 0) return;
		const int key = Fl::event_key();
		if (const auto old = held_.find(key); old != held_.end() && old->second != sym) vnc->key(old->second, false);
		held_[key] = sym;
		vnc->key(sym, true);
	}

	void key_up(int key) {
		const auto found = held_.find(key);
		if (found == held_.end()) return;
		vnc->key(found->second, false);
		held_.erase(found);
	}

	std::map<int, std::uint32_t> held_;  // what was sent down, to send it up
	std::unique_ptr<Fl_RGB_Image> picture_;
};

Screen *screen;

void layout() {
	const bool full = win->fullscreen_active();
	if (full) {
		bar->hide();
		area->resize(0, 0, win->w(), win->h());
	} else {
		bar->show();
		bar->resize(0, 0, win->w(), BAR);
		area->resize(0, BAR, win->w(), win->h() - BAR);
	}
	screen->place();
}

void leave_full_screen() {
	if (win->fullscreen_active()) win->fullscreen_off();
	else win->fullscreen();
}

class Window : public Fl_Double_Window {
public:
	using Fl_Double_Window::Fl_Double_Window;
	void resize(int X, int Y, int W, int H) override {
		const bool changed = W != w() || H != h();
		Fl_Double_Window::resize(X, Y, W, H);
		if (changed && screen) layout();
	}
};

bool alive = true;

void work() {
	if (!alive) return;
	if (!vnc->poll()) {
		alive = false;
		Fl::remove_fd(vnc->fd());
		edelib::alert(_("The connection was closed."));
		win->hide();
		return;
	}
	if (resized) {
		resized = updated = false;
		screen->new_size();
		screen->place();
	} else if (updated) {
		updated = false;
		screen->refresh();
	}
}

void fd_cb(FL_SOCKET, void *) { work(); }

void timer_cb(void *) {
	work();
	if (alive) Fl::repeat_timeout(POLL_TIME, timer_cb);
}

// A small dialog with a user field (if asked) and a password field
bool ask_login(std::string *user, std::string &password) {
	Fl_Double_Window dialog(340, user ? 140 : 105, _("Password"));
	Fl_Input *name = user ? new Fl_Input(100, 10, 230, 25, _("User:")) : nullptr;
	if (name) name->value(connection.user.c_str());
	const int y = user ? 45 : 10;
	auto *secret = new Fl_Secret_Input(100, y, 230, 25, _("Password:"));
	auto *ok = new Fl_Return_Button(230, y + 50, 100, 28, _("Connect"));
	edelib::button_icon(ok, "network-connect");
	auto *cancel = new Fl_Button(120, y + 50, 100, 28, _("Cancel"));
	dialog.end();
	dialog.set_modal();
	bool accepted = false;
	struct State {
		Fl_Window *window;
		bool *accepted;
	} state{&dialog, &accepted};
	ok->callback(
	    [](Fl_Widget *, void *data) {
		    auto *s = static_cast<State *>(data);
		    *s->accepted = true;
		    s->window->hide();
	    },
	    &state);
	cancel->callback([](Fl_Widget *, void *data) { static_cast<Fl_Window *>(data)->hide(); }, &dialog);
	dialog.show();
	if (name && *name->value()) secret->take_focus();
	while (dialog.shown()) Fl::wait();
	if (!accepted) {
		cancelled = true;
		return false;
	}
	if (user) *user = name->value();
	password = secret->value();
	return true;
}

}

int run_viewer(const remote::Connection &c) {
	connection = c;
	remote::Target target;
	if (!remote::parse_address(c.address, remote::Protocol::VNC, target)) return 1;

	remote::Vnc::Handlers handlers;
	handlers.password = [](std::string &password) { return ask_login(nullptr, password); };
	handlers.credentials = [](std::string &user, std::string &password) { return ask_login(&user, password); };
	handlers.resized = [] { resized = true; };
	handlers.updated = [] { updated = true; };
	handlers.clipboard = [](const std::string &text) {
		if (connection.clipboard) Fl::copy(text.data(), int(text.size()), 1);
	};
	vnc = std::make_unique<remote::Vnc>(handlers);

	// shown while the connection is made, which blocks for at most a few seconds
	{
		Fl_Double_Window notice(360, 60, c.name.c_str());
		new Fl_Box(10, 10, 340, 40, _("Connecting..."));
		notice.end();
		notice.show();
		for (int i = 0; i < 5; ++i) Fl::wait(0.02);
		if (!vnc->connect(target.host, target.port)) {
			notice.hide();
			if (cancelled) return 0;
			const std::string why = remote::Vnc::last_error();
			edelib::alert("%s\n\n%s", _("The connection could not be made."), why.c_str());
			return 1;
		}
	}

	int sx, sy, sw, sh;
	Fl::screen_work_area(sx, sy, sw, sh);
	const int w = std::clamp(vnc->width(), 480, sw - 40), h = std::clamp(vnc->height() + BAR, 320, sh - 60);
	static std::string title;
	title = vnc->name().empty() ? c.name : vnc->name();
	win = new Window(w, h, title.c_str());
	bar = new Fl_Group(0, 0, w, BAR);
	fit_button = new Fl_Check_Button(8, 5, 130, 26, _("Fit to window"));
	fit_button->value(1);
	auto *full = new Fl_Button(146, 5, 140, 26, _("Full screen (F8)"));
	edelib::button_icon(full, "view-fullscreen");
	auto *cad = new Fl_Button(292, 5, 110, 26, "Ctrl+Alt+Del");
	auto *quit = new Fl_Button(408, 5, 68, 26, _("Close"));
	for (Fl_Widget *widget : {static_cast<Fl_Widget *>(fit_button), static_cast<Fl_Widget *>(full),
	                          static_cast<Fl_Widget *>(cad), static_cast<Fl_Widget *>(quit)})
		widget->clear_visible_focus();
	bar->resizable(nullptr);
	bar->end();
	area = new Fl_Scroll(0, BAR, w, h - BAR);
	area->box(FL_FLAT_BOX);
	area->color(FL_BLACK);
	screen = new Screen(0, BAR, vnc->width(), vnc->height());
	area->end();
	win->end();
	win->resizable(area);
	win->size_range(480, 320);

	fit_button->callback([](Fl_Widget *, void *) {
		screen->place();
		screen->take_focus();
	});
	full->callback([](Fl_Widget *, void *) {
		leave_full_screen();
		screen->take_focus();
	});
	cad->callback([](Fl_Widget *, void *) {
		if (connection.view_only) return;
		for (const bool down : {true, false})
			for (const std::uint32_t key : {XK_CONTROL, XK_ALT, XK_DEL}) vnc->key(key, down);
		screen->take_focus();
	});
	quit->callback([](Fl_Widget *, void *) { win->hide(); });
	// Escape belongs to the other computer, it does not close the window
	win->callback([](Fl_Widget *, void *) {
		if (Fl::event() == FL_SHORTCUT && Fl::event_key() == FL_Escape) return;
		win->hide();
	});
	if (c.view_only) cad->deactivate();

	win->show();
	if (c.full_screen) win->fullscreen();
	layout();
	screen->take_focus();
	Fl::add_fd(vnc->fd(), FL_READ, fd_cb);
	Fl::add_timeout(POLL_TIME, timer_cb);
	while (win->shown()) Fl::wait();
	Fl::remove_timeout(timer_cb);
	if (alive) {
		Fl::remove_fd(vnc->fd());
		screen->release_keys();
	}
	return 0;
}
