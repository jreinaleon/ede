// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// What a printer does when a program says nothing: paper, both sides, colour and quality

#include <edelib/ToolBar.h>
#include <edelib/Nls.h>
#include <config.h>

#include "ui.h"

#include <FL/Fl.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Return_Button.H>

#include <memory>

namespace {

struct Dialog {
	std::unique_ptr<Fl_Double_Window> window;
	std::vector<printers::Option> options;
	std::vector<Fl_Choice *> choices;
	std::function<void(std::vector<printers::Option>)> save;
};

Dialog d;

const char *title_of(const std::string &name) {
	if (name == "media") return _("Paper:");
	if (name == "sides") return _("Sides:");
	if (name == "print-color-mode") return _("Colour:");
	return _("Quality:");
}

std::string value_of(const std::string &option, const std::string &value) {
	if (option == "media") return printers::media_label(value);
	if (value == "one-sided") return _("One side");
	if (value == "two-sided-long-edge") return _("Both sides, long edge");
	if (value == "two-sided-short-edge") return _("Both sides, short edge");
	if (value == "color") return _("Colour");
	if (value == "monochrome") return _("Black and white");
	if (value == "auto") return _("Automatic");
	if (value == "auto-monochrome") return _("Automatic (black and white)");
	if (value == "bi-level") return _("Black and white, no greys");
	if (option == "print-quality") {
		if (value == "3") return _("Draft");
		if (value == "4") return _("Normal");
		if (value == "5") return _("Best");
	}
	return value;
}

void ok_cb(Fl_Widget *, void *) {
	std::vector<printers::Option> changed;
	for (std::size_t i = 0; i < d.choices.size(); i++) {
		const int at = d.choices[i]->value();
		printers::Option &o = d.options[i];
		if (at >= 0 && at < static_cast<int>(o.values.size()) && o.values[static_cast<std::size_t>(at)] != o.current)
			changed.push_back({o.name, o.values[static_cast<std::size_t>(at)], {}});
	}
	d.window->hide();
	d.save(std::move(changed));
}

}  // namespace

void open_options_dialog(const std::string &printer, std::vector<printers::Option> options,
			 std::function<void(std::vector<printers::Option>)> save) {
	if (d.window && d.window->shown()) return;
	d.options = std::move(options);
	d.save = std::move(save);
	d.choices.clear();
	const int rows = static_cast<int>(d.options.size());
	Fl_Group::current(nullptr);
	d.window = std::make_unique<Fl_Double_Window>(420, rows * 30 + 55);
	d.window->copy_label((std::string(_("Options")) + ": " + printer).c_str());
	int y = 10;
	for (const printers::Option &o : d.options) {
		auto *choice = new Fl_Choice(110, y, 300, 25, title_of(o.name));
		for (std::size_t i = 0; i < o.values.size(); i++) {
			add_entry(choice, value_of(o.name, o.values[i]));
			if (o.values[i] == o.current) choice->value(static_cast<int>(i));
		}
		d.choices.push_back(choice);
		y += 30;
	}
	auto *cancel = new Fl_Button(200, y + 10, 100, 25, _("Cancel"));
	cancel->callback([](Fl_Widget *, void *) { d.window->hide(); });
	auto *ok = new Fl_Return_Button(310, y + 10, 100, 25, _("Save"));
	edelib::button_icon(ok, "document-save");
	ok->callback(ok_cb);
	d.window->end();
	d.window->set_modal();
	d.window->show();
}
