// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// The window that adds a printer: the ones the server finds, or an address typed by hand

#include <edelib/ToolBar.h>
#include <edelib/Nls.h>
#include <config.h>

#include "ui.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Hold_Browser.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Return_Button.H>

#include <algorithm>
#include <cctype>

namespace {

using printers::Device;
using printers::Driver;

struct Dialog {
	Fl_Double_Window *window;
	Fl_Hold_Browser *found, *list;
	Fl_Button *search, *add, *cancel;
	Fl_Input *address, *name, *info, *location, *filter;
	Fl_Check_Button *driverless;
	Fl_Box *status;

	std::vector<Device> devices;
	std::vector<Driver> drivers;
	std::vector<std::size_t> shown;  // the drivers the filter leaves
	std::vector<std::string> taken;  // names of the printers there are
	std::function<void(const std::string &)> added;
	bool searching = false, loading = false;
	int generation = 0;  // an answer for a window already closed is dropped
};

Dialog d;
// Its own thread: looking for printers takes several seconds
Worker *slow;

std::string lower(std::string s) {
	for (char &c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	return s;
}

std::string free_name(const std::string &wanted) {
	std::string name = wanted;
	// CUPS does not tell capitals apart in the names of its queues
	for (int i = 2; std::any_of(d.taken.begin(), d.taken.end(), [&](const std::string &t) { return lower(t) == lower(name); }); i++)
		name = wanted + "-" + std::to_string(i);
	return name;
}

void say(const std::string &text) { d.status->copy_label(literal(text).c_str()); }

void show_drivers() {
	const std::string wanted = lower(d.filter->value());
	d.list->clear();
	d.shown.clear();
	for (std::size_t i = 0; i < d.drivers.size(); i++) {
		const std::string text = lower(d.drivers[i].description);
		bool all = true;
		// every word typed has to be there
		for (std::size_t from = 0, to; from < wanted.size() && all; from = to + 1) {
			to = std::min(wanted.find(' ', from), wanted.size());
			all = text.find(wanted.substr(from, to - from)) != std::string::npos;
		}
		if (!all) continue;
		d.shown.push_back(i);
		d.list->add(d.drivers[i].description.c_str());
	}
	if (d.shown.size() == 1) d.list->value(1);
}

void load_drivers() {
	if (d.loading || !d.drivers.empty()) return;
	d.loading = true;
	say(_("Reading the list of drivers..."));
	const int generation = d.generation;
	slow->post([generation](printers::Server &server) -> Worker::Done {
		std::vector<Driver> drivers;
		const auto status = server.drivers(drivers);
		return [generation, status, drivers = std::move(drivers)]() mutable {
			d.loading = false;
			d.drivers = std::move(drivers);
			// the list is good for a window opened again meanwhile; the words are not
			if (generation == d.generation || !d.drivers.empty()) say(status ? "" : refusal(status));
			show_drivers();
		};
	});
}

void use_driverless(bool yes) {
	d.driverless->value(yes);
	if (yes) {
		d.filter->deactivate();
		d.list->deactivate();
	} else {
		d.filter->activate();
		d.list->activate();
		load_drivers();
		show_drivers();
	}
}

void search(Fl_Widget * = nullptr, void * = nullptr) {
	if (d.searching) return;
	d.searching = true;
	d.search->deactivate();
	d.found->clear();
	d.devices.clear();
	say(_("Looking for printers..."));
	const int generation = d.generation;
	slow->post([generation](printers::Server &server) -> Worker::Done {
		std::vector<Device> devices;
		const auto status = server.devices(devices);
		return [generation, status, devices = std::move(devices)]() mutable {
			d.searching = false;
			d.search->activate();
			if (generation != d.generation) return;
			d.devices = std::move(devices);
			for (const Device &dev : d.devices) {
				const std::string text = (dev.info.empty() ? dev.model : dev.info) + "  (" + dev.uri + ")";
				d.found->add(text.c_str());
			}
			if (!status) say(refusal(status));
			else say(d.devices.empty() ? _("No printer found. Type its address.") : "");
		};
	});
}

void found_cb(Fl_Widget *, void *) {
	const int at = d.found->value() - 1;
	if (at < 0 || at >= static_cast<int>(d.devices.size())) return;
	const Device &dev = d.devices[static_cast<std::size_t>(at)];
	std::string what = dev.info.empty() ? dev.model : dev.info;
	// the server's own mark, of no use in a name
	if (what.ends_with(" (driverless)")) what.resize(what.size() - 13);
	d.address->value(dev.uri.c_str());
	d.name->value(free_name(printers::suggest_name(what)).c_str());
	d.info->value(what.c_str());
	// the driver is looked for by the model the device says it is
	d.filter->value(dev.model == "Unknown" ? "" : dev.model.c_str());
	use_driverless(printers::driverless_uri(dev.uri));
}

void close_cb(Fl_Widget *, void *) {
	d.generation++;
	d.window->hide();
}

void add_cb(Fl_Widget *, void *) {
	printers::Setup setup{d.name->value(), d.address->value(), d.info->value(), d.location->value(), "everywhere"};
	if (setup.uri.find(':') == std::string::npos) {
		say(_("Choose a printer or type its address, such as ipp://printer.local/ipp/print."));
		return;
	}
	if (!printers::valid_name(setup.name)) {
		say(_("The name cannot be empty nor have spaces, /, \\, ?, # or quotes."));
		return;
	}
	if (free_name(setup.name) != setup.name) {
		say(_("There is a printer with that name."));
		return;
	}
	if (!d.driverless->value()) {
		const int at = d.list->value() - 1;
		if (at < 0 || at >= static_cast<int>(d.shown.size())) {
			say(_("Choose a driver."));
			return;
		}
		setup.ppd = d.drivers[d.shown[static_cast<std::size_t>(at)]].ppd;
	}
	d.add->deactivate();
	say(_("Adding the printer..."));
	const int generation = d.generation;
	slow->post([generation, setup](printers::Server &server) -> Worker::Done {
		const auto status = server.add(setup);
		return [generation, status, name = setup.name] {
			d.add->activate();
			if (status && d.added) d.added(name);
			if (generation != d.generation) return;
			if (status) close_cb(nullptr, nullptr);
			else say(refusal(status));
		};
	});
}

void build() {
	d.window = new Fl_Double_Window(500, 480, _("Add a printer"));
	auto *head = new Fl_Box(10, 8, 380, 25, _("Printers found:"));
	head->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
	d.search = new Fl_Button(360, 8, 130, 25, _("Search again"));
	edelib::button_icon(d.search, "view-refresh");
	d.search->callback(search);
	d.found = new Fl_Hold_Browser(10, 38, 480, 100);
	d.found->format_char(0);
	d.found->column_char(0);
	d.found->callback(found_cb);
	d.address = new Fl_Input(110, 145, 380, 25, _("Address:"));
	d.name = new Fl_Input(110, 175, 380, 25, _("Name:"));
	d.info = new Fl_Input(110, 205, 380, 25, _("Description:"));
	d.location = new Fl_Input(110, 235, 380, 25, _("Location:"));
	d.driverless = new Fl_Check_Button(110, 265, 380, 25, _("Without a driver (IPP Everywhere)"));
	d.driverless->callback([](Fl_Widget *, void *) { use_driverless(d.driverless->value()); });
	d.filter = new Fl_Input(110, 295, 380, 25, _("Driver:"));
	d.filter->when(FL_WHEN_CHANGED);
	d.filter->callback([](Fl_Widget *, void *) { show_drivers(); });
	d.filter->tooltip(_("Type words of the model to shorten the list"));
	d.list = new Fl_Hold_Browser(110, 323, 380, 90);
	d.list->format_char(0);
	d.list->column_char(0);
	d.status = new Fl_Box(10, 418, 480, 22);
	d.status->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
	d.cancel = new Fl_Button(280, 445, 100, 25, _("Cancel"));
	d.cancel->callback(close_cb);
	d.add = new Fl_Return_Button(390, 445, 100, 25, _("Add"));
	edelib::button_icon(d.add, "list-add");
	d.add->callback(add_cb);
	d.window->callback(close_cb);
	d.window->end();
	d.window->set_modal();
}

}  // namespace

void open_add_dialog(const std::vector<std::string> &names, std::function<void(const std::string &)> added) {
	if (!d.window) {
		Fl_Group::current(nullptr);
		build();
		slow = new Worker;
	}
	d.taken = names;
	d.added = std::move(added);
	for (Fl_Input *input : {d.address, d.name, d.info, d.location, d.filter}) input->value("");
	use_driverless(true);
	d.window->show();
	// an earlier search still running answers for the window that was closed: ask again after it
	d.searching = false;
	search();
}
