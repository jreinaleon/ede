// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// ede-passwords: the saved passwords, a front end of the Secret Service (gnome-keyring).

#include <edelib/ToolBar.h>
#include <edelib/Debug.h>
#include <edelib/MessageBox.h>
#include <edelib/Nls.h>
#include <edelib/SingleInstance.h>
#include <edelib/Window.h>
#include <edelib/WindowUtils.h>
#include <config.h>

#include "clip.h"
#include "dialogs.h"
#include "store.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Hold_Browser.H>

#include <edelib/Ede.h>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <memory>
#include <string>
#include <vector>

using ui::literal;

namespace {

constexpr int WIN_W = 860, WIN_H = 540, GAP = 8, LINE = 24, BUTTON_H = 28;
constexpr int SIDE_W = 220, RIGHT_X = SIDE_W + 2 * GAP, RIGHT_W = WIN_W - RIGHT_X - GAP;
constexpr int DETAILS_H = 5 * 20;
constexpr double SETTLE = 0.3;     // the service sends its signals in bursts
constexpr double FORGET = 45.0;    // a password leaves the clipboard and the window after this
constexpr double IDLE = 0.2, WAITING = 0.02;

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

std::unique_ptr<keys::Store> store;
keys::Clipboard clipboard;

std::vector<keys::Keyring> rings;
std::vector<std::size_t> side;  // the keyring of each line of the left list after the first
std::vector<const keys::Item *> listed;
std::string selected_ring;  // its path; empty: all the passwords
std::string selected_item;  // its path
std::string shown_item;     // whose password is on the screen
std::string shown_password;
std::string notice;
bool loaded = false, unavailable = false, loading = false, again = false;
int pending_actions = 0;

edelib::Window *win;
Fl_Hold_Browser *ring_list, *item_list;
Fl_Input *search;
Fl_Box *details, *password_box, *status_line;
Fl_Button *lock_button, *new_ring_button, *password_button, *default_button, *remove_ring_button;
Fl_Button *show_button, *copy_button, *user_button, *new_button, *edit_button, *delete_button;

void refresh_view();
void reload();

const keys::Keyring *ring_at(const std::string &path) {
	for (const auto &r : rings)
		if (r.path == path) return &r;
	return nullptr;
}

const keys::Keyring *ring_of(const std::string &item) {
	for (const auto &r : rings)
		for (const auto &i : r.items)
			if (i.path == item) return &r;
	return nullptr;
}

const keys::Item *current_item() {
	for (const keys::Item *i : listed)
		if (i->path == selected_item) return i;
	return nullptr;
}

// where a new password goes: the keyring chosen, else the default one, else the first
const keys::Keyring *target_ring() {
	if (const keys::Keyring *r = ring_at(selected_ring)) return r;
	for (const auto &r : rings)
		if (r.is_default) return &r;
	for (const auto &r : rings)
		if (!r.temporary) return &r;
	return nullptr;
}

std::string ring_name(const keys::Keyring &r) {
	if (r.temporary) return _("Temporary (until you log out)");
	return r.label.empty() ? std::string(_("(no name)")) : r.label;
}

std::string item_name(const keys::Item &i) { return i.label.empty() ? std::string(_("(no name)")) : i.label; }

std::string date_text(std::uint64_t seconds) {
	if (seconds == 0) return {};
	const std::time_t t = static_cast<std::time_t>(seconds);
	std::tm when{};
	if (!localtime_r(&t, &when)) return {};
	char text[128];
	return std::strftime(text, sizeof(text), "%x %H:%M", &when) ? text : "";
}

std::string error_text(const keys::Error &e) {
	if (e.unavailable) return _("No password service is available: install gnome-keyring.");
	if (e.unsupported) return _("The password service can't do this.");
	std::string said = e.message.substr(0, 300);
	return format(_("It did not work: %s"), said.c_str());
}

// ------------------------------------------------------------------ the password on screen

void hide_password() {
	keys::wipe(shown_password);
	shown_item.clear();
}

void forget_shown(void *) {
	hide_password();
	refresh_view();
}

void forget_clipboard(void *) {
	clipboard.clear();
	notice = _("The password was removed from the clipboard.");
	refresh_view();
}

// ------------------------------------------------------------------ actions

// a message of its own: not from inside an answer of the service
void say(const std::string &text) {
	Fl::add_timeout(0, [](void *p) {
		std::unique_ptr<std::string> t(static_cast<std::string *>(p));
		edelib::alert("%s", t->c_str());
	}, new std::string(text));
}

// what to do when an action ends
keys::Done report(const std::string &done_text) {
	pending_actions++;
	return [done_text](const keys::Error *error) {
		pending_actions--;
		notice.clear();
		if (error && error->cancelled)
			notice = _("Nothing was changed: the password window was closed or could not be shown.");
		else if (error) {
			notice = error_text(*error);
			say(notice);
		} else
			notice = done_text;
		reload();
		refresh_view();
	};
}

// reads the password of the chosen item and does \p then with it
void with_password(std::function<void(const keys::Item &, const keys::Secret &)> then) {
	const keys::Item *item = current_item();
	if (!item) return;
	const std::string path = item->path;
	store->secret(path, [path, then](const keys::Error *error, const keys::Secret &secret) {
		const keys::Item *now = current_item();
		if (error) {
			if (error->cancelled) return;
			notice = error_text(*error);
		} else if (!now || now->path != path)
			return;
		else if (!secret.text)
			notice = _("This is not a text: it can't be shown or copied.");
		else
			then(*now, secret);
		refresh_view();
	});
}

void show_cb(Fl_Widget *, void *) {
	if (!shown_item.empty()) {
		forget_shown(nullptr);
		return;
	}
	with_password([](const keys::Item &item, const keys::Secret &secret) {
		hide_password();
		shown_item = item.path;
		shown_password = secret.value;
		Fl::remove_timeout(forget_shown);
		Fl::add_timeout(FORGET, forget_shown);
	});
}

void copy_cb(Fl_Widget *, void *) {
	if (!copy_button->active()) return;
	with_password([](const keys::Item &, const keys::Secret &secret) {
		Fl::remove_timeout(forget_clipboard);
		if (!clipboard.copy(secret.value, true)) {
			notice = _("The password could not be copied.");
			return;
		}
		Fl::add_timeout(FORGET, forget_clipboard);
		notice = keys::Clipboard::can_mark_sensitive()
		             ? format(_("Copied. It leaves the clipboard in %d seconds or when this window closes."),
		                      static_cast<int>(FORGET))
		             : std::string(_("Copied. The clipboard history may keep it: wl-clipboard is too old."));
	});
}

void user_cb(Fl_Widget *, void *) {
	const keys::Item *item = current_item();
	if (!item) return;
	const std::string user = keys::user_of(item->attributes);
	if (user.empty()) return;
	Fl::copy(user.c_str(), static_cast<int>(user.size()), 1);
	notice = _("User name copied.");
	refresh_view();
}

keys::Attributes attributes_of(const ui::Entry &e) {
	keys::Attributes a{{keys::SCHEMA_KEY, keys::OWN_SCHEMA}};
	if (!e.user.empty()) a[keys::USER_KEY] = e.user;
	if (!e.address.empty()) a[keys::ADDRESS_KEY] = e.address;
	return a;
}

void add_password(const std::string &ring) {
	auto entry = ui::ask_entry(_("New password"), {}, true, false);
	if (!entry) return;
	store->add(ring, entry->name, attributes_of(*entry), entry->password, report(_("Saved.")));
	keys::wipe(entry->password);
}

void new_keyring(bool as_default) {
	const auto name = ui::ask_name(_("New keyring"), _("Name of the keyring:"));
	if (name) store->add_keyring(*name, as_default, report(_("Keyring created.")));
}

void new_cb(Fl_Widget *, void *) {
	if (!new_button->active()) return;
	const keys::Keyring *ring = target_ring();
	if (!ring) {
		if (ui::confirm(_("There is no keyring to keep passwords in yet. Create one?"), _("Create")))
			new_keyring(true);
		return;
	}
	const std::string path = ring->path;
	if (!ring->locked) {
		add_password(path);
		return;
	}
	// first the keyring has to be open
	keys::Done then = report({});
	store->unlock(path, [path, then](const keys::Error *error) {
		then(error);
		if (!error)
			Fl::add_timeout(0, [](void *p) {
				std::unique_ptr<std::string> ring_path(static_cast<std::string *>(p));
				add_password(*ring_path);
			}, new std::string(path));
	});
}

void edit_cb(Fl_Widget *, void *) {
	if (!edit_button->active()) return;
	const keys::Item *item = current_item();
	if (!item) return;
	// copies: the list is read again while the dialog is open
	const std::string path = item->path;
	keys::Attributes attributes = item->attributes;
	const bool own = keys::own_item(attributes);
	ui::Entry now{item->label, keys::user_of(attributes), keys::address_of(attributes), {}};
	auto entry = ui::ask_entry(_("Change password"), now, own, true);
	if (!entry) return;
	const keys::Attributes changed = attributes_of(*entry);
	hide_password();
	store->change(path, entry->name, own ? &changed : nullptr,
	              entry->password.empty() ? nullptr : &entry->password, report(_("Saved.")));
	keys::wipe(entry->password);
}

void delete_cb(Fl_Widget *, void *) {
	if (!delete_button->active()) return;
	const keys::Item *item = current_item();
	if (!item) return;
	const std::string path = item->path;
	std::string question = format(_("Delete the password \"%s\"?"), item_name(*item).substr(0, 200).c_str());
	if (!keys::own_item(item->attributes))
		question += std::string("\n") + _("The program that saved it will ask for it again.");
	if (!ui::confirm(question, _("Delete"))) return;
	store->remove(path, report(_("Deleted.")));
}

void lock_cb(Fl_Widget *, void *) {
	const keys::Keyring *ring = ring_at(selected_ring);
	if (!ring) return;
	if (ring->locked)
		store->unlock(ring->path, report(_("Unlocked.")));
	else {
		hide_password();
		clipboard.clear();
		store->lock(ring->path, report(_("Locked.")));
	}
	refresh_view();
}

void new_ring_cb(Fl_Widget *, void *) {
	new_keyring(std::none_of(rings.begin(), rings.end(), [](const keys::Keyring &r) { return r.is_default; }));
}

void password_cb(Fl_Widget *, void *) {
	if (!ring_at(selected_ring)) return;
	store->change_keyring_password(selected_ring, report(_("The password of the keyring was changed.")));
}

void default_cb(Fl_Widget *, void *) {
	if (!ring_at(selected_ring)) return;
	store->make_default(selected_ring, report(_("Programs save new passwords there now.")));
}

void remove_ring_cb(Fl_Widget *, void *) {
	const keys::Keyring *ring = ring_at(selected_ring);
	if (!ring) return;
	const std::string path = ring->path;
	const std::string question =
	    format(_("Delete the keyring \"%s\" and every password in it?"), ring_name(*ring).substr(0, 200).c_str()) +
	    "\n" + _("This can't be undone.");
	if (!ui::confirm(question, _("Delete"))) return;
	store->remove_keyring(path, report(_("Keyring deleted.")));
}

// ------------------------------------------------------------------ view

void set_active(Fl_Widget *w, bool active) {
	if (active) w->activate();
	else w->deactivate();
}

void set_text(Fl_Widget *w, const std::string &text) {
	const std::string shown = literal(text);
	if (w->label() && shown == w->label()) return;
	w->copy_label(shown.c_str());
	w->window()->redraw();
}

// the lines of a browser are changed only when they differ, so it keeps its place
void fill(Fl_Hold_Browser *list, const std::vector<std::string> &lines, int selected) {
	bool same = list->size() == static_cast<int>(lines.size());
	for (std::size_t n = 0; same && n < lines.size(); n++)
		same = lines[n] == list->text(static_cast<int>(n) + 1);
	if (!same) {
		list->clear();
		for (const auto &line : lines) list->add(line.c_str());
	}
	if (list->value() != selected) {
		if (selected > 0) list->value(selected);
		else list->deselect();
	}
}

void fill_side() {
	std::vector<std::string> lines{_("All passwords")};
	side.clear();
	int selected = 1;
	for (std::size_t n = 0; n < rings.size(); n++) {
		const keys::Keyring &r = rings[n];
		if (r.temporary && r.items.empty()) continue;
		std::string line = ring_name(r);
		if (r.locked) line += std::string(" - ") + _("locked");
		else if (r.is_default) line += std::string(" - ") + _("default");
		lines.push_back(line);
		side.push_back(n);
		if (r.path == selected_ring) selected = static_cast<int>(lines.size());
	}
	if (selected == 1) selected_ring.clear();
	fill(ring_list, lines, selected);
}

void fill_items() {
	listed.clear();
	for (const auto &r : rings) {
		if (!selected_ring.empty() && r.path != selected_ring) continue;
		for (const auto &i : r.items)
			if (keys::matches(i, search->value())) listed.push_back(&i);
	}
	std::vector<std::string> lines;
	int selected = 0;
	for (std::size_t n = 0; n < listed.size(); n++) {
		const keys::Item &i = *listed[n];
		lines.push_back(item_name(i) + "\t" + keys::user_of(i.attributes) + "\t" + keys::address_of(i.attributes));
		if (i.path == selected_item) selected = static_cast<int>(n) + 1;
	}
	if (selected == 0 && !listed.empty()) {
		selected = 1;
		selected_item = listed.front()->path;
	}
	fill(item_list, lines, selected);
	if (listed.empty()) selected_item.clear();
}

std::string item_details(const keys::Item &i) {
	const keys::Keyring *ring = ring_of(i.path);
	std::string text = item_name(i).substr(0, 200) + "\n";
	const std::string user = keys::user_of(i.attributes), address = keys::address_of(i.attributes);
	if (!user.empty()) text += format(_("User name: %s"), user.substr(0, 200).c_str()) + "\n";
	if (!address.empty()) text += format(_("Address: %s"), address.substr(0, 200).c_str()) + "\n";
	if (ring) text += format(_("Keyring: %s"), ring_name(*ring).substr(0, 100).c_str()) + "\n";
	const std::string when = date_text(i.modified);
	if (!when.empty()) text += format(_("Changed: %s"), when.c_str());
	return text;
}

void refresh_view() {
	fill_side();
	fill_items();

	const keys::Keyring *ring = ring_at(selected_ring);
	const keys::Item *item = current_item();
	if (!shown_item.empty() && (!item || item->path != shown_item)) hide_password();
	const keys::Keyring *holder = item ? ring_of(item->path) : nullptr;
	const bool idle = pending_actions == 0 && !unavailable && loaded;
	const bool open = item && holder && !holder->locked;

	if (item) set_text(details, item_details(*item));
	else if (ring && ring->locked)
		set_text(details, _("This keyring is locked. Unlock it to use its passwords."));
	else if (loaded && !unavailable)
		set_text(details, *search->value() ? _("No password matches.") : _("No saved passwords."));
	else
		set_text(details, "");

	std::string secret = item ? std::string(_("Password:")) + " " : std::string();
	if (item) secret += shown_item == item->path ? shown_password : std::string("********");
	set_text(password_box, secret);
	keys::wipe(secret);

	const char *show = shown_item.empty() ? _("&Show") : _("&Hide");
	if (std::strcmp(show_button->label(), show) != 0) {
		show_button->label(show);
		show_button->redraw();
	}
	set_active(show_button, idle && open);
	set_active(copy_button, idle && open && keys::Clipboard::available());
	set_active(user_button, item && !keys::user_of(item->attributes).empty());
	set_active(new_button, idle && !(ring && ring->temporary));
	set_active(edit_button, idle && open);
	set_active(delete_button, idle && open);

	const char *lock = ring && ring->locked ? _("&Unlock...") : _("&Lock");
	if (std::strcmp(lock_button->label(), lock) != 0) {
		lock_button->label(lock);
		lock_button->redraw();
	}
	const bool kept = ring && !ring->temporary;
	set_active(lock_button, idle && kept);
	set_active(new_ring_button, idle);
	set_active(password_button, idle && kept);
	set_active(default_button, idle && kept && !ring->is_default);
	set_active(remove_ring_button, idle && kept);

	std::string status = notice;
	if (pending_actions > 0) status = _("Waiting for the password service...");
	else if (!loaded) status = _("Reading...");
	set_text(status_line, status);
}

// ------------------------------------------------------------------ reading

void read_now(void *) {
	if (loading) {
		again = true;
		return;
	}
	loading = true;
	store->load([](const keys::Error *error, std::vector<keys::Keyring> found) {
		loading = false;
		loaded = true;
		unavailable = error && error->unavailable;
		listed.clear();
		rings = std::move(found);
		if (error) notice = error_text(*error);
		refresh_view();
		if (again) {
			again = false;
			reload();
		}
	});
}

void reload() {
	Fl::remove_timeout(read_now);
	Fl::add_timeout(SETTLE, read_now);
}

void pump(void *) {
	store->pump();
	clipboard.holds();  // collects wl-copy when something else was copied
	Fl::repeat_timeout(store->busy() ? WAITING : IDLE, pump);
}

// ------------------------------------------------------------------ window

void ring_cb(Fl_Widget *, void *) {
	const int line = ring_list->value();
	if (line <= 0) {
		refresh_view();
		return;
	}
	selected_ring = line == 1 ? std::string() : rings[side[static_cast<std::size_t>(line - 2)]].path;
	hide_password();
	refresh_view();
}

void item_cb(Fl_Widget *, void *) {
	const int line = item_list->value();
	if (line > 0 && line <= static_cast<int>(listed.size())) selected_item = listed[static_cast<std::size_t>(line - 1)]->path;
	refresh_view();
}

void search_cb(Fl_Widget *, void *) { refresh_view(); }

int shortcuts(int event) {
	if (event != FL_SHORTCUT || Fl::first_window() != win) return 0;
	const int key = Fl::event_key();
	const bool ctrl = Fl::event_state(FL_CTRL);
	if (key == FL_F + 5) reload();
	else if (ctrl && key == 'f') search->take_focus();
	else if (ctrl && key == 'n') new_cb(nullptr, nullptr);
	else if (ctrl && key == 'c') copy_cb(nullptr, nullptr);
	else if (key == FL_Delete && Fl::focus() == item_list) delete_cb(nullptr, nullptr);
	else return 0;
	return 1;
}

Fl_Button *button(int x, int y, int w, const char *label, Fl_Callback *cb) {
	auto *b = new Fl_Button(x, y, w, BUTTON_H, label);
	b->callback(cb);
	b->deactivate();
	return b;
}

void make_window() {
	win = new edelib::Window(WIN_W, WIN_H, _("Passwords"));
	win->begin();
	const int bottom = WIN_H - LINE - GAP;

	auto *left = new Fl_Group(0, 0, SIDE_W + GAP, bottom);
	const int side_buttons = 5 * (BUTTON_H + 4);
	ring_list = new Fl_Hold_Browser(GAP, GAP, SIDE_W, bottom - 2 * GAP - side_buttons);
	ring_list->format_char(0);
	ring_list->column_char(0);
	ring_list->callback(ring_cb);
	int y = ring_list->y() + ring_list->h() + 4;
	auto *column = new Fl_Group(GAP, y, SIDE_W, side_buttons);
	lock_button = button(GAP, y, SIDE_W, _("&Lock"), lock_cb);
	edelib::button_icon(lock_button, "system-lock-screen");
	new_ring_button = button(GAP, y += BUTTON_H + 4, SIDE_W, _("New &keyring..."), new_ring_cb);
	edelib::button_icon(new_ring_button, "list-add");
	password_button = button(GAP, y += BUTTON_H + 4, SIDE_W, _("Change &password..."), password_cb);
	default_button = button(GAP, y += BUTTON_H + 4, SIDE_W, _("Make de&fault"), default_cb);
	remove_ring_button = button(GAP, y += BUTTON_H + 4, SIDE_W, _("Delete keyrin&g..."), remove_ring_cb);
	column->end();
	left->resizable(ring_list);
	left->end();

	auto *right = new Fl_Group(RIGHT_X, 0, RIGHT_W, bottom);
	y = GAP;
	search = new ui::Field<Fl_Input>(RIGHT_X + 70, y, RIGHT_W - 70, LINE, _("Search:"));
	search->when(FL_WHEN_CHANGED);
	search->callback(search_cb);
	y += LINE + GAP;

	const int list_h = bottom - y - DETAILS_H - LINE - 2 * BUTTON_H - 5 * GAP;
	item_list = new Fl_Hold_Browser(RIGHT_X, y, RIGHT_W, list_h);
	static const int widths[] = {250, 180, 0};
	item_list->column_widths(widths);
	item_list->format_char(0);
	item_list->callback(item_cb);
	y += list_h + GAP;

	details = new Fl_Box(RIGHT_X, y, RIGHT_W, DETAILS_H);
	details->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_CLIP | FL_ALIGN_WRAP);
	y += DETAILS_H + GAP;

	const int third = (RIGHT_W - 2 * GAP) / 3;
	password_box = new Fl_Box(RIGHT_X, y, RIGHT_W, LINE);
	password_box->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
	y += LINE + GAP;
	auto *secrets = new Fl_Group(RIGHT_X, y, RIGHT_W, BUTTON_H);
	show_button = button(RIGHT_X, y, third, _("&Show"), show_cb);
	copy_button = button(RIGHT_X + third + GAP, y, third, _("&Copy password"), copy_cb);
	edelib::button_icon(copy_button, "edit-copy");
	user_button = button(RIGHT_X + 2 * (third + GAP), y, third, _("Copy &user name"), user_cb);
	edelib::button_icon(user_button, "edit-copy");
	secrets->end();
	if (!keys::Clipboard::available()) copy_button->tooltip(_("Needs the program wl-copy (wl-clipboard)."));
	y += BUTTON_H + GAP;
	auto *changes = new Fl_Group(RIGHT_X, y, RIGHT_W, BUTTON_H);
	new_button = button(RIGHT_X, y, third, _("&New password..."), new_cb);
	edelib::button_icon(new_button, "list-add");
	edit_button = button(RIGHT_X + third + GAP, y, third, _("&Edit..."), edit_cb);
	edelib::button_icon(edit_button, "document-edit");
	delete_button = button(RIGHT_X + 2 * (third + GAP), y, third, _("&Delete..."), delete_cb);
	edelib::button_icon(delete_button, "edit-delete");
	changes->end();
	right->resizable(item_list);
	right->end();

	auto *status = new Fl_Group(0, bottom, WIN_W, LINE + GAP);
	status_line = new Fl_Box(GAP, bottom, WIN_W - 2 * GAP, LINE);
	status_line->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
	status->end();

	win->resizable(right);
	win->size_range(WIN_W, WIN_H);
	win->end();
	Fl::add_handler(shortcuts);
}

}  // namespace

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-passwords");

	int first = 1;
	Fl::args(argc, argv, first);
	if (first < argc) {
		std::printf("%s", _("Usage: ede-passwords\n\nThe passwords saved in the keyrings.\n"));
		return std::strcmp(argv[first], "--help") == 0 ? 0 : 1;
	}
	if (!edelib::single_instance("ede-passwords", argc, argv)) return 0;

	make_window();
	edelib::window_center_on_screen(win);
	win->show(argc, argv);
	search->take_focus();

	store = std::make_unique<keys::Store>();
	store->on_change(reload);
	refresh_view();
	read_now(nullptr);
	Fl::add_timeout(WAITING, pump);
	const int result = Fl::run();

	hide_password();
	clipboard.clear();
	store.reset();
	return result;
}
