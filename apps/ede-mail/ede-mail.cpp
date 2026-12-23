// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// ede-mail: folders, list of messages and the message; a window to write one. Several accounts,
// each with a password or an OAuth 2.0 sign-in.
// Everything that uses the network runs in a second thread, so the window never stops.

#include <edelib/Handle.h>
#include <edelib/ToolBar.h>
#include <edelib/Window.h>
#include <edelib/Nls.h>
#include <config.h>

#include "account.h"
#include "contacts.h"
#include "imap.h"
#include "message.h"
#include "oauth.h"
#include "secret.h"
#include "smtp.h"

#include "Document.h"
#include "EditorWidget.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Hold_Browser.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Int_Input.H>
#include <FL/Fl_Menu_Bar.H>
#include <FL/Fl_Menu_Button.H>
#include <FL/Fl_Native_File_Chooser.H>
#include <FL/Fl_Return_Button.H>
#include <FL/Fl_Secret_Input.H>
#include <FL/Fl_Text_Buffer.H>
#include <FL/Fl_Text_Display.H>
#include <FL/Fl_Tile.H>
#include <FL/fl_ask.H>
#include <FL/platform.H>

#include <edelib/Db.h>
#include <edelib/Ede.h>

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include <sys/wait.h>
#include <unistd.h>

namespace {

using mail::Account;
using mail::Auth;
using mail::Security;

constexpr std::size_t kMaxAttachments = 25u * 1024 * 1024;  // of one message, a safeguard
constexpr int kSignInSeconds = 300;

struct Slot {
	Account account;
	std::string secret;  // the password, or the OAuth refresh token
	std::vector<mail::Folder> folders;
};

std::vector<Slot> slots;
std::size_t shown_account = 0;  // the account whose folder is shown
long fetch_count = 200, check_minutes = 5;

Slot &cur() {
	if (slots.empty()) slots.emplace_back();
	if (shown_account >= slots.size()) shown_account = 0;
	return slots[shown_account];
}

Slot *slot_of(int id) {
	for (Slot &s : slots)
		if (s.account.id == id) return &s;
	return nullptr;
}

// What the thread needs to reach an account
struct Login {
	Account account;
	std::string secret;
};

Login login_of(const Slot &slot) { return {slot.account, slot.secret}; }

mail::Provider provider_of(Auth auth) { return auth == Auth::Google ? mail::google_provider() : mail::microsoft_provider(); }

// Where the keyring keeps the secret of an account
std::string keyring_server(const Account &a) { return (a.auth == Auth::Password ? "" : "oauth:") + a.imap.host; }

// ---- the network thread ----

// A job runs in the thread and returns what has to be done in the window afterwards
using Job = std::function<std::function<void()>()>;

// Used by the thread only
std::map<int, std::unique_ptr<mail::Imap>> connections;  // by account
struct Access {
	std::string given;  // the refresh token it came from
	mail::Tokens tokens;
};
std::map<int, Access> access_tokens;

std::mutex jobs_mutex;
std::condition_variable jobs_ready;
std::deque<Job> jobs;
int pending_jobs = 0;  // used by the window only
bool stopping = false;

void deliver(void *data) {
	std::unique_ptr<std::function<void()>> f(static_cast<std::function<void()> *>(data));
	pending_jobs--;
	(*f)();
}

void worker() {
	for (;;) {
		Job job;
		{
			std::unique_lock lock(jobs_mutex);
			jobs_ready.wait(lock, [] { return stopping || !jobs.empty(); });
			if (stopping) return;
			job = std::move(jobs.front());
			jobs.pop_front();
		}
		auto *done = new std::function<void()>(job());
		while (Fl::awake(deliver, done) != 0) std::this_thread::sleep_for(std::chrono::milliseconds(20));
	}
}

void run(Job job) {
	pending_jobs++;
	std::lock_guard lock(jobs_mutex);
	jobs.push_back(std::move(job));
	jobs_ready.notify_one();
}

// In the thread: what to give the servers, the password or an access token that still works
std::string credential(const Login &login, std::string &secret) {
	const Account &a = login.account;
	if (a.auth == Auth::Password) {
		secret = login.secret;
		return {};
	}
	Access &access = access_tokens[a.id];
	if (access.given != login.secret) access = {login.secret, {{}, login.secret, 0}};
	if (access.tokens.access.empty() || access.tokens.expires < std::time(nullptr) + 60) {
		const std::string before = access.tokens.refresh;
		std::string error;
		if (!mail::refresh_tokens(provider_of(a.auth), {a.client_id, a.client_secret}, access.tokens, error)) return error;
		// some providers give a new refresh token each time
		if (access.tokens.refresh != before) mail::store_password(a.imap.user, keyring_server(a), access.tokens.refresh);
	}
	secret = access.tokens.access;
	return {};
}

mail::Server with_auth(mail::Server server, Auth auth) {
	server.bearer = auth != Auth::Password;
	return server;
}

// In the thread: a usable connection. Empty string: ready.
std::string ensure_connected(const Login &login, mail::Imap *&imap) {
	std::unique_ptr<mail::Imap> &c = connections[login.account.id];
	if (!c) c = std::make_unique<mail::Imap>();
	imap = c.get();
	if (imap->connected() && imap->alive()) return {};
	std::string secret, error = credential(login, secret);
	if (!error.empty()) return error;
	return imap->connect(with_auth(login.account.imap, login.account.auth), secret) ? std::string() : imap->error();
}

// In the thread, before anything uses the account again
void drop_connection(int id) {
	connections.erase(id);
	access_tokens.erase(id);
}

// ---- the window ----

struct Item {
	mail::Header header;
	std::string from, subject, date;
};

Fl_Double_Window *win;
Fl_Hold_Browser *folder_list, *message_list;
Fl_Box *head_box, *status_line;
Fl_Text_Display *view;
Fl_Text_Buffer *view_text;
Fl_Choice *attachment_choice;
Fl_Button *save_attachment_button, *reply_button, *reply_all_button, *forward_button, *delete_button;

std::vector<std::pair<std::size_t, int>> folder_lines;  // account, folder (-1: the account itself)
std::vector<Item> items;  // newest first, as shown
std::string folder = "INBOX";
mail::Message current;
unsigned long current_uid = 0;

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

void problem(const std::string &what, const std::string &error) { say(what + ": " + error); }

std::string date_text(std::time_t when) {
	if (when == 0) return {};
	std::tm tm{}, now_tm{};
	const std::time_t now = std::time(nullptr);
	localtime_r(&when, &tm);
	localtime_r(&now, &now_tm);
	char buf[64];
	const bool today = tm.tm_year == now_tm.tm_year && tm.tm_yday == now_tm.tm_yday;
	if (!std::strftime(buf, sizeof buf, today ? "%H:%M" : "%x", &tm)) return {};
	return buf;
}

std::string clean(std::string s) {
	for (char &c : s)
		if (c == '\t' || c == '\n' || c == '\r') c = ' ';
	return s;
}

// "Ann <ann@x>" as "Ann"
std::string short_name(const std::string &from) {
	const std::size_t lt = from.find(" <");
	std::string name = lt == std::string::npos ? from : from.substr(0, lt);
	if (name.size() > 1 && name.front() == '"' && name.back() == '"') name = name.substr(1, name.size() - 2);
	return name;
}

void set_actions(bool on) {
	for (Fl_Button *b : {reply_button, reply_all_button, forward_button, delete_button}) {
		if (on) b->activate();
		else b->deactivate();
	}
}

void clear_message() {
	current = mail::Message{};
	current_uid = 0;
	head_box->copy_label("");
	view_text->text("");
	attachment_choice->clear();
	attachment_choice->value(-1);
	attachment_choice->hide();
	save_attachment_button->hide();
	set_actions(false);
	win->redraw();
}

void show_folders() {
	const int top = folder_list->topline();
	folder_list->clear();
	folder_lines.clear();
	int chosen = 0;
	const bool many = slots.size() > 1;
	for (std::size_t a = 0; a < slots.size(); a++) {
		if (many) {
			folder_list->add(("@b@." + clean(slots[a].account.address)).c_str());
			folder_lines.emplace_back(a, -1);
		}
		const std::vector<mail::Folder> &folders = slots[a].folders;
		for (std::size_t i = 0; i < folders.size(); i++) {
			const bool inbox = folders[i].name == "INBOX";
			// the usual folders by their names in the user's language
			std::string name = folders[i].display;
			if (inbox) name = _("Inbox");
			else if (folders[i].sent && name == "Sent") name = _("Sent");
			else if (folders[i].trash && name == "Trash") name = _("Trash");
			folder_list->add(((many ? "@.   " : "@.") + clean(name)).c_str());
			folder_lines.emplace_back(a, int(i));
			if (a == shown_account && folders[i].name == folder) chosen = int(folder_lines.size());
		}
	}
	folder_list->value(chosen);
	folder_list->topline(top);
}

std::string item_line(const Item &item) {
	// bold while not read
	const std::string style = item.header.seen ? "@." : "@b@.";
	return style + item.from + "\t" + style + item.subject + "\t" + style + item.date;
}

void show_list() {
	const int top = message_list->topline();
	message_list->clear();
	int chosen = 0;
	for (std::size_t i = 0; i < items.size(); i++) {
		message_list->add(item_line(items[i]).c_str());
		if (items[i].header.uid == current_uid) chosen = int(i) + 1;
	}
	message_list->value(chosen);
	message_list->topline(top);
}

std::string count_text(std::size_t n) {
	char buf[96];
	std::snprintf(buf, sizeof buf, _("Messages: %d"), int(n));
	return buf;
}

// Folders and the list of the chosen one, of the active account
void refresh() {
	const Slot &slot = cur();
	if (!slot.account.complete() || slot.secret.empty()) return;
	say(_("Looking for mail..."));
	const Login login = login_of(slot);
	const std::string name = folder;
	const long count = fetch_count;
	run([login, name, count]() -> std::function<void()> {
		mail::Imap *imap = nullptr;
		std::string error = ensure_connected(login, imap);
		std::vector<mail::Folder> found;
		std::vector<Item> list;
		unsigned long exists = 0;
		std::vector<mail::Header> headers;
		if (error.empty() && !(imap->list(found) && imap->select(name, exists) &&
		                       imap->headers(exists, static_cast<unsigned long>(count), headers)))
			error = imap->error();
		for (auto it = headers.rbegin(); it != headers.rend(); ++it) {
			const mail::Message m = mail::parse_message(it->fields);
			Item item;
			item.from = clean(short_name(m.from));
			item.subject = clean(m.subject);
			item.date = date_text(m.date);
			item.header = std::move(*it);
			list.push_back(std::move(item));
		}
		const int id = login.account.id;
		return [error, found = std::move(found), list = std::move(list), name, id]() mutable {
			if (!error.empty()) {
				problem(_("Can't get the mail"), error);
				return;
			}
			Slot *slot = slot_of(id);
			if (!slot) return;  // removed meanwhile
			slot->folders = std::move(found);
			show_folders();
			if (slot != &cur() || name != folder) return;  // another one was chosen meanwhile
			items = std::move(list);
			show_list();
			say(count_text(items.size()));
		};
	});
}

// Only the folders, for the accounts that are not shown
void get_folders(const Slot &slot) {
	if (!slot.account.complete() || slot.secret.empty()) return;
	const Login login = login_of(slot);
	run([login]() -> std::function<void()> {
		mail::Imap *imap = nullptr;
		std::string error = ensure_connected(login, imap);
		std::vector<mail::Folder> found;
		if (error.empty() && !imap->list(found)) error = imap->error();
		const int id = login.account.id;
		return [error, found = std::move(found), id]() mutable {
			Slot *slot = slot_of(id);
			if (!slot) return;
			if (!error.empty()) {
				problem(slot->account.address, error);
				return;
			}
			slot->folders = std::move(found);
			show_folders();
		};
	});
}

void show_message() {
	const std::string date = [] {
		if (!current.date) return std::string();
		std::tm tm{};
		localtime_r(&current.date, &tm);
		char buf[96];
		return std::string(std::strftime(buf, sizeof buf, "%c", &tm) ? buf : "");
	}();
	std::string head = std::string(_("From:")) + " " + clean(current.from) + "\n" + _("To:") + " " + clean(current.to);
	if (!current.cc.empty()) head += "   " + std::string(_("Cc:")) + " " + clean(current.cc);
	head += std::string("\n") + _("Subject:") + " " + clean(current.subject) + "\n" + _("Date:") + " " + date;
	head_box->copy_label(literal(head).c_str());
	view_text->text(current.text.c_str());
	view->scroll(0, 0);
	attachment_choice->clear();
	for (const mail::Attachment &a : current.attachments) {
		std::string label = mail::safe_file_name(a.name) + "  (" + std::to_string((a.data.size() + 1023) / 1024) + " KB)";
		attachment_choice->add("x");
		attachment_choice->replace(attachment_choice->size() - 2, literal(label).c_str());
	}
	if (current.attachments.empty()) {
		attachment_choice->hide();
		save_attachment_button->hide();
	} else {
		attachment_choice->value(0);
		attachment_choice->show();
		save_attachment_button->show();
	}
	set_actions(true);
	win->redraw();
}

void open_message(std::size_t index) {
	const unsigned long uid = items[index].header.uid;
	if (uid == current_uid) return;
	clear_message();
	current_uid = uid;
	say(_("Getting the message..."));
	const Login login = login_of(cur());
	const std::string name = folder;
	run([login, name, uid]() -> std::function<void()> {
		mail::Imap *imap = nullptr;
		std::string error = ensure_connected(login, imap), raw;
		unsigned long exists = 0;
		if (error.empty() && !(imap->select(name, exists) && imap->message(uid, raw))) error = imap->error();
		if (error.empty()) imap->mark_seen(uid);
		mail::Message m = mail::parse_message(raw);
		const int id = login.account.id;
		return [error, m = std::move(m), uid, name, id]() mutable {
			if (id != cur().account.id || uid != current_uid || name != folder) return;
			if (!error.empty()) {
				current_uid = 0;
				problem(_("Can't get the message"), error);
				return;
			}
			current = std::move(m);
			for (Item &item : items)
				if (item.header.uid == uid) item.header.seen = true;
			show_list();
			show_message();
			say("");
		};
	});
}

// ---- signing in ----

void open_browser(const std::string &url) {
	const pid_t first = fork();
	if (first == 0) {
		if (fork() == 0) {
			// ede-launch knows the preferred browser; outside EDE, xdg-open
			execlp("ede-launch", "ede-launch", "--launch", "browser", url.c_str(), static_cast<char *>(nullptr));
			execlp("xdg-open", "xdg-open", url.c_str(), static_cast<char *>(nullptr));
			_exit(127);
		}
		_exit(0);
	}
	if (first > 0) waitpid(first, nullptr, 0);
}

// OAuth: a window that waits while the user signs in with the browser
bool sign_in(Slot &slot) {
	const Account &a = slot.account;
	mail::SignIn attempt;
	const std::string url = attempt.start(provider_of(a.auth), {a.client_id, a.client_secret}, a.address);
	if (url.empty()) {
		fl_alert("%s", _("Can't start the sign-in: write the client ID in the account settings."));
		return false;
	}
	Fl_Double_Window dialog(520, 150, _("Sign in"));
	Fl_Box text(10, 8, 500, 46);
	const std::string explain = std::string(_("Sign in to this account in the web browser:")) + "\n" + a.address;
	text.copy_label(literal(explain).c_str());
	text.align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_WRAP);
	Fl_Input address(10, 72, 500, 25, _("If it did not open, copy this address:"));
	address.align(FL_ALIGN_TOP_LEFT);
	address.readonly(1);
	address.value(url.c_str());
	Fl_Button cancel_button(410, 112, 100, 26, fl_cancel);
	cancel_button.callback([](Fl_Widget *w, void *) { w->window()->hide(); });
	dialog.end();
	dialog.set_modal();
	dialog.show();

	std::atomic<bool> cancel{false}, done{false};
	mail::Tokens tokens;
	std::string error;
	bool ok = false;
	std::thread waiter([&] {
		ok = attempt.finish(tokens, cancel, kSignInSeconds, error);
		done = true;
		Fl::awake();
	});
	open_browser(url);
	while (!done && dialog.shown()) Fl::wait(0.2);
	const bool cancelled = !done;
	cancel = true;
	waiter.join();
	dialog.hide();
	if (cancelled) return false;
	if (ok && tokens.refresh.empty()) {
		ok = false;
		error = _("the provider sent no lasting token");
	}
	if (!ok) {
		fl_alert(_("Can't sign in:\n%s"), error.c_str());
		return false;
	}
	slot.secret = tokens.refresh;
	mail::store_password(a.imap.user, keyring_server(a), slot.secret);
	return true;
}

// The secret of an account: from the keyring, else asked (a password) or a sign-in (OAuth)
bool get_secret(Slot &slot, bool try_keyring) {
	const Account &a = slot.account;
	if (!a.complete()) return false;
	if (try_keyring && mail::load_password(a.imap.user, keyring_server(a), slot.secret)) return true;
	if (a.auth != Auth::Password) return sign_in(slot);
	const std::string prompt = std::string(_("Password of")) + " " + a.address + ":";
	const char *p = fl_password("%s", "", literal(prompt).c_str());
	if (!p) return false;
	slot.secret = p;
	mail::store_password(a.imap.user, keyring_server(a), slot.secret);
	return true;
}

// ---- settings ----

const char *const kSecurity[] = {"tls", "starttls", "none"};
const char *const kAuth[] = {"password", "google", "microsoft"};

Security security_of(const std::string &s) {
	return s == "starttls" ? Security::StartTls : s == "none" ? Security::None : Security::Tls;
}

// Account 0 is the only one there was before there could be several: its keys have no number
std::string key_prefix(int id) { return id == 0 ? "mail." : "mail.account." + std::to_string(id) + "."; }

void load_settings() {
	edelib::Db db;
	if (!db.open_default()) return;
	std::vector<int> ids;
	std::istringstream list(db.get("mail.accounts", db.get("mail.address", "").empty() ? "" : "0"));
	std::string word;
	while (std::getline(list, word, ','))
		if (!word.empty() && word.size() < 6 && word.find_first_not_of("0123456789") == std::string::npos)
			ids.push_back(std::stoi(word));
	std::vector<Slot> loaded;
	for (int id : ids) {
		const std::string prefix = key_prefix(id);
		auto get = [&](const char *key, const std::string &fallback) { return db.get(prefix + key, fallback); };
		Slot slot;
		Account &a = slot.account;
		a.id = id;
		a.name = get("name", "");
		a.address = get("address", "");
		const std::string auth = get("auth", "password");
		a.auth = auth == "google" ? Auth::Google : auth == "microsoft" ? Auth::Microsoft : Auth::Password;
		a.client_id = get("client_id", "");
		a.client_secret = get("client_secret", "");
		a.save_sent = get("save_sent", "1") != "0";
		auto server = [&](mail::Server &s, const std::string &key, int port) {
			s.host = db.get(prefix + key + ".host", "");
			s.user = db.get(prefix + key + ".user", "");
			if (s.user.empty()) s.user = a.address;
			s.security = security_of(db.get(prefix + key + ".security", ""));
			const long p = db.get_long(prefix + key + ".port", port);
			s.port = p > 0 && p < 65536 ? int(p) : port;
		};
		server(a.imap, "imap", 993);
		server(a.smtp, "smtp", 465);
		if (const Slot *old = slot_of(id)) {
			slot.secret = old->secret;
			slot.folders = old->folders;
		}
		loaded.push_back(std::move(slot));
	}
	slots = std::move(loaded);
	fetch_count = std::clamp(db.get_long("mail.fetch_count", 200), 10L, 5000L);
	check_minutes = std::clamp(db.get_long("mail.check_minutes", 5), 0L, 1440L);
}

std::string account_list(const std::vector<Slot> &of) {
	std::string out;
	for (const Slot &s : of) out += (out.empty() ? "" : ",") + std::to_string(s.account.id);
	return out;
}

struct ServerFields {
	Fl_Input *host, *user;
	Fl_Int_Input *port;
	Fl_Choice *security;
};

class SettingsDialog : public Fl_Double_Window {
public:
	Fl_Input *name, *address, *client_id, *client_secret;
	Fl_Choice *auth;
	ServerFields in, out;
	Fl_Secret_Input *pass;
	Fl_Int_Input *count, *minutes;
	Fl_Check_Button *keep_sent;
	const int id;
	bool accepted = false;

	explicit SettingsDialog(const Slot &slot) : Fl_Double_Window(500, 610, _("Account settings")), id(slot.account.id) {
		const Account &account = slot.account;
		int y = 10;
		auto input = [&y](const char *label) {
			auto *i = new Fl_Input(170, y, 320, 25, label);
			y += 30;
			return i;
		};
		auto title = [&y](const char *text) {
			auto *b = new Fl_Box(10, y, 480, 22, text);
			b->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
			b->labelfont(FL_HELVETICA_BOLD);
			y += 24;
		};
		name = input(_("Your name:"));
		address = input(_("Mail address:"));
		auth = new Fl_Choice(170, y, 320, 25, _("Sign in with:"));
		auth->add(_("Password"));
		auth->add("Google (OAuth)");
		auth->add("Microsoft (OAuth)");
		y += 30;
		pass = new Fl_Secret_Input(170, y, 320, 25, _("Password:"));
		y += 30;
		client_id = input(_("OAuth client ID:"));
		client_secret = input(_("OAuth client secret:"));
		auto server = [&](ServerFields &f, const char *text) {
			title(text);
			f.host = input(_("Server:"));
			f.security = new Fl_Choice(170, y, 150, 25, _("Security:"));
			f.security->add("TLS");
			f.security->add("STARTTLS");
			f.security->add(_("None (this computer only)"));
			f.port = new Fl_Int_Input(420, y, 70, 25, _("Port:"));
			y += 30;
			f.user = input(_("User:"));
		};
		server(in, _("Incoming mail (IMAP)"));
		server(out, _("Outgoing mail (SMTP)"));
		keep_sent = new Fl_Check_Button(170, y, 320, 25, _("Keep a copy of what is sent"));
		y += 30;
		title(_("All accounts"));
		count = new Fl_Int_Input(250, y, 70, 25, _("Messages shown per folder:"));
		y += 30;
		minutes = new Fl_Int_Input(250, y, 70, 25, _("Look for mail every (minutes):"));
		auto *ok = new Fl_Return_Button(280, 575, 100, 26, fl_ok);
		auto *cancel = new Fl_Button(390, 575, 100, 26, fl_cancel);
		end();
		ok->callback([](Fl_Widget *, void *p) { static_cast<SettingsDialog *>(p)->accept(); }, this);
		cancel->callback([](Fl_Widget *, void *p) { static_cast<SettingsDialog *>(p)->hide(); }, this);

		this->name->value(account.name.c_str());
		address->value(account.address.c_str());
		auth->value(int(account.auth));
		client_id->value(account.client_id.c_str());
		client_secret->value(account.client_secret.c_str());
		if (account.auth == Auth::Password) pass->value(slot.secret.c_str());
		pass->tooltip(mail::keyring_built_in() ? _("Kept in the keyring of your session, if there is one")
		                                       : _("Kept only while the program runs"));
		auto fill = [](ServerFields &f, const mail::Server &s) {
			f.host->value(s.host.c_str());
			f.user->value(s.user.c_str());
			f.port->value(std::to_string(s.port).c_str());
			f.security->value(int(s.security));
		};
		fill(in, account.imap);
		fill(out, account.smtp);
		count->value(std::to_string(fetch_count).c_str());
		minutes->value(std::to_string(check_minutes).c_str());
		keep_sent->value(account.save_sent);
		auth_changed(false);

		// the usual port of the chosen security
		in.security->callback([](Fl_Widget *w, void *p) {
			static_cast<Fl_Int_Input *>(p)->value(static_cast<Fl_Choice *>(w)->value() == 0 ? "993" : "143");
		}, in.port);
		out.security->callback([](Fl_Widget *w, void *p) {
			const int v = static_cast<Fl_Choice *>(w)->value();
			static_cast<Fl_Int_Input *>(p)->value(v == 0 ? "465" : v == 1 ? "587" : "25");
		}, out.port);
		auth->callback([](Fl_Widget *, void *p) { static_cast<SettingsDialog *>(p)->auth_changed(true); }, this);
		// a first guess of the servers from the address
		address->when(FL_WHEN_RELEASE);
		address->callback([](Fl_Widget *, void *p) {
			auto *d = static_cast<SettingsDialog *>(p);
			const std::string a = d->address->value();
			const std::size_t at = a.find('@');
			if (at == std::string::npos) return;
			const std::string domain = a.substr(at + 1);
			if (!*d->in.host->value()) d->in.host->value(("imap." + domain).c_str());
			if (!*d->out.host->value()) d->out.host->value(("smtp." + domain).c_str());
			if (!*d->in.user->value()) d->in.user->value(a.c_str());
			if (!*d->out.user->value()) d->out.user->value(a.c_str());
		}, this);
		set_modal();
	}

	// The fields that make sense, and with OAuth the servers of the provider
	void auth_changed(bool by_user) {
		const Auth a = static_cast<Auth>(auth->value());
		auto enable = [](Fl_Widget *w, bool on) {
			if (on) w->activate();
			else w->deactivate();
		};
		enable(pass, a == Auth::Password);
		enable(client_id, a != Auth::Password);
		enable(client_secret, a != Auth::Password);
		if (!by_user || a == Auth::Password) return;
		auto fill = [](ServerFields &f, const char *host, int security, const char *port) {
			f.host->value(host);
			f.security->value(security);
			f.port->value(port);
		};
		if (a == Auth::Google) {
			fill(in, "imap.gmail.com", 0, "993");
			fill(out, "smtp.gmail.com", 0, "465");
			keep_sent->value(0);  // Gmail keeps its own copy
		} else {
			fill(in, "outlook.office365.com", 0, "993");
			fill(out, "smtp.office365.com", 1, "587");
		}
	}

	void accept() {
		if (auth->value() != int(Auth::Password) && !*client_id->value()) {
			fl_alert("%s", _("Signing in with OAuth needs a client ID."));
			return;
		}
		edelib::Db db;
		const std::string prefix = key_prefix(id);
		bool ok = db.open_default(true);
		auto set = [&](const std::string &key, const std::string &value) { ok = ok && db.set(prefix + key, value); };
		set("name", name->value());
		set("address", address->value());
		set("auth", kAuth[std::clamp(auth->value(), 0, 2)]);
		set("client_id", client_id->value());
		set("client_secret", client_secret->value());
		set("save_sent", keep_sent->value() ? "1" : "0");
		auto store = [&](const ServerFields &f, const std::string &key) {
			const int s = std::clamp(f.security->value(), 0, 2);
			set(key + ".host", f.host->value());
			set(key + ".user", f.user->value());
			set(key + ".port", f.port->value());
			set(key + ".security", kSecurity[s]);
		};
		store(in, "imap");
		store(out, "smtp");
		std::string ids = account_list(slots);
		if (!slot_of(id)) ids += (ids.empty() ? "" : ",") + std::to_string(id);
		ok = ok && db.set("mail.accounts", ids) && db.set("mail.fetch_count", count->value()) &&
		     db.set("mail.check_minutes", minutes->value());
		if (!ok) {
			fl_alert(_("Can't save the setting:\n%s"), db.error().c_str());
			return;
		}
		accepted = true;
		hide();
	}
};

void forget_shown() {
	folder = "INBOX";
	items.clear();
	message_list->clear();
	clear_message();
}

// The settings of the account with this number, new or not
void edit_account(int id) {
	Slot fresh;
	fresh.account.id = id;
	const Slot *old = slot_of(id);
	SettingsDialog d(old ? *old : fresh);
	d.show();
	while (d.shown()) Fl::wait();
	if (!d.accepted) return;
	const std::string typed = d.pass->value();
	load_settings();
	Slot *slot = slot_of(id);
	if (!slot) return;
	shown_account = static_cast<std::size_t>(slot - slots.data());
	slot->folders.clear();
	// the old connection is closed by the thread before anything else uses it
	run([id]() -> std::function<void()> {
		drop_connection(id);
		return [] {};
	});
	forget_shown();
	show_folders();
	if (slot->account.auth == Auth::Password && !typed.empty()) {
		slot->secret = typed;
		mail::store_password(slot->account.imap.user, keyring_server(slot->account), typed);
	} else {
		slot->secret.clear();
		if (!get_secret(*slot, true)) return;
	}
	refresh();
}

int new_account_id() {
	int id = 1;
	for (const Slot &s : slots) id = std::max(id, s.account.id + 1);
	return id;
}

void settings_cb(Fl_Widget *, void *) { edit_account(slots.empty() ? new_account_id() : cur().account.id); }

void add_account_cb(Fl_Widget *, void *) { edit_account(new_account_id()); }

void remove_account_cb(Fl_Widget *, void *) {
	if (slots.empty()) return;
	const Account a = cur().account;
	const std::string question = std::string(_("Remove this account from the program?")) + "\n" + a.address;
	if (fl_choice("%s", fl_cancel, _("Remove"), nullptr, literal(question).c_str()) != 1) return;
	std::vector<Slot> left = slots;
	left.erase(left.begin() + static_cast<std::ptrdiff_t>(shown_account));
	edelib::Db db;
	bool ok = db.open_default(true) && db.set("mail.accounts", account_list(left));
	for (const char *key : {"name", "address", "auth", "client_id", "client_secret", "save_sent", "imap.host", "imap.user",
	                        "imap.port", "imap.security", "smtp.host", "smtp.user", "smtp.port", "smtp.security"})
		if (ok) db.unset(key_prefix(a.id) + key);
	if (!ok) {
		fl_alert(_("Can't save the setting:\n%s"), db.error().c_str());
		return;
	}
	mail::forget_password(a.imap.user, keyring_server(a));
	run([id = a.id]() -> std::function<void()> {
		drop_connection(id);
		return [] {};
	});
	slots = std::move(left);
	shown_account = 0;
	forget_shown();
	show_folders();
	if (slots.empty()) say(_("No account yet: see Mail, Account settings."));
	else if (!cur().secret.empty() || get_secret(cur(), true)) refresh();
}

// ---- writing a message ----

std::string contacts_path() {
	const char *data = std::getenv("XDG_DATA_HOME");
	if (data && data[0] == '/') return std::string(data) + "/ede/contacts.csv";
	const char *home = std::getenv("HOME");
	return std::string(home ? home : ".") + "/.local/share/ede/contacts.csv";
}

class Compose : public Fl_Double_Window {
public:
	Fl_Input *to, *cc, *bcc, *subject;
	Fl_Menu_Button *contacts;
	Fl_Box *attached, *status;
	Fl_Button *send_button;
	std::unique_ptr<glimmer::Document> document = std::make_unique<glimmer::Document>();
	glimmer::EditorWidget *editor;
	mail::Draft draft;
	Fl_Choice *sender = nullptr;  // only with several accounts
	std::vector<int> senders;     // their numbers, as listed
	int account_id = 0;
	std::vector<mail::Contact> book;
	bool sending = false, dirty_attachments = false;

	static constexpr int kW = 620, kH = 500, kX = 80;

	explicit Compose(const mail::Draft &d) : Fl_Double_Window(kW, kH), draft(d) {
		copy_label(_("Write a message"));
		int y = 8;
		auto input = [&y](const char *label, int w) {
			auto *i = new Fl_Input(kX, y, w, 25, label);
			y += 29;
			return i;
		};
		account_id = cur().account.id;
		if (slots.size() > 1) {
			sender = new Fl_Choice(kX, y, kW - kX - 8, 25, _("From:"));
			for (const Slot &s : slots) {
				sender->add("x");
				sender->replace(int(senders.size()), literal(clean(s.account.address)).c_str());
				senders.push_back(s.account.id);
			}
			sender->value(int(shown_account));
			y += 29;
		}
		to = input(_("To:"), kW - kX - 110);
		contacts = new Fl_Menu_Button(kW - 104, to->y(), 96, 25, _("Contacts"));
		cc = input(_("Cc:"), kW - kX - 8);
		bcc = input(_("Bcc:"), kW - kX - 8);
		subject = input(_("Subject:"), kW - kX - 8);
		editor = new glimmer::EditorWidget(8, y, kW - 16, kH - y - 66, document.get());
		editor->box(FL_DOWN_BOX);
		editor->set_line_numbers(false);
		editor->highlight_current_line = false;
		editor->bracket_match = false;
		editor->textfont(FL_COURIER);
		editor->textsize(FL_NORMAL_SIZE + 1);
		editor->wrap_mode(Fl_Text_Display::WRAP_AT_BOUNDS, 0);
		auto *bottom = new Fl_Group(0, kH - 62, kW, 62);
		attached = new Fl_Box(8, kH - 60, kW - 16, 20);
		attached->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
		send_button = new Fl_Button(8, kH - 36, 110, 28, _("Send"));
		edelib::button_icon(send_button, "mail-send");
		auto *attach = new Fl_Button(124, kH - 36, 110, 28, _("Attach..."));
		edelib::button_icon(attach, "mail-attachment");
		status = new Fl_Box(242, kH - 36, kW - 250, 28);
		status->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_WRAP | FL_ALIGN_CLIP);
		bottom->resizable(status);
		bottom->end();
		end();
		resizable(editor);
		size_range(480, 340);

		to->value(d.to.c_str());
		cc->value(d.cc.c_str());
		subject->value(d.subject.c_str());
		document->buffer()->text(d.text.c_str());
		editor->insert_position(0);
		for (Fl_Input *i : {to, cc, bcc, subject}) i->clear_changed();
		document->set_modified(false);
		show_attachments();

		book = mail::load_contacts(contacts_path());
		for (std::size_t i = 0; i < book.size(); i++) {
			contacts->add("x");
			std::string label = book[i].name.empty() ? book[i].address : book[i].name + "  " + book[i].address;
			contacts->replace(int(i), literal(clean(label)).c_str());
		}
		if (book.empty()) contacts->deactivate();
		contacts->callback([](Fl_Widget *, void *p) {
			auto *c = static_cast<Compose *>(p);
			const int i = c->contacts->value();
			if (i < 0 || i >= int(c->book.size())) return;
			std::string value = c->to->value();
			if (!value.empty()) value += ", ";
			c->to->value((value + c->book[i].address).c_str());
			c->to->set_changed();
		}, this);
		send_button->callback([](Fl_Widget *, void *p) { static_cast<Compose *>(p)->send(); }, this);
		attach->callback([](Fl_Widget *, void *p) { static_cast<Compose *>(p)->attach(); }, this);
		callback([](Fl_Widget *w, void *) { static_cast<Compose *>(w)->close(); });
	}

	~Compose() override {
		editor->on_cursor_change = nullptr;
		editor->buffer(nullptr);
	}

	bool changed_by_user() const {
		return to->changed() || cc->changed() || bcc->changed() || subject->changed() || document->modified() ||
		       dirty_attachments;
	}

	void close() {
		if (sending) return;
		if (changed_by_user() && fl_choice("%s", fl_cancel, _("Discard"), nullptr, _("Discard this message?")) != 1) return;
		hide();
		Fl::delete_widget(this);
	}

	void show_attachments() {
		std::string text;
		for (const mail::Attachment &a : draft.attachments) text += (text.empty() ? std::string(_("Attached:")) + " " : ", ") + a.name;
		attached->copy_label(literal(clean(text)).c_str());
		attached->redraw();
	}

	void attach() {
		Fl_Native_File_Chooser fc;
		fc.title(_("Attach a file"));
		fc.type(Fl_Native_File_Chooser::BROWSE_FILE);
		if (fc.show() != 0) return;
		const std::filesystem::path path = fc.filename();
		std::size_t total = 0;
		for (const mail::Attachment &a : draft.attachments) total += a.data.size();
		std::error_code ec;
		const auto size = std::filesystem::is_regular_file(path, ec) ? std::filesystem::file_size(path, ec) : 0;
		if (ec || !std::filesystem::is_regular_file(path, ec)) {
			fl_alert(_("Can't read %s"), path.c_str());
			return;
		}
		if (total + size > kMaxAttachments) {
			fl_alert("%s", _("The attachments are too big (25 MB at most)."));
			return;
		}
		std::ifstream in(path, std::ios::binary);
		std::ostringstream data;
		data << in.rdbuf();
		if (!in && size > 0) {
			fl_alert(_("Can't read %s"), path.c_str());
			return;
		}
		draft.attachments.push_back({path.filename().string(), {}, data.str()});
		dirty_attachments = true;
		show_attachments();
	}

	void say_status(const std::string &text) {
		status->copy_label(literal(text).c_str());
		status->redraw();
	}

	void send() {
		if (sender && sender->value() >= 0 && sender->value() < int(senders.size())) account_id = senders[sender->value()];
		Slot *slot = slot_of(account_id);
		if (!slot) slot = &cur();
		const Account &account = slot->account;
		draft.from_name = account.name;
		draft.from_address = account.address;
		draft.to = to->value();
		draft.cc = cc->value();
		draft.bcc = bcc->value();
		draft.subject = subject->value();
		const edelib::MallocPtr<char> text(document->buffer()->text());
		draft.text = text.get();
		std::vector<std::string> recipients;
		for (const std::string *field : {&draft.to, &draft.cc, &draft.bcc})
			for (const std::string &a : mail::addresses(*field)) recipients.push_back(a);
		if (recipients.empty()) {
			say_status(_("Write at least one address."));
			return;
		}
		if (slot->secret.empty() && !get_secret(*slot, true)) return;
		sending = true;
		send_button->deactivate();
		say_status(_("Sending..."));
		const std::string raw = mail::compose_message(draft);
		const Login login = login_of(*slot);
		std::vector<mail::Contact> known;
		for (const std::string &a : recipients) known.push_back({"", a});
		Compose *self = this;  // stays until the answer: close() waits while sending
		run([login, recipients, raw, self, known]() -> std::function<void()> {
			const Account &a = login.account;
			std::string secret, warning, error = credential(login, secret);
			if (error.empty() && mail::send_message(with_auth(a.smtp, a.auth), secret, a.address, recipients, raw, error) &&
			    a.save_sent) {
				mail::Imap *imap = nullptr;
				warning = ensure_connected(login, imap);
				std::vector<mail::Folder> found;
				if (warning.empty() && !imap->list(found)) warning = imap->error();
				for (const mail::Folder &f : found)
					if (f.sent && !imap->append(f.name, raw)) warning = imap->error();
			}
			return [error, warning, self, known]() {
				self->sending = false;
				if (!error.empty()) {
					self->send_button->activate();
					self->say_status(std::string(_("Not sent")) + ": " + error);
					return;
				}
				mail::remember_contacts(contacts_path(), known);
				self->hide();
				Fl::delete_widget(self);
				if (warning.empty()) say(_("Message sent."));
				else problem(_("Message sent, but no copy was kept"), warning);
			};
		});
	}
};

Compose *compose(const mail::Draft &d) {
	if (!cur().account.complete()) {
		settings_cb(nullptr, nullptr);
		if (!cur().account.complete()) return nullptr;
	}
	auto *c = new Compose(d);
	c->show();
	c->to->take_focus();
	return c;
}

std::string prefixed(const std::string &prefix, const std::string &subject) {
	if (strncasecmp(subject.c_str(), prefix.c_str(), prefix.size()) == 0) return subject;
	return prefix + " " + subject;
}

void write_cb(Fl_Widget *, void *) { compose({}); }

void reply(bool all) {
	if (!current_uid) return;
	mail::Draft d;
	d.to = current.reply_to.empty() ? current.from : current.reply_to;
	if (all) {
		std::string others = current.to;
		if (!current.cc.empty()) others += (others.empty() ? "" : ", ") + current.cc;
		for (const std::string &a : mail::addresses(others))
			if (strcasecmp(a.c_str(), cur().account.address.c_str()) != 0) d.cc += (d.cc.empty() ? "" : ", ") + a;
	}
	d.subject = prefixed("Re:", current.subject);
	d.in_reply_to = current.message_id;
	d.references = current.references;
	d.text = "\n\n" + current.from + " " + _("wrote:") + "\n" + mail::quoted(current.text);
	if (Compose *c = compose(d)) c->editor->take_focus();
}

void reply_cb(Fl_Widget *, void *) { reply(false); }
void reply_all_cb(Fl_Widget *, void *) { reply(true); }

void forward_cb(Fl_Widget *, void *) {
	if (!current_uid) return;
	mail::Draft d;
	d.subject = prefixed("Fwd:", current.subject);
	d.text = std::string("\n\n---------- ") + _("Forwarded message") + " ----------\n" + _("From:") + " " + current.from +
	         "\n" + _("Subject:") + " " + current.subject + "\n\n" + current.text;
	d.attachments = current.attachments;
	compose(d);
}

void delete_cb(Fl_Widget *, void *) {
	if (!current_uid) return;
	std::string trash;
	for (const mail::Folder &f : cur().folders)
		if (f.trash && f.name != folder) trash = f.name;
	if (trash.empty() && fl_choice("%s", fl_cancel, _("Delete"), nullptr, _("Delete this message for good?")) != 1) return;
	const unsigned long uid = current_uid;
	const Login login = login_of(cur());
	const std::string name = folder;
	std::erase_if(items, [uid](const Item &i) { return i.header.uid == uid; });
	clear_message();
	show_list();
	run([login, name, uid, trash]() -> std::function<void()> {
		mail::Imap *imap = nullptr;
		std::string error = ensure_connected(login, imap);
		unsigned long exists = 0;
		if (error.empty() && !(imap->select(name, exists) && imap->remove(uid, trash))) error = imap->error();
		return [error] {
			if (!error.empty()) {
				problem(_("Can't delete the message"), error);
				refresh();
			}
		};
	});
}

void save_attachment_cb(Fl_Widget *, void *) {
	const int i = attachment_choice->value();
	if (i < 0 || i >= int(current.attachments.size())) return;
	const mail::Attachment a = current.attachments[i];
	Fl_Native_File_Chooser fc;
	fc.title(_("Save the attachment"));
	fc.type(Fl_Native_File_Chooser::BROWSE_SAVE_FILE);
	fc.options(Fl_Native_File_Chooser::SAVEAS_CONFIRM);
	fc.preset_file(mail::safe_file_name(a.name).c_str());
	const char *home = std::getenv("HOME");
	if (home) fc.directory(home);
	if (fc.show() != 0) return;
	std::ofstream out(fc.filename(), std::ios::binary | std::ios::trunc);
	out.write(a.data.data(), std::streamsize(a.data.size()));
	if (!out.flush()) fl_alert(_("Can't save %s"), fc.filename());
	else say(_("Saved."));
}

void refresh_cb(Fl_Widget *, void *) {
	if (!cur().account.complete()) {
		settings_cb(nullptr, nullptr);
		return;
	}
	if (cur().secret.empty() && !get_secret(cur(), true)) return;
	refresh();
}

// Asks for the password again, or signs in again with the browser
void password_cb(Fl_Widget *, void *) {
	if (slots.empty() || !get_secret(cur(), false)) return;
	run([id = cur().account.id]() -> std::function<void()> {
		drop_connection(id);
		return [] {};
	});
	refresh();
}

void quit_cb(Fl_Widget *, void *) { win->do_callback(); }

void folder_cb(Fl_Widget *, void *) {
	const int line = folder_list->value();
	if (line < 1 || line > int(folder_lines.size())) return;
	const auto [a, i] = folder_lines[static_cast<std::size_t>(line - 1)];
	std::string name = "INBOX";
	if (i >= 0) {
		const mail::Folder &f = slots[a].folders[static_cast<std::size_t>(i)];
		if (!f.selectable) return;
		name = f.name;
	}
	if (a == shown_account && name == folder && !slots[a].folders.empty()) return;
	shown_account = a;
	forget_shown();
	folder = name;
	if (cur().secret.empty() && !get_secret(cur(), true)) return;
	refresh();
}

void message_cb(Fl_Widget *, void *) {
	const int line = message_list->value();
	if (line >= 1 && line <= int(items.size())) open_message(std::size_t(line - 1));
}

void timer(void *) {
	// quietly, and never while the program is busy or asking something
	if (pending_jobs == 0 && !Fl::modal() && !cur().secret.empty()) refresh();
	Fl::repeat_timeout(double(check_minutes) * 60, timer);
}

Fl_Menu_Item menu[] = {
    {N_("&Mail"), 0, nullptr, nullptr, FL_SUBMENU},
    {N_("&Look for mail"), FL_F + 5, refresh_cb},
    {N_("&Write..."), FL_CTRL + 'n', write_cb, nullptr, FL_MENU_DIVIDER},
    {N_("&Account settings..."), 0, settings_cb},
    {N_("A&dd account..."), 0, add_account_cb},
    {N_("Re&move account..."), 0, remove_account_cb},
    {N_("Sign &in again..."), 0, password_cb, nullptr, FL_MENU_DIVIDER},
    {N_("&Quit"), FL_CTRL + 'q', quit_cb},
    {nullptr},
    {N_("M&essage"), 0, nullptr, nullptr, FL_SUBMENU},
    {N_("&Reply"), FL_CTRL + 'r', reply_cb},
    {N_("Reply to &all"), FL_CTRL + FL_SHIFT + 'r', reply_all_cb},
    {N_("&Forward"), FL_CTRL + 'l', forward_cb},
    {N_("&Delete"), FL_Delete, delete_cb},
    {nullptr},
    {nullptr}};

std::string percent_decode(const std::string &s) {
	std::string out;
	for (std::size_t i = 0; i < s.size(); i++) {
		if (s[i] == '%' && i + 2 < s.size() && std::isxdigit(static_cast<unsigned char>(s[i + 1])) &&
		    std::isxdigit(static_cast<unsigned char>(s[i + 2]))) {
			out += char(std::strtol(s.substr(i + 1, 2).c_str(), nullptr, 16));
			i += 2;
		} else
			out += s[i];
	}
	return out;
}

// mailto:address?subject=...&body=... Nothing else is taken: no hidden recipients or files.
mail::Draft from_mailto(const std::string &url) {
	mail::Draft d;
	std::string rest = url.substr(7);
	const std::size_t q = rest.find('?');
	d.to = percent_decode(rest.substr(0, q));
	std::istringstream in(q == std::string::npos ? "" : rest.substr(q + 1));
	std::string item;
	while (std::getline(in, item, '&')) {
		const std::size_t eq = item.find('=');
		if (eq == std::string::npos) continue;
		const std::string key = item.substr(0, eq), value = percent_decode(item.substr(eq + 1));
		if (strcasecmp(key.c_str(), "subject") == 0) d.subject = value;
		else if (strcasecmp(key.c_str(), "body") == 0) d.text = value;
		else if (strcasecmp(key.c_str(), "cc") == 0) d.cc = value;
	}
	std::erase(d.text, '\r');
	return d;
}

}  // namespace

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-mail");

	int first = 1;
	Fl::args(argc, argv, first);
	if (first < argc && std::strcmp(argv[first], "--help") == 0) {
		std::printf(_("Usage: ede-mail [ADDRESS or mailto: link]\n\nReads and writes mail (IMAP and SMTP).\n"));
		return 0;
	}
	mail::init_messages();
	load_settings();
	Fl::lock();
	std::thread network(worker);

	fl_open_display();
	constexpr int W = 800, H = 560, MB = 25, TB = edelib::ToolBar::HEIGHT, SB = 22, FW = 160;
	win = new edelib::Window(W, H, _("Mail"));
	auto *bar = new Fl_Menu_Bar(0, 0, W, MB);
	ede_translate_menu(menu);
	bar->menu(menu);

	auto *tools = new edelib::ToolBar(0, MB, W);
	tools->add_text(_("Get mail"), _("Look for mail (F5)"), refresh_cb, nullptr, "mail-send-receive");
	tools->add_text(_("Write"), _("Write a message (Ctrl+N)"), write_cb, nullptr, "mail-message-new");
	tools->gap();
	reply_button = tools->add_text(_("Reply"), _("Reply (Ctrl+R)"), reply_cb, nullptr, "mail-reply-sender");
	reply_all_button =
	    tools->add_text(_("Reply all"), _("Reply to all (Ctrl+Shift+R)"), reply_all_cb, nullptr, "mail-reply-all");
	forward_button = tools->add_text(_("Forward"), _("Forward (Ctrl+L)"), forward_cb, nullptr, "mail-forward");
	tools->gap();
	delete_button = tools->add_text(_("Delete"), _("Delete (Delete)"), delete_cb, nullptr, "edit-delete");
	tools->finish();

	const int Y = MB + TB, CH = H - Y - SB;
	auto *tile = new Fl_Tile(0, Y, W, CH);
	folder_list = new Fl_Hold_Browser(0, Y, FW, CH);
	folder_list->callback(folder_cb);
	auto *right = new Fl_Tile(FW, Y, W - FW, CH);
	static int widths[] = {150, 380, 0};
	message_list = new Fl_Hold_Browser(FW, Y, W - FW, CH * 2 / 5);
	message_list->column_widths(widths);
	message_list->column_char('\t');
	message_list->callback(message_cb);
	const int VY = Y + CH * 2 / 5, VH = Y + CH - VY;
	auto *reader = new Fl_Group(FW, VY, W - FW, VH);
	reader->box(FL_FLAT_BOX);
	head_box = new Fl_Box(FW + 5, VY + 2, W - FW - 10, 66);
	head_box->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_CLIP);
	view_text = new Fl_Text_Buffer;
	view = new Fl_Text_Display(FW, VY + 70, W - FW, VH - 100);
	view->buffer(view_text);
	view->wrap_mode(Fl_Text_Display::WRAP_AT_BOUNDS, 0);
	view->textfont(FL_HELVETICA);
	auto *files = new Fl_Group(FW, VY + VH - 30, W - FW, 30);
	attachment_choice = new Fl_Choice(FW + 5, VY + VH - 28, 300, 25);
	save_attachment_button = new Fl_Button(FW + 310, VY + VH - 28, 90, 25, _("Save..."));
	edelib::button_icon(save_attachment_button, "document-save");
	save_attachment_button->callback(save_attachment_cb);
	auto *files_space = new Fl_Box(FW + 405, VY + VH - 28, std::max(1, W - FW - 410), 25);
	files->resizable(files_space);
	files->end();
	reader->resizable(view);
	reader->end();
	right->end();
	tile->end();

	status_line = new Fl_Box(5, H - SB, W - 10, SB);
	status_line->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
	win->resizable(tile);
	win->size_range(640, 420);
	win->end();
	win->callback([](Fl_Widget *, void *) {
		if (Fl::event() == FL_SHORTCUT && Fl::event_key() == FL_Escape) return;
		// a message being written must not be lost without asking
		for (Fl_Window *w = Fl::first_window(); w; w = Fl::next_window(w))
			if (auto *c = dynamic_cast<Compose *>(w)) {
				c->show();
				c->close();
				if (c->shown()) return;
			}
		while (Fl_Window *w = Fl::first_window()) w->hide();
	});
	clear_message();
	win->show(1, argv);

	if (first < argc) {
		const std::string a = argv[first];
		if (cur().account.complete()) {
			mail::Draft d;
			if (strncasecmp(a.c_str(), "mailto:", 7) == 0) d = from_mailto(a);
			else d.to = a;
			compose(d);
		}
	}
	show_folders();
	if (!cur().account.complete()) say(_("No account yet: see Mail, Account settings."));
	else if (get_secret(cur(), true)) refresh();
	// the folders of the other accounts, if the keyring knows them: nothing is asked for
	for (std::size_t a = 0; a < slots.size(); a++) {
		Slot &slot = slots[a];
		if (a != shown_account && mail::load_password(slot.account.imap.user, keyring_server(slot.account), slot.secret))
			get_folders(slot);
	}
	if (check_minutes > 0) Fl::add_timeout(double(check_minutes) * 60, timer);
	const int rc = Fl::run();

	{
		std::lock_guard lock(jobs_mutex);
		stopping = true;
		jobs_ready.notify_one();
	}
	if (pending_jobs > 0) {
		// the thread may be waiting for the server: do not make the user wait with it
		std::fflush(nullptr);
		std::_Exit(rc);
	}
	network.join();
	return rc;
}
