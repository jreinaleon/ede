// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "dialogs.h"

#include "store.h"

#include <edelib/ToolBar.h>
#include <edelib/MessageBox.h>
#include <edelib/Nls.h>
#include <config.h>

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Return_Button.H>

#include <memory>

namespace ui {

namespace {

constexpr int PAD = 10, LINE = 26, BUTTON_W = 110, BUTTON_H = 28;
constexpr std::size_t GENERATED = 20;

// runs a dialog until it is closed; true if it was accepted
struct Modal {
	std::unique_ptr<Fl_Double_Window> window;
	bool accepted = false;

	Modal(int w, int h, const char *title) : window(new Fl_Double_Window(w, h)) {
		window->copy_label(title);
		window->set_modal();
	}

	static void accept_cb(Fl_Widget *, void *p) {
		auto *self = static_cast<Modal *>(p);
		self->accepted = true;
		self->window->hide();
	}
	static void cancel_cb(Fl_Widget *, void *p) { static_cast<Modal *>(p)->window->hide(); }

	bool run() {
		window->end();
		window->callback(cancel_cb, this);
		window->hotspot(window.get());
		window->show();
		while (window->shown()) Fl::wait();
		return accepted;
	}
};

struct Fields {
	Fl_Secret_Input *password;
	Fl_Input *shown;
	Fl_Check_Button *show;

	const char *value() const { return show->value() ? shown->value() : password->value(); }
	void set(const char *text) {
		password->value(text);
		shown->value(text);
	}
};

void show_cb(Fl_Widget *, void *p) {
	auto *f = static_cast<Fields *>(p);
	if (f->show->value()) {
		f->shown->value(f->password->value());
		f->password->hide();
		f->shown->show();
	} else {
		f->password->value(f->shown->value());
		f->shown->hide();
		f->password->show();
	}
}

void generate_cb(Fl_Widget *, void *p) {
	auto *f = static_cast<Fields *>(p);
	std::string made = keys::generate(GENERATED);
	if (made.empty()) return;
	f->set(made.c_str());
	keys::wipe(made);
}

// FLTK keeps a copy of what was typed: overwrite it before the widget goes
void forget(Fl_Input_ *input) {
	const int size = input->size();
	if (size <= 0) return;
	const std::string blank(static_cast<std::size_t>(size), ' ');
	input->value(blank.c_str());
	input->value("");
}

}  // namespace

template <class Input> int Field<Input>::handle(int event) {
	if ((event == FL_KEYBOARD || event == FL_SHORTCUT) && Fl::event_key() > FL_F && Fl::event_key() <= FL_F_Last) return 0;
	return Input::handle(event);
}
template class Field<Fl_Input>;
template class Field<Fl_Secret_Input>;

std::string literal(const std::string &text) {
	std::string out;
	for (char c : text) {
		out += c;
		if (c == '@') out += '@';
	}
	return out;
}

bool confirm(const std::string &question, const std::string &action) {
	const int w = 460, h = 180;
	Modal m(w, h, _("Please confirm"));
	auto *text = new Fl_Box(PAD, PAD, w - 2 * PAD, h - 3 * PAD - BUTTON_H);
	text->copy_label(literal(question).c_str());
	text->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_WRAP);
	auto *yes = new Fl_Button(w - 2 * BUTTON_W - 2 * PAD - 40, h - PAD - BUTTON_H, BUTTON_W + 40, BUTTON_H);
	yes->copy_label(action.c_str());
	yes->callback(Modal::accept_cb, &m);
	auto *no = new Fl_Return_Button(w - BUTTON_W - PAD, h - PAD - BUTTON_H, BUTTON_W, BUTTON_H, _("Cancel"));
	no->callback(Modal::cancel_cb, &m);
	no->take_focus();
	return m.run();
}

std::optional<Entry> ask_entry(const char *title, const Entry &now, bool details, bool keep) {
	const int w = 470, label = 140, field = w - label - 2 * PAD;
	const int rows = (details ? 4 : 2) + 1 + (keep ? 1 : 0);
	const int h = rows * (LINE + 6) + BUTTON_H + 3 * PAD;
	Entry out = now;
	for (;;) {
		Modal m(w, h, title);
		int y = PAD;
		auto *name = new Field<Fl_Input>(label + PAD, y, field, LINE, _("Name:"));
		name->value(out.name.c_str());
		y += LINE + 6;
		Fl_Input *user = nullptr, *address = nullptr;
		if (details) {
			user = new Field<Fl_Input>(label + PAD, y, field, LINE, _("User name:"));
			user->value(out.user.c_str());
			y += LINE + 6;
			address = new Field<Fl_Input>(label + PAD, y, field, LINE, _("Address:"));
			address->value(out.address.c_str());
			y += LINE + 6;
		}
		Fields f{};
		const int generate_w = 100;
		f.password = new Field<Fl_Secret_Input>(label + PAD, y, field - generate_w - 4, LINE, _("Password:"));
		f.shown = new Field<Fl_Input>(label + PAD, y, field - generate_w - 4, LINE, _("Password:"));
		f.shown->hide();
		auto *make = new Fl_Button(w - PAD - generate_w, y, generate_w, LINE, _("&Generate"));
		edelib::button_icon(make, "view-refresh");
		make->callback(generate_cb, &f);
		y += LINE + 6;
		f.show = new Fl_Check_Button(label + PAD, y, field, LINE, _("Sho&w the password"));
		f.show->callback(show_cb, &f);
		f.set(out.password.c_str());
		y += LINE + 6;
		if (keep) {
			auto *note = new Fl_Box(PAD, y, w - 2 * PAD, LINE, _("Leave the password empty to keep the one it has."));
			note->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
		}
		auto *ok = new Fl_Return_Button(w - 2 * BUTTON_W - 2 * PAD, h - PAD - BUTTON_H, BUTTON_W, BUTTON_H, _("&Save"));
		edelib::button_icon(ok, "document-save");
		ok->callback(Modal::accept_cb, &m);
		auto *cancel = new Fl_Button(w - BUTTON_W - PAD, h - PAD - BUTTON_H, BUTTON_W, BUTTON_H, _("Cancel"));
		cancel->callback(Modal::cancel_cb, &m);
		name->take_focus();
		const bool accepted = m.run();
		out.name = name->value();
		if (details) {
			out.user = user->value();
			out.address = address->value();
		}
		keys::wipe(out.password);
		if (accepted) out.password = f.value();
		forget(f.password);
		forget(f.shown);
		if (!accepted) return std::nullopt;
		if (out.name.empty()) edelib::alert("%s", _("Give it a name."));
		else if (out.password.empty() && !keep) edelib::alert("%s", _("Write the password, or generate one."));
		else return out;
	}
}

std::optional<std::string> ask_name(const char *title, const char *label) {
	const int w = 420, h = 2 * (LINE + 6) + BUTTON_H + 3 * PAD;
	Modal m(w, h, title);
	auto *text = new Fl_Box(PAD, PAD, w - 2 * PAD, LINE, label);
	text->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
	auto *name = new Field<Fl_Input>(PAD, PAD + LINE + 6, w - 2 * PAD, LINE);
	auto *ok = new Fl_Return_Button(w - 2 * BUTTON_W - 2 * PAD, h - PAD - BUTTON_H, BUTTON_W, BUTTON_H, _("C&reate"));
	ok->callback(Modal::accept_cb, &m);
	auto *cancel = new Fl_Button(w - BUTTON_W - PAD, h - PAD - BUTTON_H, BUTTON_W, BUTTON_H, _("Cancel"));
	cancel->callback(Modal::cancel_cb, &m);
	name->take_focus();
	if (!m.run() || !*name->value()) return std::nullopt;
	return std::string(name->value());
}

}  // namespace ui
