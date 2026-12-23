// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// ede-printers: the printers of CUPS and their jobs

#include <edelib/ToolBar.h>
#include <edelib/Nls.h>
#include <config.h>

#include "ui.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Hold_Browser.H>
#include <FL/Fl_Tabs.H>

#include <edelib/Ede.h>
#include <edelib/MessageBox.h>
#include <edelib/SingleInstance.h>
#include <edelib/Window.h>
#include <edelib/WindowUtils.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>

using printers::Job;
using printers::Printer;
using printers::Status;

std::string literal(const std::string &text) {
	std::string out;
	for (char c : text) {
		out += c;
		if (c == '@') out += '@';
	}
	return out;
}

std::string refusal(const Status &status) {
	if (status.error.empty()) return _("No printing server (CUPS).");
	return std::string(_("The printing server refused:")) + " " + status.error;
}

void add_entry(Fl_Choice *choice, const std::string &text) {
	// added with a plain name first: '/', '&' and '_' mean something to add()
	const int at = choice->add(std::to_string(choice->size()).c_str(), 0, nullptr);
	std::string shown;
	for (char c : literal(text)) {
		shown += c;
		if (c == '&') shown += '&';
	}
	choice->replace(at, shown.c_str());
}

namespace {

constexpr int WIN_W = 680, WIN_H = 420, LIST_W = 200, LINE = 25, GAP = 5, TAB_H = 25, STATUS_H = 24;
constexpr double REFRESH = 3.0;

Worker *worker;
edelib::Window *win;
Fl_Hold_Browser *list, *job_list;
Fl_Box *title, *details, *status_line, *nothing;
Fl_Button *add_button, *default_button, *pause_button, *accept_button, *test_button, *options_button,
    *remove_button, *cancel_button, *hold_button, *release_button;
Fl_Check_Button *finished;
Fl_Group *printer_tab, *job_tab;

std::vector<Printer> all;
std::vector<Job> jobs;
std::string standard, chosen;
bool refreshing = false, again = false, connected = false;
int columns[] = {55, 95, 95, 70, 0};

void refresh(void * = nullptr);

const Printer *current() {
	for (const Printer &p : all)
		if (p.name == chosen) return &p;
	return nullptr;
}

const Job *current_job() {
	const int line = job_list->value();
	// the first line holds the headings
	if (line < 2 || line - 2 >= static_cast<int>(jobs.size())) return nullptr;
	return &jobs[static_cast<std::size_t>(line - 2)];
}

std::string state_of(const Printer &p) {
	std::string text = p.state == IPP_PSTATE_STOPPED	  ? _("Paused")
			   : p.state == IPP_PSTATE_PROCESSING ? _("Printing")
							      : _("Ready");
	if (!p.accepting) text += std::string(", ") + _("not accepting jobs");
	return text;
}

std::string reason_of(std::string reason) {
	for (const char *suffix : {"-report", "-warning", "-error"})
		if (reason.ends_with(suffix)) {
			reason.resize(reason.size() - std::strlen(suffix));
			break;
		}
	if (reason == "media-empty" || reason == "media-needed") return _("Out of paper");
	if (reason == "media-low") return _("Little paper left");
	if (reason == "media-jam") return _("Paper jam");
	if (reason == "toner-low" || reason == "marker-supply-low") return _("Little ink or toner left");
	if (reason == "toner-empty" || reason == "marker-supply-empty") return _("No ink or toner");
	if (reason == "cover-open" || reason == "door-open") return _("A cover is open");
	if (reason == "offline" || reason == "shutdown") return _("The printer is off or cannot be reached");
	if (reason == "connecting-to-device") return _("Connecting to the printer");
	if (reason == "cups-missing-filter") return _("The driver is not complete");
	// said by the state, or the server's own business
	if (reason == "paused" || reason.starts_with("cups-")) return "";
	return reason;
}

const char *job_state(int state) {
	switch (state) {
	case IPP_JSTATE_PENDING: return _("Waiting");
	case IPP_JSTATE_HELD: return _("Held");
	case IPP_JSTATE_PROCESSING: return _("Printing");
	case IPP_JSTATE_STOPPED: return _("Stopped");
	case IPP_JSTATE_CANCELED: return _("Cancelled");
	case IPP_JSTATE_ABORTED: return _("Failed");
	case IPP_JSTATE_COMPLETED: return _("Printed");
	default: return "";
	}
}

void enable(Fl_Widget *w, bool yes) {
	if (yes) w->activate();
	else w->deactivate();
}

void show_buttons() {
	const Printer *p = current();
	for (Fl_Button *b : {default_button, pause_button, accept_button, test_button, options_button, remove_button})
		enable(b, p != nullptr);
	if (p) {
		enable(default_button, p->name != standard);
		pause_button->label(p->state == IPP_PSTATE_STOPPED ? _("Resume") : _("Pause"));
		accept_button->label(p->accepting ? _("Reject jobs") : _("Accept jobs"));
	}
	const Job *j = current_job();
	const bool live = j && j->state < IPP_JSTATE_CANCELED;
	enable(cancel_button, live);
	enable(hold_button, live && j->state == IPP_JSTATE_PENDING);
	enable(release_button, live && j->state == IPP_JSTATE_HELD);
}

void show_printer() {
	const Printer *p = current();
	std::string text;
	if (p) {
		const auto line = [&](const char *what, const std::string &value) {
			if (!value.empty()) text += std::string(what) + " " + value + "\n";
		};
		line(_("State:"), state_of(*p));
		for (const std::string &r : p->reasons) line(_("Notice:"), reason_of(r));
		line(_("Message:"), p->message);
		line(_("Location:"), p->location);
		line(_("Model:"), p->model);
		line(_("Address:"), p->device);
		line(_("Jobs waiting:"), std::to_string(p->jobs));
		for (const auto &l : p->levels)
			line((l.name + ":").c_str(), l.percent < 0 ? _("unknown") : std::to_string(l.percent) + " %");
		std::string head = p->info.empty() ? p->name : p->info;
		if (p->name == standard) head += std::string(" (") + _("default") + ")";
		title->copy_label(literal(head).c_str());
	} else {
		title->copy_label("");
	}
	details->copy_label(literal(text).c_str());
	if (connected && all.empty()) nothing->show();
	else nothing->hide();
	printer_tab->redraw();
}

void show_list() {
	const int top = list->vposition();
	list->clear();
	int selected = 0;
	for (const Printer &p : all) {
		std::string text = p.name;
		if (p.name == standard) text += std::string(" (") + _("default") + ")";
		list->add(text.c_str());
		if (p.name == chosen) selected = list->size();
	}
	if (!selected && !all.empty()) {
		selected = 1;
		for (std::size_t i = 0; i < all.size(); i++)
			if (all[i].name == standard) selected = static_cast<int>(i) + 1;
	}
	chosen = selected ? all[static_cast<std::size_t>(selected - 1)].name : "";
	list->value(selected);
	list->vposition(top);
}

void show_jobs(const std::vector<Job> &now) {
	const Job *before = current_job();
	const int id = before ? before->id : 0, top = job_list->vposition();
	jobs = now;
	job_list->clear();
	job_list->add((std::string(_("Job")) + '\t' + _("Owner") + '\t' + _("State") + '\t' + _("Size") + '\t' + _("Title")).c_str());
	for (const Job &j : jobs) {
		std::string name = j.name;
		std::replace(name.begin(), name.end(), '\t', ' ');
		job_list->add((std::to_string(j.id) + '\t' + j.user + '\t' + job_state(j.state) + '\t' +
			       std::to_string(j.kbytes) + " KB\t" + name)
				  .c_str());
		if (j.id == id) job_list->value(job_list->size());
	}
	job_list->vposition(top);
}

// Reads the printers and the jobs of the chosen one. One reading at a time.
void refresh(void *) {
	Fl::remove_timeout(refresh);
	if (refreshing) {
		again = true;
		return;
	}
	refreshing = true;
	const std::string of = chosen;
	const bool done_too = finished->value();
	worker->post([of, done_too](printers::Server &server) -> Worker::Done {
		std::vector<Printer> found;
		std::string def;
		const Status status = server.list(found, def);
		// with nothing chosen yet, the jobs of the one that will be
		std::string wanted = of;
		if (std::none_of(found.begin(), found.end(), [&](const Printer &p) { return p.name == wanted; })) {
			wanted = found.empty() ? "" : found.front().name;
			for (const Printer &p : found)
				if (p.name == def) wanted = def;
		}
		std::vector<Job> queue;
		if (status && !wanted.empty()) server.jobs(wanted, done_too, queue);
		return [status, found = std::move(found), def, queue = std::move(queue), wanted]() mutable {
			refreshing = false;
			const bool was = connected;
			connected = static_cast<bool>(status);
			all = std::move(found);
			standard = def;
			show_list();
			show_jobs(wanted == chosen ? queue : std::vector<Job>{});
			show_printer();
			show_buttons();
			enable(add_button, connected);
			if (!connected) status_line->copy_label(_("No printing server (CUPS). Waiting for it..."));
			else if (!was) status_line->copy_label("");
			if (again) {
				again = false;
				refresh();
			} else {
				Fl::add_timeout(REFRESH, refresh);
			}
		};
	});
}

// An order of the user: a refusal goes to the status line, and the real state is read again
void command(std::function<Status(printers::Server &)> order, const std::string &said = {}) {
	status_line->copy_label(_("Working..."));
	worker->post([order = std::move(order), said](printers::Server &server) -> Worker::Done {
		const Status status = order(server);
		return [status, said] {
			status_line->copy_label(literal(status ? said : refusal(status)).c_str());
			refresh();
		};
	});
}

void list_cb(Fl_Widget *, void *) {
	const int line = list->value();
	if (line < 1 || line > static_cast<int>(all.size())) {
		// a click below the last one keeps the choice
		show_list();
		return;
	}
	chosen = all[static_cast<std::size_t>(line - 1)].name;
	status_line->copy_label("");
	show_jobs({});
	show_printer();
	show_buttons();
	refresh();
}

void default_cb(Fl_Widget *, void *) {
	command([name = chosen](printers::Server &s) { return s.set_default(name); });
}

void pause_cb(Fl_Widget *, void *) {
	const Printer *p = current();
	if (!p) return;
	command([name = chosen, paused = p->state != IPP_PSTATE_STOPPED](printers::Server &s) { return s.pause(name, paused); });
}

void accept_cb(Fl_Widget *, void *) {
	const Printer *p = current();
	if (!p) return;
	command([name = chosen, yes = !p->accepting](printers::Server &s) { return s.accept(name, yes); });
}

void test_cb(Fl_Widget *, void *) {
	command([name = chosen, what = std::string(_("Test page"))](printers::Server &s) { return s.test_page(name, what); },
		_("Test page sent."));
}

void remove_cb(Fl_Widget *, void *) {
	const std::string name = chosen;
	if (!current() || !edelib::ask(_("Remove the printer \"%s\" and its waiting jobs?"), name.c_str())) return;
	command([name](printers::Server &s) { return s.remove(name); });
}

void options_cb(Fl_Widget *, void *) {
	const std::string name = chosen;
	worker->post([name](printers::Server &server) -> Worker::Done {
		std::vector<printers::Option> options;
		const Status status = server.options(name, options);
		return [name, status, options = std::move(options)] {
			if (!status) status_line->copy_label(literal(refusal(status)).c_str());
			else if (options.empty()) status_line->copy_label(_("This printer has no options to choose."));
			else
				open_options_dialog(name, options, [name](std::vector<printers::Option> changed) {
					command([name, changed](printers::Server &s) { return s.set_options(name, changed); });
				});
		};
	});
}

void add_cb(Fl_Widget *, void *) {
	std::vector<std::string> names;
	for (const Printer &p : all) names.push_back(p.name);
	open_add_dialog(names, [](const std::string &name) {
		chosen = name;
		status_line->copy_label(_("Printer added."));
		refresh();
	});
}

void cancel_job_cb(Fl_Widget *, void *) {
	if (const Job *j = current_job()) command([id = j->id](printers::Server &s) { return s.cancel(id); });
}

void hold_cb(Fl_Widget *, void *) {
	if (const Job *j = current_job()) command([id = j->id](printers::Server &s) { return s.hold(id, true); });
}

void release_cb(Fl_Widget *, void *) {
	if (const Job *j = current_job()) command([id = j->id](printers::Server &s) { return s.hold(id, false); });
}

Fl_Button *button(int x, int y, int w, const char *label, Fl_Callback *cb) {
	auto *b = new Fl_Button(x, y, w, LINE, label);
	b->callback(cb);
	return b;
}

void build() {
	win = new edelib::Window(WIN_W, WIN_H, _("Printers"));
	win->begin();
	const int bottom = WIN_H - STATUS_H;
	list = new Fl_Hold_Browser(GAP, GAP, LIST_W, bottom - LINE - 2 * GAP);
	list->format_char(0);
	list->column_char(0);
	list->callback(list_cb);
	add_button = button(GAP, bottom - LINE, LIST_W, _("Add a printer..."), add_cb);
	edelib::button_icon(add_button, "list-add");
	add_button->deactivate();

	const int x = LIST_W + 2 * GAP, w = WIN_W - x - GAP;
	auto *tabs = new Fl_Tabs(x, GAP, w, bottom - GAP);
	const int top = GAP + TAB_H, h = bottom - top;
	const int third = (w - 4 * GAP) / 3;

	printer_tab = new Fl_Group(x, top, w, h, _("Printer"));
	title = new Fl_Box(x + GAP, top + GAP, w - 2 * GAP, LINE);
	title->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
	title->labelfont(FL_HELVETICA_BOLD);
	const int buttons_y = bottom - 2 * (LINE + GAP);
	details = new Fl_Box(x + GAP, top + LINE + 2 * GAP, w - 2 * GAP, buttons_y - top - LINE - 3 * GAP);
	details->align(FL_ALIGN_INSIDE | FL_ALIGN_TOP_LEFT | FL_ALIGN_WRAP | FL_ALIGN_CLIP);
	nothing = new Fl_Box(x + GAP, top + 3 * LINE, w - 2 * GAP, 2 * LINE, _("There are no printers."));
	nothing->hide();
	default_button = button(x + GAP, buttons_y, third, _("Make default"), default_cb);
	pause_button = button(x + 2 * GAP + third, buttons_y, third, _("Pause"), pause_cb);
	edelib::button_icon(pause_button, "media-playback-pause");
	accept_button = button(x + 3 * GAP + 2 * third, buttons_y, third, _("Reject jobs"), accept_cb);
	const int second = buttons_y + LINE + GAP;
	test_button = button(x + GAP, second, third, _("Test page"), test_cb);
	edelib::button_icon(test_button, "document-print");
	options_button = button(x + 2 * GAP + third, second, third, _("Options..."), options_cb);
	edelib::button_icon(options_button, "document-properties");
	remove_button = button(x + 3 * GAP + 2 * third, second, third, _("Remove..."), remove_cb);
	edelib::button_icon(remove_button, "list-remove");
	printer_tab->resizable(details);
	printer_tab->end();

	job_tab = new Fl_Group(x, top, w, h, _("Jobs"));
	job_list = new Fl_Hold_Browser(x + GAP, top + GAP, w - 2 * GAP, buttons_y - top - GAP);
	job_list->format_char(0);
	job_list->column_char('\t');
	job_list->column_widths(columns);
	job_list->callback([](Fl_Widget *, void *) {
		// the headings are not a job
		if (job_list->value() == 1) job_list->value(0);
		show_buttons();
	});
	finished = new Fl_Check_Button(x + GAP, buttons_y + GAP, w - 2 * GAP, LINE, _("Show finished jobs"));
	finished->callback([](Fl_Widget *, void *) { refresh(); });
	cancel_button = button(x + GAP, second, third, _("Cancel job"), cancel_job_cb);
	edelib::button_icon(cancel_button, "process-stop");
	hold_button = button(x + 2 * GAP + third, second, third, _("Hold"), hold_cb);
	release_button = button(x + 3 * GAP + 2 * third, second, third, _("Release"), release_cb);
	job_tab->resizable(job_list);
	job_tab->end();
	tabs->end();
	tabs->resizable(printer_tab);

	status_line = new Fl_Box(GAP, bottom, WIN_W - 2 * GAP, STATUS_H);
	status_line->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
	win->resizable(tabs);
	win->size_range(560, 340);
	win->end();
}

}  // namespace

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-printers");

	int first = 1;
	Fl::args(argc, argv, first);
	if (first < argc) {
		std::printf(_("Usage: ede-printers\n\nThe printers and their jobs.\n"));
		return std::strcmp(argv[first], "--help") == 0 ? 0 : 1;
	}
	if (!edelib::single_instance("ede-printers", argc, argv)) return 0;

	Fl::lock();  // the threads wake the loop with Fl::awake()
	build();
	worker = new Worker;
	show_jobs({});
	show_buttons();
	edelib::window_center_on_screen(win);
	win->show(argc, argv);
	Fl::add_timeout(0.0, refresh);
	const int result = Fl::run();
	// a thread may be waiting for the server: leave without tearing down what it uses
	std::fflush(nullptr);
	std::_Exit(result);
}
