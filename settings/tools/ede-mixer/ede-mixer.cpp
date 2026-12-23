// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// ede-mixer: the audio mixer. Outputs, inputs and the volume of each application, through pactl
// (PulseAudio, or PipeWire with pipewire-pulse). It follows the changes made elsewhere.

#include <edelib/Nls.h>
#include <config.h>

#include "pactl.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Light_Button.H>
#include <FL/Fl_Scroll.H>
#include <FL/Fl_Slider.H>
#include <FL/Fl_Tabs.H>

#include <edelib/Ede.h>
#include <edelib/SingleInstance.h>
#include <edelib/Window.h>
#include <edelib/WindowUtils.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace {

using mixer::Item;
using mixer::Kind;

constexpr int WIN_W = 460, WIN_H = 420, TAB_H = 25, STATUS_H = 24, LINE = 25, GAP = 5, SCROLLBAR = 16;

struct Page;

// The widgets of one device or stream
struct Row {
	Page *page = nullptr;
	Item item;
	std::vector<long> shape;  // the balance: the last volumes that were not all zero
	Fl_Group *group = nullptr;
	Fl_Check_Button *standard = nullptr;
	Fl_Light_Button *mute = nullptr;
	Fl_Slider *volume = nullptr;
	Fl_Box *level = nullptr;
	Fl_Choice *choice = nullptr;  // the port of a device or the device of a stream
	std::vector<std::string> values;
};

struct Page {
	Kind kind;
	const char *list;    // pactl list <list>
	const char *object;  // the word in set-<object>-volume
	const char *empty;
	Fl_Scroll *scroll = nullptr;
	Fl_Box *nothing = nullptr;
	std::vector<std::unique_ptr<Row>> rows;
	std::string layout;  // what the widgets were built from
};

Page pages[4] = {
    {Kind::Output, "sinks", "sink", N_("No output device found")},
    {Kind::Input, "sources", "source", N_("No input device found")},
    {Kind::Playback, "sink-inputs", "sink-input", N_("No program is playing sound")},
    {Kind::Recording, "source-outputs", "source-output", N_("No program is recording")},
};

mixer::Monitor monitor;
edelib::Window *win;
Fl_Box *status_line;
std::string default_output, default_input;

void reload(void *);
void later(double seconds) {
	Fl::remove_timeout(reload);
	Fl::add_timeout(seconds, reload);
}

// FLTK reads '@' in a label as the start of a symbol
std::string literal(const std::string &text) {
	std::string out;
	for (char c : text) {
		out += c;
		if (c == '@') out += '@';
	}
	return out;
}

bool is_device(Kind k) { return k == Kind::Output || k == Kind::Input; }

std::string title_of(const Item &item, Kind kind) {
	if (is_device(kind)) return item.description.empty() ? item.name : item.description;
	std::string title = item.application.empty() ? _("Unknown program") : item.application;
	if (!item.media.empty() && item.media != item.application) title += ": " + item.media;
	return title;
}

// A command of the user; a failure goes to the status line and the real state is read again
void command(const std::vector<std::string> &words) {
	if (!mixer::pactl(words)) status_line->copy_label(_("The sound server refused the change."));
	else status_line->label("");
	later(0.1);
}

void show_level(Row &row) {
	char text[16];
	std::snprintf(text, sizeof text, "%d %%", mixer::percent(row.item.volumes));
	row.level->copy_label(row.item.volumes.empty() ? "" : text);
}

void volume_cb(Fl_Widget *, void *p) {
	Row &row = *static_cast<Row *>(p);
	const std::vector<long> wanted = mixer::scaled(row.shape, static_cast<int>(row.volume->value()));
	std::vector<std::string> words{std::string("set-") + row.page->object + "-volume", std::to_string(row.item.index)};
	for (long v : wanted) words.push_back(std::to_string(v));
	row.item.volumes = wanted;
	show_level(row);
	command(words);
}

void mute_cb(Fl_Widget *, void *p) {
	Row &row = *static_cast<Row *>(p);
	command({std::string("set-") + row.page->object + "-mute", std::to_string(row.item.index), row.mute->value() ? "1" : "0"});
}

void default_cb(Fl_Widget *, void *p) {
	Row &row = *static_cast<Row *>(p);
	row.standard->value(1);  // there is always one: it cannot be unticked
	command({std::string("set-default-") + row.page->object, row.item.name});
}

void choice_cb(Fl_Widget *, void *p) {
	Row &row = *static_cast<Row *>(p);
	const int chosen = row.choice->value();
	if (chosen < 0 || chosen >= static_cast<int>(row.values.size())) return;
	const std::string index = std::to_string(row.item.index);
	switch (row.page->kind) {
	case Kind::Output: command({"set-sink-port", index, row.values[chosen]}); break;
	case Kind::Input: command({"set-source-port", index, row.values[chosen]}); break;
	case Kind::Playback: command({"move-sink-input", index, row.values[chosen]}); break;
	case Kind::Recording: command({"move-source-output", index, row.values[chosen]}); break;
	}
}

// (text, value) of what a row can choose among; the choice only shows with two or more
using Options = std::vector<std::pair<std::string, std::string>>;

Options options_of(const Item &item, Kind kind, const std::vector<Item> &devices) {
	Options out;
	if (is_device(kind)) {
		for (const auto &port : item.ports)
			out.emplace_back(port.available ? port.description : port.description + " " + _("(unplugged)"), port.name);
	} else {
		for (const auto &d : devices)
			if (!d.monitor || d.index == item.device)
				out.emplace_back(d.description.empty() ? d.name : d.description, std::to_string(d.index));
	}
	return out;
}

void build_row(Row &row, int x, int y, int w, const Options &options) {
	const Kind kind = row.page->kind;
	const bool device = is_device(kind), with_choice = options.size() > 1;
	const int h = (with_choice ? 3 : 2) * (LINE + GAP) + GAP;

	row.group = new Fl_Group(x, y, w, h);
	row.group->box(FL_THIN_UP_BOX);

	const std::string title = literal(title_of(row.item, kind));
	const int standard_w = device ? 130 : 0;
	auto *name = new Fl_Box(x + 8, y + GAP, w - 16 - standard_w, LINE);
	name->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
	name->labelfont(FL_HELVETICA_BOLD);
	name->copy_label(title.c_str());
	name->copy_tooltip(title_of(row.item, kind).c_str());
	if (device) {
		row.standard = new Fl_Check_Button(x + w - standard_w - 8, y + GAP, standard_w, LINE, _("Default"));
		row.standard->callback(default_cb, &row);
		row.standard->copy_tooltip(kind == Kind::Output ? _("Play new sounds here") : _("Record from here"));
	}

	const int vy = y + GAP + LINE + GAP;
	row.mute = new Fl_Light_Button(x + 8, vy, 100, LINE, _("Mute"));
	row.mute->callback(mute_cb, &row);
	row.volume = new Fl_Slider(x + 116, vy + 4, w - 116 - 64, LINE - 8);
	row.volume->type(FL_HOR_NICE_SLIDER);
	row.volume->range(0, 100);
	row.volume->step(1);
	row.volume->callback(volume_cb, &row);
	row.volume->copy_tooltip((std::string(_("Volume")) + ": " + title_of(row.item, kind)).c_str());
	row.level = new Fl_Box(x + w - 60, vy, 52, LINE);
	row.level->align(FL_ALIGN_INSIDE | FL_ALIGN_RIGHT);

	if (with_choice) {
		const char *label = device ? _("Port:") : kind == Kind::Playback ? _("Output:") : _("Input:");
		row.choice = new Fl_Choice(x + 116, vy + LINE + GAP, w - 116 - 8, LINE, label);
		for (const auto &[text, value] : options) {
			// added with a plain name first: '/', '&' and '_' mean something to add()
			const int at = row.choice->add(std::to_string(row.values.size()).c_str(), 0, nullptr);
			std::string shown;
			for (char c : literal(text)) {
				shown += c;
				if (c == '&') shown += '&';
			}
			row.choice->replace(at, shown.c_str());
			row.values.push_back(value);
		}
		row.choice->callback(choice_cb, &row);
	}

	// only the slider and the title take the extra width
	auto *stretch = new Fl_Box(x + 130, y, 10, h);
	row.group->resizable(stretch);
	row.group->end();
}

// Puts the current values in the widgets, without moving a slider that is being dragged
void update_row(Row &row, const Item &item) {
	row.item = item;
	if (mixer::percent(item.volumes) > 0 || row.shape.size() != item.volumes.size()) row.shape = item.volumes;
	row.mute->value(item.muted);
	if (row.standard)
		row.standard->value(item.name == (row.page->kind == Kind::Output ? default_output : default_input));
	if (item.volumes.empty()) row.volume->deactivate();
	else row.volume->activate();
	if (Fl::pushed() != row.volume) row.volume->value(std::min(mixer::percent(item.volumes), 100));
	show_level(row);
	if (row.choice) {
		const std::string now = is_device(row.page->kind) ? item.active_port : std::to_string(item.device);
		const auto found = std::find(row.values.begin(), row.values.end(), now);
		row.choice->value(found == row.values.end() ? -1 : static_cast<int>(found - row.values.begin()));
	}
	row.group->redraw();
}

void show_items(Page &page, const std::vector<Item> &items, const std::vector<Item> &devices) {
	std::vector<Options> options;
	std::string layout;
	for (const Item &item : items) {
		options.push_back(options_of(item, page.kind, devices));
		layout += std::to_string(item.index) + '\x1f' + title_of(item, page.kind);
		for (const auto &[text, value] : options.back()) layout += '\x1f' + text + '\x1f' + value;
		layout += '\n';
	}

	if (layout != page.layout) {
		// a menu or a drag may be using the widgets: try again when it is over
		if (Fl::pushed() || Fl::grab()) {
			later(0.3);
			return;
		}
		Fl_Scroll *s = page.scroll;
		const int top = s->yposition();
		s->scroll_to(0, 0);
		for (auto &row : page.rows) Fl::delete_widget(row->group);
		for (auto &row : page.rows) s->remove(row->group);
		page.rows.clear();
		int y = s->y() + GAP;
		const int w = s->w() - SCROLLBAR - 2 * GAP;
		s->begin();
		for (std::size_t i = 0; i < items.size(); i++) {
			auto row = std::make_unique<Row>();
			row->page = &page;
			row->item = items[i];
			build_row(*row, s->x() + GAP, y, w, options[i]);
			y += row->group->h() + GAP;
			page.rows.push_back(std::move(row));
		}
		s->end();
		s->scroll_to(0, items.empty() ? 0 : top);
		page.layout = layout;
		s->redraw();
	}
	if (items.empty()) page.nothing->show();
	else page.nothing->hide();
	for (std::size_t i = 0; i < page.rows.size() && i < items.size(); i++) update_row(*page.rows[i], items[i]);
}

void show_problem(const char *text) {
	for (Page &page : pages) {
		show_items(page, {}, {});
		page.nothing->hide();
	}
	status_line->copy_label(text);
}

void monitor_cb(FL_SOCKET, void *) {
	bool changed = false;
	if (!monitor.read(changed)) {
		Fl::remove_fd(monitor.fd());
		monitor.stop();
		later(0.1);
		return;
	}
	// changes come in bursts: one reading for all of them
	if (changed && !Fl::has_timeout(reload)) Fl::add_timeout(0.1, reload);
}

// Reads the whole state of the server. Without one, it says so and tries again.
void reload(void *) {
	Fl::remove_timeout(reload);
	if (monitor.fd() < 0 && monitor.start()) Fl::add_fd(monitor.fd(), FL_READ, monitor_cb);

	std::vector<Item> items[4];
	for (int i = 0; i < 4; i++) {
		const auto text = mixer::pactl({"list", pages[i].list});
		if (!text) {
			if (mixer::installed()) show_problem(_("No sound server. Waiting for it..."));
			else show_problem(_("pactl is not installed (package pulseaudio-utils)."));
			later(3);
			return;
		}
		items[i] = mixer::parse_list(*text, pages[i].kind);
	}
	const auto first_line = [](const std::optional<std::string> &s) {
		return s ? s->substr(0, s->find('\n')) : std::string();
	};
	default_output = first_line(mixer::pactl({"get-default-sink"}));
	default_input = first_line(mixer::pactl({"get-default-source"}));

	// "No sound server" goes away; the message of a refused change stays
	if (std::strcmp(status_line->label() ? status_line->label() : "", _("The sound server refused the change.")) != 0)
		status_line->label("");

	std::vector<Item> inputs;
	for (const Item &item : items[1])
		if (!item.monitor || item.name == default_input) inputs.push_back(item);
	show_items(pages[0], items[0], {});
	show_items(pages[1], inputs, {});
	show_items(pages[2], items[2], items[0]);
	show_items(pages[3], items[3], items[1]);
}

// A list of rows that follows the width of the window
class Rows : public Fl_Scroll {
public:
	using Fl_Scroll::Fl_Scroll;
	void resize(int X, int Y, int W, int H) override {
		Fl_Scroll::resize(X, Y, W, H);
		for (int i = 0; i < children(); i++) {
			Fl_Widget *c = child(i);
			if (c != &scrollbar && c != &hscrollbar)
				c->resize(c->x(), c->y(), W - SCROLLBAR - 2 * GAP, c->h());
		}
	}
};

}  // namespace

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-mixer");

	int first = 1;
	Fl::args(argc, argv, first);
	if (first < argc) {
		std::printf(_("Usage: ede-mixer\n\nVolume of the outputs, the inputs and each program.\n"));
		return std::strcmp(argv[first], "--help") == 0 ? 0 : 1;
	}
	if (!edelib::single_instance("ede-mixer", argc, argv)) return 0;

	win = new edelib::Window(WIN_W, WIN_H, _("Audio mixer"));
	win->begin();
	auto *tabs = new Fl_Tabs(0, GAP, WIN_W, WIN_H - GAP - STATUS_H);
	const char *names[4] = {_("Outputs"), _("Inputs"), _("Playback"), _("Recording")};
	const int y = GAP + TAB_H, h = WIN_H - y - STATUS_H;
	for (int i = 0; i < 4; i++) {
		auto *group = new Fl_Group(0, y, WIN_W, h, names[i]);
		pages[i].nothing = new Fl_Box(10, y + 10, WIN_W - 20, LINE, _(pages[i].empty));
		pages[i].nothing->hide();
		pages[i].scroll = new Rows(0, y, WIN_W, h);
		pages[i].scroll->type(Fl_Scroll::VERTICAL);
		pages[i].scroll->end();
		group->resizable(pages[i].scroll);
		group->end();
		// drawn over the empty list
		group->add(pages[i].nothing);
	}
	tabs->end();
	status_line = new Fl_Box(8, WIN_H - STATUS_H, WIN_W - 16, STATUS_H);
	status_line->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
	win->resizable(tabs);
	win->size_range(380, 250);
	win->end();

	edelib::window_center_on_screen(win);
	win->show(argc, argv);
	Fl::add_timeout(0.0, reload);
	const int result = Fl::run();
	monitor.stop();
	return result;
}
