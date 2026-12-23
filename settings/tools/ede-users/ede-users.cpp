// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// ede-users: the accounts of the computer, a front end of accountsservice on the system bus.

#include <edelib/ToolBar.h>
#include <edelib/Debug.h>
#include <edelib/MessageBox.h>
#include <edelib/Nls.h>
#include <edelib/SdbusFltk.h>
#include <edelib/SingleInstance.h>
#include <edelib/Window.h>
#include <edelib/WindowUtils.h>
#include <config.h>

#include "client.h"
#include "dialogs.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Hold_Browser.H>

#include <edelib/Ede.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <memory>
#include <string>
#include <unistd.h>
#include <vector>

namespace {

constexpr int WIN_W = 640, WIN_H = 400, GAP = 8, LINE = 24, BUTTON_H = 28;
constexpr int LIST_W = 220, RIGHT_X = LIST_W + 2 * GAP, RIGHT_W = WIN_W - RIGHT_X - GAP;
constexpr double SETTLE = 0.4;  // the service sends its signals in bursts

constexpr const char *MATCH = "type='signal',sender='org.freedesktop.Accounts'";

std::string format(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
std::string format(const char *fmt, ...) {
	char text[1024];
	va_list ap;
	va_start(ap, fmt);
	std::vsnprintf(text, sizeof(text), fmt, ap);
	va_end(ap);
	return text;
}

// ------------------------------------------------------------------ state

std::unique_ptr<sdbus::IConnection> bus;
std::unique_ptr<edelib::SdbusFltk> bus_loop;
std::unique_ptr<users::Client> client;
sdbus::Slot changes;

std::vector<users::User> all;
int selected = -1;
bool loaded = false, available = true, reload_pending = false;
std::string working;  // what is being done, for the status line; empty: nothing
std::string notice;   // the result of the last action
std::string show_login;  // the account to select at the next reading
std::uint64_t me;

edelib::Window *win;
Fl_Hold_Browser *list;
Fl_Box *info, *status_line;
Fl_Button *add_button, *name_button, *password_button, *type_button, *lock_button, *remove_button;

void refresh_view();
void reload();

// the D-Bus connection is served after every call: the answers come through the FLTK loop
void process() {
	if (bus_loop) bus_loop->process();
}

const users::User *current() {
	return selected >= 0 && selected < static_cast<int>(all.size()) ? &all[static_cast<std::size_t>(selected)]
	                                                                 : nullptr;
}

// ------------------------------------------------------------------ texts

std::string title(const users::User &u) {
	const std::string real = users::printable(u.real_name);
	return real.empty() ? u.name : real;
}

std::string details(const users::User &u) {
	std::string text = title(u) + "\n\n";
	text += format(_("User name: %s"), u.name.c_str()) + "\n";
	text += format(_("Account type: %s"), u.admin() ? _("Administrator") : _("Standard")) + "\n";
	text += format(_("Home folder: %s"), users::printable(u.home).c_str()) + "\n";
	const char *password = u.locked ? _("Account locked")
	                       : u.password_mode == users::PASSWORD_NONE ? _("No password")
	                       : u.password_mode == users::PASSWORD_AT_LOGIN ? _("Set at the next login")
	                                                                      : _("Set");
	text += format(_("Password: %s"), password) + "\n";
	if (u.logged_in) text += std::string(_("Logged in now")) + "\n";
	else if (u.login_time > 0) {
		const std::time_t when = static_cast<std::time_t>(u.login_time);
		std::tm tm{};
		char date[64];
		if (localtime_r(&when, &tm) && std::strftime(date, sizeof(date), "%x %X", &tm))
			text += format(_("Last login: %s"), date) + "\n";
	}
	if (!u.local) text += std::string(_("This account comes from a network and cannot be changed here.")) + "\n";
	else if (users::last_admin(all, u))
		text += std::string(_("It is the only administrator, so it cannot be deleted, locked or made standard.")) + "\n";
	return text;
}

std::string error_text(const users::Error &e) {
	if (e.name.ends_with("PermissionDenied") || e.name.ends_with("NotAuthorized"))
		return _("Nothing was changed: the permission was not given.");
	if (e.name.ends_with("UserExists")) return _("That user name is already taken.");
	if (e.name.ends_with("ServiceUnknown") || e.name.ends_with("NameHasNoOwner"))
		return _("The accounts service (accountsservice) is not available.");
	std::string said = users::printable(e.message);
	if (said.size() > 400) said.resize(400);
	return format(_("It did not work: %s"), said.c_str());
}

// ------------------------------------------------------------------ reading

void read_now(void *) {
	reload_pending = false;
	if (!client) return;
	const users::User *u = current();
	const std::uint64_t keep = u ? u->uid : me;
	const std::string wanted = std::move(show_login);
	show_login.clear();
	client->list(users::local_people(), [keep, wanted](std::optional<users::Error> error, std::vector<users::User> found) {
		loaded = true;
		available = !error;
		if (error) E_WARNING(_("Unable to read the accounts: %s\n"), error->message.c_str());
		all = std::move(found);
		selected = all.empty() ? -1 : 0;
		for (std::size_t i = 0; i < all.size(); ++i)
			if (wanted.empty() ? all[i].uid == keep : all[i].name == wanted) selected = static_cast<int>(i);
		refresh_view();
	});
	process();
}

void reload() {
	if (!client || reload_pending) return;
	reload_pending = true;
	Fl::add_timeout(SETTLE, read_now);
}

// ------------------------------------------------------------------ actions

// runs when an action ends; the message is shown outside the D-Bus reply, which it would stop
void finished(const std::string &done_text, const std::optional<users::Error> &error) {
	working.clear();
	notice = error ? error_text(*error) : done_text;
	if (error) {
		auto *text = new std::string(notice);
		Fl::add_timeout(0, [](void *p) {
			std::unique_ptr<std::string> message(static_cast<std::string *>(p));
			edelib::alert("%s", message->c_str());
		}, text);
	}
	reload();
	refresh_view();
}

users::Done report(const std::string &done_text) {
	return [done_text](std::optional<users::Error> error) { finished(done_text, error); };
}

void begin(const std::string &what) {
	working = what;
	notice.clear();
	refresh_view();
}

/*
 * Runs a change on an account only if it is still the one the user was shown and the change
 * is still allowed: things may have changed while a dialog was open.
 */
void if_still(const users::User &shown, bool users::Allowed::*wanted, const std::string &what,
              std::function<void(const users::User &)> change) {
	begin(what);
	client->list(users::local_people(), [shown, wanted, change](std::optional<users::Error> error,
	                                                            const std::vector<users::User> &now) {
		if (error) {
			finished({}, error);
			return;
		}
		for (const auto &u : now) {
			if (!users::same_account(shown, u) || !(users::allowed(now, u, me).*wanted)) continue;
			change(u);
			return;
		}
		finished({}, users::Error{"", _("The account changed in the meantime, so nothing was done.")});
	});
	process();
}

void add_cb(Fl_Widget *, void *) {
	const auto user = ui::ask_new_user();
	if (!user || !working.empty()) return;
	begin(_("Adding the user..."));
	const std::string name = user->name;
	client->create(user->name, user->real_name, user->admin, user->hash,
	               [name](std::optional<users::Error> error, bool created) {
		if (error && created) {
			error->message = _("The account was added but has no password yet, so it cannot be used. Set one.");
			error->name.clear();
		}
		if (created) show_login = name;
		finished(format(_("User %s added."), name.c_str()), error);
	});
	process();
}

void name_cb(Fl_Widget *, void *) {
	const users::User *u = current();
	if (!u) return;
	const users::User shown = *u;
	const auto name = ui::ask_real_name(shown.name, shown.real_name);
	if (!name || *name == shown.real_name || !working.empty()) return;
	if_still(shown, &users::Allowed::rename, _("Changing the name..."), [name](const users::User &now) {
		client->set_real_name(now.path, *name, report(_("Name changed.")));
		process();
	});
}

void password_cb(Fl_Widget *, void *) {
	const users::User *u = current();
	if (!u) return;
	const users::User shown = *u;
	const auto hash = ui::ask_password(shown.name);
	if (!hash || !working.empty()) return;
	if_still(shown, &users::Allowed::password, _("Changing the password..."), [hash](const users::User &now) {
		client->set_password(now.path, *hash, report(_("Password changed.")));
		process();
	});
}

void type_cb(Fl_Widget *, void *) {
	const users::User *u = current();
	if (!u) return;
	const users::User shown = *u;
	const bool admin = !shown.admin();
	std::string question =
	    admin ? format(_("Make %s an administrator? Administrators can change anything in this computer."),
	                   shown.name.c_str())
	          : format(_("Make %s a standard user?"), shown.name.c_str());
	if (!admin && shown.uid == me)
		question += std::string("\n\n") + _("It is your own account: you will not be able to do this again by yourself.");
	if (!ui::confirm(question, admin ? _("Make administrator") : _("Make standard")) || !working.empty()) return;
	if_still(shown, admin ? &users::Allowed::make_admin : &users::Allowed::make_standard,
	         _("Changing the account type..."), [admin](const users::User &now) {
		client->set_admin(now.path, admin, report(_("Account type changed. It counts from the next login.")));
		process();
	});
}

void lock_cb(Fl_Widget *, void *) {
	const users::User *u = current();
	if (!u) return;
	const users::User shown = *u;
	const bool lock = !shown.locked;
	if (lock && (!ui::confirm(format(_("Lock the account %s? It will not be able to log in with its password."),
	                                 shown.name.c_str()), _("Lock")) || !working.empty()))
		return;
	if (!working.empty()) return;
	if_still(shown, lock ? &users::Allowed::lock : &users::Allowed::unlock,
	         lock ? _("Locking the account...") : _("Unlocking the account..."), [lock](const users::User &now) {
		client->set_locked(now.path, lock, report(lock ? _("Account locked.") : _("Account unlocked.")));
		process();
	});
}

void remove_cb(Fl_Widget *, void *) {
	const users::User *u = current();
	if (!u) return;
	const users::User shown = *u;
	const auto files = ui::ask_remove(format(_("Delete the user %s? What is in the home folder is kept unless you "
	                                           "mark the box, and then it cannot be recovered."),
	                                         shown.name.c_str()));
	if (!files || !working.empty()) return;
	const bool with_files = *files;
	if_still(shown, &users::Allowed::remove, _("Deleting the user..."), [with_files](const users::User &now) {
		client->remove(now.uid, with_files, report(format(_("User %s deleted."), now.name.c_str())));
		process();
	});
}

// ------------------------------------------------------------------ window

void set_active(Fl_Widget *w, bool on) {
	if (on) w->activate();
	else w->deactivate();
}

void refresh_view() {
	list->clear();
	for (const auto &u : all) {
		std::string line = title(u);
		if (u.uid == me) line += std::string(" ") + _("(you)");
		list->add(line.c_str());
	}
	if (selected >= 0) list->value(selected + 1);

	const users::User *u = current();
	std::string text;
	if (!available) text = _("The accounts service (accountsservice) is not available.");
	else if (u) text = details(*u);
	else if (loaded) text = _("There are no users.");
	info->copy_label(ui::literal(text).c_str());

	const bool ready = available && loaded && working.empty();
	const users::Allowed a = ready && u ? users::allowed(all, *u, me) : users::Allowed();
	set_active(add_button, ready);
	set_active(name_button, a.rename);
	set_active(password_button, a.password);
	set_active(type_button, a.make_admin || a.make_standard);
	type_button->label(u && u->admin() ? _("Make &standard") : _("Make &administrator"));
	set_active(lock_button, a.lock || a.unlock);
	lock_button->label(u && u->locked ? _("&Unlock") : _("&Lock"));
	set_active(remove_button, a.remove);

	const std::string status = !loaded ? std::string(_("Reading the users..."))
	                           : working.empty() ? notice : working;
	status_line->copy_label(ui::literal(status).c_str());
	win->redraw();
}

void list_cb(Fl_Widget *, void *) {
	if (list->value() > 0) selected = list->value() - 1;
	refresh_view();
}

void close_cb(Fl_Widget *, void *) { win->hide(); }

int shortcuts(int event) {
	if (event != FL_SHORTCUT || Fl::first_window() != win) return 0;
	if (Fl::event_key() == FL_F + 5) {
		reload();
		return 1;
	}
	return 0;
}

Fl_Button *button(int x, int y, int w, const char *label, Fl_Callback *cb) {
	auto *b = new Fl_Button(x, y, w, BUTTON_H, label);
	b->callback(cb);
	b->deactivate();
	return b;
}

void make_window() {
	win = new edelib::Window(WIN_W, WIN_H, _("Users"));
	win->begin();
	const int bottom = WIN_H - LINE - GAP;
	const int list_h = bottom - BUTTON_H - 3 * GAP;

	list = new Fl_Hold_Browser(GAP, GAP, LIST_W, list_h);
	list->format_char(0);
	list->column_char(0);
	list->callback(list_cb);
	add_button = button(GAP, GAP + list_h + GAP, LIST_W, _("Add &user..."), add_cb);
	edelib::button_icon(add_button, "list-add");

	const int half = (RIGHT_W - GAP) / 2;
	const int rows_h = 3 * BUTTON_H + 2 * GAP;
	auto *right = new Fl_Group(RIGHT_X, 0, RIGHT_W, bottom);
	info = new Fl_Box(RIGHT_X, GAP, RIGHT_W, bottom - rows_h - 3 * GAP);
	info->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_WRAP | FL_ALIGN_CLIP);
	int y = bottom - rows_h - GAP;
	auto *buttons = new Fl_Group(RIGHT_X, y, RIGHT_W, rows_h);
	name_button = button(RIGHT_X, y, half, _("Change &name..."), name_cb);
	edelib::button_icon(name_button, "document-edit");
	password_button = button(RIGHT_X + half + GAP, y, half, _("&Password..."), password_cb);
	edelib::button_icon(password_button, "dialog-password");
	y += BUTTON_H + GAP;
	type_button = button(RIGHT_X, y, half, _("Make &administrator"), type_cb);
	lock_button = button(RIGHT_X + half + GAP, y, half, _("&Lock"), lock_cb);
	edelib::button_icon(lock_button, "system-lock-screen");
	y += BUTTON_H + GAP;
	remove_button = button(RIGHT_X + half + GAP, y, half, _("&Delete user..."), remove_cb);
	edelib::button_icon(remove_button, "list-remove");
	buttons->end();
	right->resizable(info);
	right->end();

	status_line = new Fl_Box(GAP, bottom, WIN_W - 2 * GAP, LINE);
	status_line->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);

	win->resizable(right);
	win->size_range(WIN_W, WIN_H);
	win->callback(close_cb);
	win->end();
	Fl::add_handler(shortcuts);
}

void connect() {
	try {
		bus = sdbus::createSystemBusConnection();
		client = std::make_unique<users::Client>(*bus);
		changes = bus->addMatch(MATCH, [](sdbus::Message) { reload(); }, sdbus::return_slot);
		bus_loop = std::make_unique<edelib::SdbusFltk>(*bus);
		// asking starts the service if it is not running
		read_now(nullptr);
	} catch (const sdbus::Error &e) {
		E_WARNING(_("Unable to read the accounts: %s\n"), e.getMessage().c_str());
		loaded = true;
		available = false;
	}
}

}  // namespace

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-users");

	int first = 1;
	Fl::args(argc, argv, first);
	if (first < argc) {
		std::printf("%s", _("Usage: ede-users\n\nThe user accounts of the computer.\n"));
		return std::strcmp(argv[first], "--help") == 0 ? 0 : 1;
	}
	if (!edelib::single_instance("ede-users", argc, argv)) return 0;

	me = getuid();
	make_window();
	edelib::window_center_on_screen(win);
	win->show(argc, argv);
	list->take_focus();
	refresh_view();
	connect();
	refresh_view();
	const int result = Fl::run();

	// the connection goes before the library's own statics
	bus_loop.reset();
	changes.reset();
	client.reset();
	bus.reset();
	return result;
}
