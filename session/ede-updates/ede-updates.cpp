// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// ede-updates: install the updates and add or remove software, through PackageKit

#include <edelib/Nls.h>
#include <config.h>

#include "PackageKit.h"
#include "watch.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Browser.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Hold_Browser.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Progress.H>
#include <FL/Fl_Return_Button.H>
#include <FL/Fl_Tabs.H>

#include <edelib/Debug.h>
#include <edelib/Ede.h>
#include <edelib/MessageBox.h>
#include <edelib/SdbusFltk.h>
#include <edelib/SingleInstance.h>
#include <edelib/Window.h>
#include <edelib/WindowUtils.h>

#include <algorithm>
#include <clocale>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace {

constexpr int WIN_W = 640, WIN_H = 440, LINE = 25, GAP = 5, TAB_H = 25, BUTTON_W = 150, BAR_H = 20;
/* more lines than this make a list nobody reads and FLTK slow to fill */
constexpr std::size_t MAX_RESULTS = 500;

std::unique_ptr<sdbus::IConnection> bus;
std::unique_ptr<edelib::SdbusFltk> loop;
std::unique_ptr<pk::Client> client;

edelib::Window *win;
Fl_Tabs *tabs;
Fl_Group *updates_tab, *software_tab;
Fl_Check_Browser *update_list;
Fl_Hold_Browser *results;
Fl_Input *query;
Fl_Box *update_count, *update_summary, *result_summary, *status_line;
Fl_Button *check_button, *update_button, *all_button, *search_button, *install_button, *remove_button, *cancel_button;
Fl_Progress *bar;

std::vector<pk::Package> available, found;
std::string searched;
/* a change is running: no new one, and the lists are read again when it ends */
bool working = false, stale = false;

/* FLTK reads '@' in a label as the start of a symbol */
std::string literal(const std::string &text) {
	std::string out;
	for(char c : text) {
		if(c == '\t' || c == '\n') c = ' ';
		out += c;
		if(c == '@') out += '@';
	}
	return out;
}

std::string number(const char *fmt, int n) {
	char buf[256];
	snprintf(buf, sizeof(buf), fmt, n);
	return buf;
}

void say(const std::string &text) {
	status_line->copy_label(literal(text).c_str());
}

const char *status_text(std::uint32_t status) {
	switch(status) {
	case pk::WAIT:
	case pk::WAITING_FOR_LOCK: return _("Waiting for another program...");
	case pk::WAITING_FOR_AUTH: return _("Waiting for the password...");
	case pk::REFRESH_CACHE: return _("Reading the package lists...");
	case pk::DEP_RESOLVE: return _("Working out what is needed...");
	case pk::DOWNLOAD: return _("Downloading");
	case pk::INSTALL: return _("Installing");
	case pk::UPDATE: return _("Updating");
	case pk::REMOVE: return _("Removing");
	case pk::CLEANUP: return _("Cleaning up");
	case pk::COMMIT: return _("Applying the changes");
	default: return _("Working...");
	}
}

std::string refusal(const pk::Result &r) {
	switch(r.outcome) {
	case pk::Outcome::Cancelled: return _("Cancelled.");
	case pk::Outcome::Untrusted: return _("Some packages are not signed: nothing was installed.");
	case pk::Outcome::Unavailable: return _("PackageKit is not available. Install the package packagekit.");
	default: break;
	}
	if(r.error.empty()) return _("The package manager failed.");
	return std::string(_("The package manager failed:")) + " " + r.error;
}

void enable(Fl_Widget *w, bool yes) {
	if(yes) w->activate();
	else w->deactivate();
}

const pk::Package *chosen_result() {
	const int line = results->value();
	if(line < 1 || line > static_cast<int>(found.size())) return nullptr;
	return &found[static_cast<std::size_t>(line - 1)];
}

void show_buttons() {
	const bool idle = !working && !client->busy();
	enable(check_button, idle);
	enable(all_button, !available.empty());
	enable(update_button, idle && update_list->nchecked() > 0);
	enable(search_button, idle);
	const pk::Package *p = chosen_result();
	enable(install_button, idle && p && p->info != pk::INSTALLED);
	enable(remove_button, idle && p && p->info == pk::INSTALLED);
	enable(cancel_button, client->busy());

	const int line = update_list->value();
	update_summary->copy_label(line >= 1 && line <= static_cast<int>(available.size())
	                           ? literal(available[static_cast<std::size_t>(line - 1)].summary).c_str() : "");
	result_summary->copy_label(p ? literal(p->summary).c_str() : "");
	win->redraw();
}

void show_progress(int percent, std::uint32_t status, const std::string &package) {
	bar->show();
	bar->value(percent < 0 ? 0 : static_cast<float>(percent));
	std::string text = status_text(status);
	if(!package.empty() && (status == pk::DOWNLOAD || status == pk::INSTALL || status == pk::UPDATE ||
	                        status == pk::REMOVE || status == pk::CLEANUP))
		text += " " + package;
	say(text);
}

/* the callbacks of a request run inside a D-Bus handler: what follows runs from the loop */
void later(std::function<void()> what) {
	auto *p = new std::function<void()>(std::move(what));
	Fl::add_timeout(0.0, [](void *d) {
		std::unique_ptr<std::function<void()>> f(static_cast<std::function<void()> *>(d));
		(*f)();
	}, p);
}

pk::Client::Done then(std::function<void(const pk::Result &)> what) {
	return [what = std::move(what)](const pk::Result &r) {
		later([what, r] {
			bar->hide();
			what(r);
			show_buttons();
		});
	};
}

void started() {
	loop->process();
	show_buttons();
}

void show_updates() {
	update_list->clear();
	for(const pk::Package &p : available) {
		std::string text = p.name() + "  " + p.version();
		if(p.info == pk::SECURITY) text += std::string("  (") + _("security") + ")";
		if(p.info == pk::BLOCKED) text += std::string("  (") + _("held back") + ")";
		update_list->add(text.c_str(), p.info != pk::BLOCKED);
	}
	update_count->copy_label(available.empty()
	                         ? _("The software is up to date.")
	                         : number(_("Updates available: %d"), static_cast<int>(available.size())).c_str());
}

void read_updates(const std::string &said = {}) {
	if(!client->updates(then([said](const pk::Result &r) {
		available = r ? r.packages : std::vector<pk::Package>();
		std::sort(available.begin(), available.end(), [](const pk::Package &a, const pk::Package &b) {
			if((a.info == pk::SECURITY) != (b.info == pk::SECURITY)) return a.info == pk::SECURITY;
			if(a.name() != b.name()) return a.name() < b.name();
			return a.id < b.id;
		});
		show_updates();
		if(!r) {
			update_count->copy_label("");
			say(refusal(r));
		} else {
			say(said);
		}
	}), show_progress))
		return;
	started();
}

void show_results() {
	results->clear();
	for(const pk::Package &p : found) {
		std::string text = p.name() + "  " + p.version();
		if(p.info == pk::INSTALLED) text += std::string("  (") + _("installed") + ")";
		results->add(text.c_str());
	}
}

void search(const std::string &said = {}) {
	if(searched.empty() || !client->search(searched, then([said](const pk::Result &r) {
		found = r ? r.packages : std::vector<pk::Package>();
		std::sort(found.begin(), found.end(), [](const pk::Package &a, const pk::Package &b) {
			if(a.name() != b.name()) return a.name() < b.name();
			return a.id < b.id;
		});
		const bool many = found.size() > MAX_RESULTS;
		if(many) found.resize(MAX_RESULTS);
		show_results();
		if(!r) say(refusal(r));
		else if(found.empty()) say(_("No packages found."));
		else if(many) say(_("Too many packages: only the first ones are shown."));
		else say(said);
	}), show_progress))
		return;
	started();
}

/* a list of what a change would do; true if the user accepts */
bool confirm(const std::vector<std::string> &lines) {
	Fl_Double_Window dialog(460, 320, _("Confirm the changes"));
	Fl_Box head(GAP, GAP, 450, LINE, _("These changes will be made:"));
	head.align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
	Fl_Hold_Browser list(GAP, LINE + 2 * GAP, 450, 320 - 2 * LINE - 4 * GAP);
	list.format_char(0);
	list.column_char(0);
	for(const std::string &l : lines) list.add(l.c_str());
	Fl_Button no(460 - 2 * (100 + GAP), 320 - LINE - GAP, 100, LINE, _("Cancel"));
	Fl_Button yes(460 - 100 - GAP, 320 - LINE - GAP, 100, LINE, _("Continue"));
	bool accepted = false;
	no.callback([](Fl_Widget *w, void *) { w->window()->hide(); });
	yes.callback([](Fl_Widget *w, void *d) {
		*static_cast<bool *>(d) = true;
		w->window()->hide();
	}, &accepted);
	dialog.resizable(list);
	dialog.end();
	dialog.set_modal();
	dialog.show();
	while(dialog.shown()) Fl::wait();
	return accepted;
}

enum class Change { Install, Update, Remove };

bool request(Change change, const std::vector<std::string> &ids, std::uint64_t flags, pk::Client::Done done) {
	switch(change) {
	case Change::Install: return client->install(ids, flags, std::move(done), show_progress);
	case Change::Update: return client->update(ids, flags, std::move(done), show_progress);
	default: return client->remove(ids, flags, std::move(done), show_progress);
	}
}

/* the change is over, well or not: read again what is installed */
void end_change(const std::string &said) {
	working = false;
	stale = false;
	say(said);
	show_buttons();
	read_updates(said);
}

void apply(Change change, const std::vector<std::string> &ids) {
	const std::uint64_t flags = change == Change::Remove ? 0 : pk::ONLY_TRUSTED;
	request(change, ids, flags, then([change](const pk::Result &r) {
		std::string said = r ? std::string(_("Done.")) : refusal(r);
		if(r.restart_system) said += std::string(" ") + _("Restart the computer to finish.");
		else if(r.restart_session) said += std::string(" ") + _("Log out and in again to finish.");

		/* a search again shows what is installed now; then the updates */
		if(change != Change::Update && !searched.empty()) {
			working = false;
			search(said);
			stale = true;
			return;
		}
		end_change(said);
	}));
	started();
}

/* finds out what the change drags along, asks if it is more than what was chosen, does it */
void change(Change kind, const std::vector<std::string> &ids) {
	if(ids.empty() || working || client->busy()) return;
	working = true;
	const std::uint64_t flags = pk::SIMULATE | (kind == Change::Remove ? 0 : pk::ONLY_TRUSTED);
	request(kind, ids, flags, then([kind, ids](const pk::Result &r) {
		if(!r) {
			working = false;
			say(refusal(r));
			return;
		}
		std::vector<std::string> lines;
		bool surprise = kind == Change::Remove;
		for(const pk::Package &p : r.packages) {
			const char *what;
			if(p.info == pk::REMOVING || p.info == pk::OBSOLETING) what = _("Remove");
			else if(p.info == pk::INSTALLING) what = _("Install");
			else if(p.info == pk::UPDATING) what = _("Update");
			else if(p.info == pk::DOWNGRADING) what = _("Go back to an older version");
			else if(p.info == pk::REINSTALLING) what = _("Reinstall");
			else continue;
			if(std::find(ids.begin(), ids.end(), p.id) == ids.end()) surprise = true;
			lines.push_back(std::string(what) + ": " + p.name() + " " + p.version());
		}
		std::sort(lines.begin(), lines.end());
		/* a removal is always asked about, even if the simulation says nothing */
		if(kind == Change::Remove && lines.empty())
			for(const std::string &id : ids)
				lines.push_back(std::string(_("Remove")) + ": " + pk::Package{0, id, {}}.name());
		/* nothing is running while the question is open */
		cancel_button->deactivate();
		say("");
		if(surprise && !confirm(lines)) {
			working = false;
			say(_("Cancelled."));
			return;
		}
		apply(kind, ids);
	}));
	started();
}

void check_cb(Fl_Widget *, void *) {
	if(!client->refresh(true, then([](const pk::Result &r) {
		if(!r) say(refusal(r));
		else read_updates();
	}), show_progress))
		return;
	started();
}

void update_cb(Fl_Widget *, void *) {
	std::vector<std::string> ids;
	for(std::size_t i = 0; i < available.size(); i++)
		if(update_list->checked(static_cast<int>(i) + 1)) ids.push_back(available[i].id);
	change(Change::Update, ids);
}

void all_cb(Fl_Widget *, void *) {
	const bool check = update_list->nchecked() == 0;
	for(std::size_t i = 0; i < available.size(); i++)
		update_list->checked(static_cast<int>(i) + 1, check && available[i].info != pk::BLOCKED);
	show_buttons();
}

void search_cb(Fl_Widget *, void *) {
	if(working || client->busy()) return;
	searched = query->value();
	/* PackageKit refuses a single character or finds everything */
	if(searched.size() < 2) {
		say(_("Type at least two characters."));
		searched.clear();
		return;
	}
	found.clear();
	show_results();
	search();
}

void install_cb(Fl_Widget *, void *) {
	if(const pk::Package *p = chosen_result()) change(Change::Install, {p->id});
}

void remove_cb(Fl_Widget *, void *) {
	if(const pk::Package *p = chosen_result()) change(Change::Remove, {p->id});
}

void cancel_cb(Fl_Widget *, void *) {
	client->cancel();
	loop->process();
}

/* closing in the middle of a change does not stop it (PackageKit goes on), but say so */
void close_cb(Fl_Widget *, void *) {
	if(working && !edelib::ask(_("The changes go on if the window is closed. Close it?"))) return;
	win->hide();
}

Fl_Button *button(int x, int y, const char *label, Fl_Callback *cb) {
	auto *b = new Fl_Button(x, y, BUTTON_W, LINE, label);
	b->callback(cb);
	return b;
}

void build() {
	win = new edelib::Window(WIN_W, WIN_H, _("Software updates"));
	win->begin();
	const int status_y = WIN_H - LINE - GAP, tabs_h = status_y - 2 * GAP;
	const int top = GAP + TAB_H, x = 2 * GAP, w = WIN_W - 4 * GAP;
	const int buttons_y = GAP + tabs_h - LINE - GAP, summary_y = buttons_y - LINE - GAP;
	tabs = new Fl_Tabs(GAP, GAP, WIN_W - 2 * GAP, tabs_h);

	updates_tab = new Fl_Group(GAP, top, WIN_W - 2 * GAP, tabs_h - TAB_H, _("Updates"));
	update_count = new Fl_Box(x, top + GAP, w, LINE);
	update_count->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
	update_count->labelfont(FL_HELVETICA_BOLD);
	update_list = new Fl_Check_Browser(x, top + LINE + 2 * GAP, w, summary_y - top - LINE - 3 * GAP);
	update_list->callback([](Fl_Widget *, void *) { show_buttons(); });
	update_list->when(FL_WHEN_CHANGED);
	update_summary = new Fl_Box(x, summary_y, w, LINE);
	update_summary->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
	check_button = button(x, buttons_y, _("Check now"), check_cb);
	all_button = button(x + BUTTON_W + GAP, buttons_y, _("Select all or none"), all_cb);
	update_button = button(x + w - BUTTON_W, buttons_y, _("Update"), update_cb);
	updates_tab->resizable(update_list);
	updates_tab->end();

	software_tab = new Fl_Group(GAP, top, WIN_W - 2 * GAP, tabs_h - TAB_H, _("Software"));
	query = new Fl_Input(x, top + GAP, w - BUTTON_W - GAP, LINE);
	query->tooltip(_("Name of a package"));
	query->maximum_size(100);
	query->when(FL_WHEN_ENTER_KEY | FL_WHEN_NOT_CHANGED);
	query->callback(search_cb);
	search_button = button(x + w - BUTTON_W, top + GAP, _("Search"), search_cb);
	results = new Fl_Hold_Browser(x, top + LINE + 2 * GAP, w, summary_y - top - LINE - 3 * GAP);
	results->format_char(0);
	results->column_char(0);
	results->callback([](Fl_Widget *, void *) { show_buttons(); });
	result_summary = new Fl_Box(x, summary_y, w, LINE);
	result_summary->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
	install_button = button(x + w - 2 * BUTTON_W - GAP, buttons_y, _("Install"), install_cb);
	remove_button = button(x + w - BUTTON_W, buttons_y, _("Remove..."), remove_cb);
	software_tab->resizable(results);
	software_tab->end();

	tabs->end();
	tabs->resizable(updates_tab);

	auto *bottom = new Fl_Group(GAP, status_y, WIN_W - 2 * GAP, LINE);
	status_line = new Fl_Box(GAP, status_y, WIN_W - 4 * GAP - 2 * 100, LINE);
	status_line->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
	bar = new Fl_Progress(WIN_W - 2 * GAP - 2 * 100, status_y + (LINE - BAR_H) / 2, 100, BAR_H);
	bar->minimum(0);
	bar->maximum(100);
	bar->selection_color(FL_SELECTION_COLOR);
	bar->hide();
	cancel_button = new Fl_Button(WIN_W - GAP - 100, status_y, 100, LINE, _("Cancel"));
	cancel_button->callback(cancel_cb);
	bottom->resizable(status_line);
	bottom->end();

	win->resizable(tabs);
	win->size_range(520, 320);
	win->callback(close_cb);
	win->end();
}

}  // namespace

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-updates");

	if(argc == 2 && std::strcmp(argv[1], "--watch") == 0)
		return run_watch();

	int first = 1;
	Fl::args(argc, argv, first);
	if(first < argc) {
		std::printf("%s\n", _("Usage: ede-updates [--watch]"));
		std::printf("%s\n", _("Installs updates and adds or removes software. With --watch it stays in the"));
		std::printf("%s\n", _("background and tells you when there are updates."));
		return std::strcmp(argv[first], "--help") == 0 ? 0 : 1;
	}
	if(!edelib::single_instance("ede-updates", argc, argv)) return 0;

	try {
		bus = sdbus::createSystemBusConnection();
		const char *locale = setlocale(LC_MESSAGES, nullptr);
		client = std::make_unique<pk::Client>(*bus, locale ? locale : "", false);
	} catch(const sdbus::Error &e) {
		E_WARNING(_("No system bus: %s\n"), e.getMessage().c_str());
		edelib::alert(_("No system bus: %s\n"), e.getMessage().c_str());
		return 1;
	}

	build();
	loop = std::make_unique<edelib::SdbusFltk>(*bus);
	client->on_updates_changed([] {
		/* another program changed the system: read the list again once idle */
		later([] {
			if(!working && !client->busy()) read_updates();
		});
	});
	edelib::window_center_on_screen(win);
	win->show(argc, argv);
	show_buttons();
	Fl::add_timeout(0.0, [](void *) { read_updates(); });
	/* after a change followed by a search, the updates are still to be read */
	Fl::add_check([](void *) {
		if(stale && !client->busy()) {
			stale = false;
			const std::string said = status_line->label() ? status_line->label() : "";
			read_updates(said);
		}
	});

	const int result = Fl::run();
	client.reset();
	loop.reset();
	return result;
}
