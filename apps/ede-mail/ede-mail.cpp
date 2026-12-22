// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// ede-mail: folders, list of messages and the message; a window to write one. One account.
// Everything that uses the network runs in a second thread, so the window never stops.

#include <edelib/Nls.h>
#include <config.h>

#include "account.h"
#include "contacts.h"
#include "imap.h"
#include "message.h"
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
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace {

using mail::Account;
using mail::Security;

constexpr std::size_t kMaxAttachments = 25u * 1024 * 1024;  // of one message, a safeguard

Account account;
std::string password;
long fetch_count = 200, check_minutes = 5;
bool save_sent = true;

// ---- the network thread ----

// A job runs in the thread and returns what has to be done in the window afterwards
using Job = std::function<std::function<void()>()>;

mail::Imap imap;  // used by the thread only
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

// In the thread: a usable connection. Empty string: ready.
std::string ensure_connected(const mail::Server &server, const std::string &pass) {
	if (imap.connected() && imap.alive()) return {};
	return imap.connect(server, pass) ? std::string() : imap.error();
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

std::vector<mail::Folder> folders;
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
	folder_list->clear();
	int chosen = 0;
	for (std::size_t i = 0; i < folders.size(); i++) {
		const bool inbox = folders[i].name == "INBOX";
		// the usual folders by their names in the user's language
		std::string name = folders[i].display;
		if (inbox) name = _("Inbox");
		else if (folders[i].sent && name == "Sent") name = _("Sent");
		else if (folders[i].trash && name == "Trash") name = _("Trash");
		folder_list->add(clean(name).c_str());
		if (folders[i].name == folder) chosen = int(i) + 1;
	}
	folder_list->value(chosen);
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

// Folders and the list of the chosen one
void refresh() {
	if (!account.complete()) return;
	say(_("Looking for mail..."));
	const mail::Server server = account.imap;
	const std::string pass = password, name = folder;
	const long count = fetch_count;
	run([server, pass, name, count]() -> std::function<void()> {
		std::string error = ensure_connected(server, pass);
		std::vector<mail::Folder> found;
		std::vector<Item> list;
		unsigned long exists = 0;
		std::vector<mail::Header> headers;
		if (error.empty() && !(imap.list(found) && imap.select(name, exists) &&
		                       imap.headers(exists, static_cast<unsigned long>(count), headers)))
			error = imap.error();
		for (auto it = headers.rbegin(); it != headers.rend(); ++it) {
			const mail::Message m = mail::parse_message(it->fields);
			Item item;
			item.from = clean(short_name(m.from));
			item.subject = clean(m.subject);
			item.date = date_text(m.date);
			item.header = std::move(*it);
			list.push_back(std::move(item));
		}
		return [error, found = std::move(found), list = std::move(list), name]() mutable {
			if (!error.empty()) {
				problem(_("Can't get the mail"), error);
				return;
			}
			folders = std::move(found);
			show_folders();
			if (name != folder) return;  // another one was chosen meanwhile
			items = std::move(list);
			show_list();
			say(count_text(items.size()));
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
		attachment_choice->replace(attachment_choice->size() - 2, label.c_str());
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
	const mail::Server server = account.imap;
	const std::string pass = password, name = folder;
	run([server, pass, name, uid]() -> std::function<void()> {
		std::string error = ensure_connected(server, pass), raw;
		unsigned long exists = 0;
		if (error.empty() && !(imap.select(name, exists) && imap.message(uid, raw))) error = imap.error();
		if (error.empty()) imap.mark_seen(uid);
		mail::Message m = mail::parse_message(raw);
		return [error, m = std::move(m), uid, name]() mutable {
			if (uid != current_uid || name != folder) return;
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

// ---- the password ----

std::string keyring_user() { return account.imap.user; }

bool ask_password(bool try_keyring) {
	if (!account.complete()) return false;
	if (try_keyring && mail::load_password(keyring_user(), account.imap.host, password)) return true;
	const std::string prompt = std::string(_("Password of")) + " " + account.address + ":";
	const char *p = fl_password("%s", "", literal(prompt).c_str());
	if (!p) return false;
	password = p;
	mail::store_password(keyring_user(), account.imap.host, password);
	return true;
}

// ---- settings ----

const char *const kSecurity[] = {"tls", "starttls", "none"};

Security security_of(const std::string &s) {
	return s == "starttls" ? Security::StartTls : s == "none" ? Security::None : Security::Tls;
}

void load_settings() {
	edelib::Db db;
	if (!db.open_default()) return;
	account.name = db.get("mail.name", "");
	account.address = db.get("mail.address", "");
	auto server = [&db](mail::Server &s, const std::string &key, int port) {
		s.host = db.get(key + ".host", "");
		s.user = db.get(key + ".user", "");
		if (s.user.empty()) s.user = account.address;
		s.security = security_of(db.get(key + ".security", ""));
		const long p = db.get_long(key + ".port", port);
		s.port = p > 0 && p < 65536 ? int(p) : port;
	};
	server(account.imap, "mail.imap", 993);
	server(account.smtp, "mail.smtp", 465);
	fetch_count = std::clamp(db.get_long("mail.fetch_count", 200), 10L, 5000L);
	check_minutes = std::clamp(db.get_long("mail.check_minutes", 5), 0L, 1440L);
	save_sent = db.get("mail.save_sent", "1") != "0";
}

struct ServerFields {
	Fl_Input *host, *user;
	Fl_Int_Input *port;
	Fl_Choice *security;
};

class SettingsDialog : public Fl_Double_Window {
public:
	Fl_Input *name, *address;
	ServerFields in, out;
	Fl_Secret_Input *pass;
	Fl_Int_Input *count, *minutes;
	Fl_Check_Button *keep_sent;
	bool accepted = false;

	SettingsDialog() : Fl_Double_Window(500, 520, _("Account settings")) {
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
		pass = new Fl_Secret_Input(170, y, 320, 25, _("Password:"));
		y += 30;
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
		count = new Fl_Int_Input(250, y, 70, 25, _("Messages shown per folder:"));
		y += 30;
		minutes = new Fl_Int_Input(250, y, 70, 25, _("Look for mail every (minutes):"));
		y += 30;
		keep_sent = new Fl_Check_Button(170, y, 320, 25, _("Keep a copy of what is sent"));
		auto *ok = new Fl_Return_Button(280, 485, 100, 26, fl_ok);
		auto *cancel = new Fl_Button(390, 485, 100, 26, fl_cancel);
		end();
		ok->callback([](Fl_Widget *, void *p) { static_cast<SettingsDialog *>(p)->accept(); }, this);
		cancel->callback([](Fl_Widget *, void *p) { static_cast<SettingsDialog *>(p)->hide(); }, this);

		this->name->value(account.name.c_str());
		address->value(account.address.c_str());
		pass->value(password.c_str());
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
		keep_sent->value(save_sent);

		// the usual port of the chosen security
		in.security->callback([](Fl_Widget *w, void *p) {
			static_cast<Fl_Int_Input *>(p)->value(static_cast<Fl_Choice *>(w)->value() == 0 ? "993" : "143");
		}, in.port);
		out.security->callback([](Fl_Widget *w, void *p) {
			const int v = static_cast<Fl_Choice *>(w)->value();
			static_cast<Fl_Int_Input *>(p)->value(v == 0 ? "465" : v == 1 ? "587" : "25");
		}, out.port);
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

	void accept() {
		edelib::Db db;
		bool ok = db.open_default(true) && db.set("mail.name", name->value()) && db.set("mail.address", address->value());
		auto store = [&](const ServerFields &f, const std::string &key) {
			const int s = std::clamp(f.security->value(), 0, 2);
			ok = ok && db.set(key + ".host", f.host->value()) && db.set(key + ".user", f.user->value()) &&
			     db.set(key + ".port", f.port->value()) && db.set(key + ".security", kSecurity[s]);
		};
		store(in, "mail.imap");
		store(out, "mail.smtp");
		ok = ok && db.set("mail.fetch_count", count->value()) && db.set("mail.check_minutes", minutes->value()) &&
		     db.set("mail.save_sent", keep_sent->value() ? "1" : "0");
		if (!ok) {
			fl_alert(_("Can't save the setting:\n%s"), db.error().c_str());
			return;
		}
		accepted = true;
		hide();
	}
};

void settings_cb(Fl_Widget *, void *) {
	SettingsDialog d;
	d.show();
	while (d.shown()) Fl::wait();
	if (!d.accepted) return;
	password = d.pass->value();
	load_settings();
	// the old connection is closed by the thread before anything else uses it
	run([]() -> std::function<void()> {
		imap.close();
		return [] {};
	});
	folder = "INBOX";
	folders.clear();
	items.clear();
	folder_list->clear();
	message_list->clear();
	clear_message();
	if (!password.empty()) mail::store_password(keyring_user(), account.imap.host, password);
	else if (!ask_password(true)) return;
	refresh();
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
		auto *attach = new Fl_Button(124, kH - 36, 110, 28, _("Attach..."));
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
			contacts->replace(int(i), clean(label).c_str());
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
		draft.from_name = account.name;
		draft.from_address = account.address;
		draft.to = to->value();
		draft.cc = cc->value();
		draft.bcc = bcc->value();
		draft.subject = subject->value();
		char *text = document->buffer()->text();
		draft.text = text;
		std::free(text);
		std::vector<std::string> recipients;
		for (const std::string *field : {&draft.to, &draft.cc, &draft.bcc})
			for (const std::string &a : mail::addresses(*field)) recipients.push_back(a);
		if (recipients.empty()) {
			say_status(_("Write at least one address."));
			return;
		}
		if (password.empty() && !ask_password(true)) return;
		sending = true;
		send_button->deactivate();
		say_status(_("Sending..."));
		const std::string raw = mail::compose_message(draft), from = account.address, pass = password;
		const mail::Server smtp = account.smtp, imap_server = account.imap;
		std::string sent;
		if (save_sent)
			for (const mail::Folder &f : folders)
				if (f.sent) sent = f.name;
		std::vector<mail::Contact> known;
		for (const std::string &a : recipients) known.push_back({"", a});
		Compose *self = this;  // stays until the answer: close() waits while sending
		run([smtp, imap_server, pass, from, recipients, raw, sent, self, known]() -> std::function<void()> {
			std::string error, warning;
			if (mail::send_message(smtp, pass, from, recipients, raw, error) && !sent.empty()) {
				warning = ensure_connected(imap_server, pass);
				if (warning.empty() && !imap.append(sent, raw)) warning = imap.error();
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
	if (!account.complete()) {
		settings_cb(nullptr, nullptr);
		if (!account.complete()) return nullptr;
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
			if (strcasecmp(a.c_str(), account.address.c_str()) != 0) d.cc += (d.cc.empty() ? "" : ", ") + a;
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
	for (const mail::Folder &f : folders)
		if (f.trash && f.name != folder) trash = f.name;
	if (trash.empty() && fl_choice("%s", fl_cancel, _("Delete"), nullptr, _("Delete this message for good?")) != 1) return;
	const unsigned long uid = current_uid;
	const mail::Server server = account.imap;
	const std::string pass = password, name = folder;
	std::erase_if(items, [uid](const Item &i) { return i.header.uid == uid; });
	clear_message();
	show_list();
	run([server, pass, name, uid, trash]() -> std::function<void()> {
		std::string error = ensure_connected(server, pass);
		unsigned long exists = 0;
		if (error.empty() && !(imap.select(name, exists) && imap.remove(uid, trash))) error = imap.error();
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
	if (!account.complete()) {
		settings_cb(nullptr, nullptr);
		return;
	}
	if (password.empty() && !ask_password(true)) return;
	refresh();
}

void password_cb(Fl_Widget *, void *) {
	if (!ask_password(false)) return;
	run([]() -> std::function<void()> {
		imap.close();
		return [] {};
	});
	refresh();
}

void quit_cb(Fl_Widget *, void *) { win->do_callback(); }

void folder_cb(Fl_Widget *, void *) {
	const int line = folder_list->value();
	if (line < 1 || line > int(folders.size()) || !folders[line - 1].selectable || folders[line - 1].name == folder) return;
	folder = folders[line - 1].name;
	items.clear();
	message_list->clear();
	clear_message();
	refresh();
}

void message_cb(Fl_Widget *, void *) {
	const int line = message_list->value();
	if (line >= 1 && line <= int(items.size())) open_message(std::size_t(line - 1));
}

void timer(void *) {
	// quietly, and never while the program is busy or asking something
	if (pending_jobs == 0 && !Fl::modal() && !password.empty()) refresh();
	Fl::repeat_timeout(double(check_minutes) * 60, timer);
}

Fl_Menu_Item menu[] = {
    {N_("&Mail"), 0, nullptr, nullptr, FL_SUBMENU},
    {N_("&Look for mail"), FL_F + 5, refresh_cb},
    {N_("&Write..."), FL_CTRL + 'n', write_cb, nullptr, FL_MENU_DIVIDER},
    {N_("&Account settings..."), 0, settings_cb},
    {N_("&Password..."), 0, password_cb, nullptr, FL_MENU_DIVIDER},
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
	constexpr int W = 800, H = 560, MB = 25, TB = 34, SB = 22, FW = 160;
	win = new Fl_Double_Window(W, H, _("Mail"));
	auto *bar = new Fl_Menu_Bar(0, 0, W, MB);
	ede_translate_menu(menu);
	bar->menu(menu);

	auto *tools = new Fl_Group(0, MB, W, TB);
	int x = 5;
	auto tool = [&x](const char *label, int w, Fl_Callback *cb) {
		auto *b = new Fl_Button(x, MB + 4, w, 26, label);
		b->callback(cb);
		b->visible_focus(0);
		x += w + 5;
		return b;
	};
	tool(_("Get mail"), 110, refresh_cb);
	tool(_("Write"), 90, write_cb);
	reply_button = tool(_("Reply"), 90, reply_cb);
	reply_all_button = tool(_("Reply all"), 130, reply_all_cb);
	forward_button = tool(_("Forward"), 90, forward_cb);
	delete_button = tool(_("Delete"), 90, delete_cb);
	auto *tools_space = new Fl_Box(x, MB + 4, std::max(1, W - x), 26);
	tools->resizable(tools_space);
	tools->end();

	const int Y = MB + TB, CH = H - Y - SB;
	auto *tile = new Fl_Tile(0, Y, W, CH);
	folder_list = new Fl_Hold_Browser(0, Y, FW, CH);
	folder_list->format_char(0);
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
		if (account.complete()) {
			mail::Draft d;
			if (strncasecmp(a.c_str(), "mailto:", 7) == 0) d = from_mailto(a);
			else d.to = a;
			compose(d);
		}
	}
	if (!account.complete()) say(_("No account yet: see Mail, Account settings."));
	else if (ask_password(true)) refresh();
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
