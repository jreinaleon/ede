// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "dialogs.h"
#include "model.h"

#include <edelib/MessageBox.h>
#include <edelib/Nls.h>
#include <config.h>

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Return_Button.H>
#include <FL/Fl_Secret_Input.H>

#include <cstring>
#include <memory>
#include <pwd.h>

namespace ui {

namespace {

constexpr int PAD = 10, LINE = 26, ROW = LINE + 6, BUTTON_W = 110, BUTTON_H = 28;
constexpr int W = 440, LABEL = 160, FIELD = W - LABEL - 2 * PAD;

// runs a dialog until it is closed; true if it was accepted
struct Modal {
	std::unique_ptr<Fl_Double_Window> window;
	bool accepted = false;

	Modal(int h, const char *title) : window(new Fl_Double_Window(W, h)) {
		window->copy_label(title);
		window->set_modal();
	}

	static void accept_cb(Fl_Widget *, void *p) {
		auto *self = static_cast<Modal *>(p);
		self->accepted = true;
		self->window->hide();
	}
	static void cancel_cb(Fl_Widget *, void *p) { static_cast<Modal *>(p)->window->hide(); }

	// "OK" (Enter) and "Cancel"
	void buttons(const char *action) {
		const int y = window->h() - PAD - BUTTON_H;
		auto *yes = new Fl_Return_Button(W - 2 * BUTTON_W - 2 * PAD, y, BUTTON_W, BUTTON_H);
		yes->copy_label(action);
		yes->callback(accept_cb, this);
		auto *no = new Fl_Button(W - BUTTON_W - PAD, y, BUTTON_W, BUTTON_H, _("Cancel"));
		no->callback(cancel_cb, this);
	}

	bool run() {
		window->end();
		window->callback(cancel_cb, this);
		window->hotspot(window.get());
		accepted = false;
		window->show();
		while (window->shown()) Fl::wait();
		return accepted;
	}
};

// text of a box, wrapped, '@' being just a character
Fl_Box *text_box(int x, int y, int w, int h, const std::string &text) {
	auto *box = new Fl_Box(x, y, w, h);
	box->copy_label(literal(text).c_str());
	box->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_WRAP);
	return box;
}

void wipe_field(Fl_Input *input) {
	const std::string blank(static_cast<std::size_t>(input->size()), ' ');
	input->value(blank.c_str());
	input->value("");
}

// the two password fields; false (after saying why) if they will not do
bool read_password(Fl_Input *first, Fl_Input *second, std::string &hash) {
	if (!*first->value()) edelib::alert("%s", _("Write a password."));
	else if (std::strcmp(first->value(), second->value()) != 0) edelib::alert("%s", _("The two passwords are not the same."));
	else if (std::strlen(first->value()) > users::MAX_PASSWORD) edelib::alert("%s", _("The password is too long."));
	else {
		std::string password = first->value();
		const auto made = users::hash_password(password);
		users::wipe(password);
		if (made) {
			hash = *made;
			return true;
		}
		edelib::alert("%s", _("The password could not be encrypted."));
	}
	return false;
}

const char *name_problem(const std::string &name) {
	switch (users::check_login(name)) {
		case users::NameError::Empty: return _("Write a user name.");
		case users::NameError::TooLong: return _("The user name can have 32 characters at most.");
		case users::NameError::BadStart: return _("The user name must start with a small letter or '_'.");
		case users::NameError::BadCharacter:
			return _("The user name can only have small letters (without accents), digits, '-' and '_'.");
		case users::NameError::None: break;
	}
	return getpwnam(name.c_str()) ? _("That user name is already taken.") : nullptr;
}

const char *real_name_problem() {
	return _("The full name cannot have ':' or ',', and 128 characters at most.");
}

struct Names {
	Fl_Input *real, *login;
	std::string suggested;
};

// the user name follows the full name until it is written by hand
void real_cb(Fl_Widget *, void *p) {
	auto *n = static_cast<Names *>(p);
	if (n->suggested != n->login->value()) return;
	n->suggested = users::suggest_login(n->real->value());
	n->login->value(n->suggested.c_str());
}

}  // namespace

std::string literal(const std::string &text) {
	std::string out;
	for (char c : text) {
		out += c;
		if (c == '@') out += '@';
	}
	return out;
}

bool confirm(const std::string &question, const std::string &action) {
	Modal m(200, _("Please confirm"));
	text_box(PAD, PAD, W - 2 * PAD, 200 - 3 * PAD - BUTTON_H, question);
	auto *yes = new Fl_Button(W - 2 * BUTTON_W - 2 * PAD - 60, 200 - PAD - BUTTON_H, BUTTON_W + 60, BUTTON_H);
	yes->copy_label(action.c_str());
	yes->callback(Modal::accept_cb, &m);
	auto *no = new Fl_Return_Button(W - BUTTON_W - PAD, 200 - PAD - BUTTON_H, BUTTON_W, BUTTON_H, _("Cancel"));
	no->callback(Modal::cancel_cb, &m);
	no->take_focus();
	return m.run();
}

std::optional<NewUser> ask_new_user() {
	Modal m(PAD + 5 * ROW + BUTTON_H + 2 * PAD, _("Add user"));
	int y = PAD;
	const int x = LABEL + PAD;
	Names names{new Fl_Input(x, y, FIELD, LINE, _("Full name:")), nullptr, {}};
	y += ROW;
	names.login = new Fl_Input(x, y, FIELD, LINE, _("User name:"));
	y += ROW;
	auto *type = new Fl_Choice(x, y, FIELD, LINE, _("Account type:"));
	type->add(_("Standard"));
	type->add(_("Administrator"));
	type->value(0);
	y += ROW;
	auto *first = new Fl_Secret_Input(x, y, FIELD, LINE, _("Password:"));
	y += ROW;
	auto *second = new Fl_Secret_Input(x, y, FIELD, LINE, _("Repeat password:"));
	names.real->when(FL_WHEN_CHANGED);
	names.real->callback(real_cb, &names);
	m.buttons(_("Add"));
	names.real->take_focus();

	while (m.run()) {
		NewUser user;
		user.name = names.login->value();
		user.real_name = names.real->value();
		user.admin = type->value() == 1;
		if (!users::valid_real_name(user.real_name)) edelib::alert("%s", real_name_problem());
		else if (const char *problem = name_problem(user.name)) edelib::alert("%s", problem);
		else if (read_password(first, second, user.hash)) {
			wipe_field(first);
			wipe_field(second);
			return user;
		}
		// the dialog comes back with what was written
		m.window->begin();
	}
	wipe_field(first);
	wipe_field(second);
	return std::nullopt;
}

std::optional<std::string> ask_password(const std::string &login) {
	Modal m(PAD + 3 * ROW + BUTTON_H + 2 * PAD, _("Change password"));
	int y = PAD;
	const std::string who = std::string(_("User:")) + " " + login;
	text_box(PAD, y, W - 2 * PAD, LINE, who);
	y += ROW;
	auto *first = new Fl_Secret_Input(LABEL + PAD, y, FIELD, LINE, _("New password:"));
	y += ROW;
	auto *second = new Fl_Secret_Input(LABEL + PAD, y, FIELD, LINE, _("Repeat password:"));
	m.buttons(_("Change"));
	first->take_focus();

	std::optional<std::string> result;
	while (!result && m.run()) {
		std::string hash;
		if (read_password(first, second, hash)) result = hash;
		else m.window->begin();
	}
	wipe_field(first);
	wipe_field(second);
	return result;
}

std::optional<std::string> ask_real_name(const std::string &login, const std::string &now) {
	Modal m(PAD + 2 * ROW + BUTTON_H + 2 * PAD, _("Change name"));
	const std::string who = std::string(_("User:")) + " " + login;
	text_box(PAD, PAD, W - 2 * PAD, LINE, who);
	auto *name = new Fl_Input(LABEL + PAD, PAD + ROW, FIELD, LINE, _("Full name:"));
	name->value(now.c_str());
	m.buttons(_("Change"));
	name->take_focus();
	while (m.run()) {
		if (users::valid_real_name(name->value())) return std::string(name->value());
		edelib::alert("%s", real_name_problem());
		m.window->begin();
	}
	return std::nullopt;
}

std::optional<bool> ask_remove(const std::string &question) {
	Modal m(220, _("Delete user"));
	text_box(PAD, PAD, W - 2 * PAD, 100, question);
	auto *files = new Fl_Check_Button(PAD, 120, W - 2 * PAD, LINE, _("Delete also the home folder and the mail"));
	auto *yes = new Fl_Button(W - 2 * BUTTON_W - 2 * PAD - 60, 220 - PAD - BUTTON_H, BUTTON_W + 60, BUTTON_H,
	                          _("Delete user"));
	yes->callback(Modal::accept_cb, &m);
	auto *no = new Fl_Return_Button(W - BUTTON_W - PAD, 220 - PAD - BUTTON_H, BUTTON_W, BUTTON_H, _("Cancel"));
	no->callback(Modal::cancel_cb, &m);
	no->take_focus();
	if (!m.run()) return std::nullopt;
	return files->value() != 0;
}

}  // namespace ui
