// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// ede-colorpicker: takes the colour of a point of the screen and writes it as HEX, RGB, HSL and
// HSV. A front end: grim takes the screen, slurp lets the user choose the point and the pixels
// around it are read from that picture.

#include <edelib/Window.h>
#include <edelib/ToolBar.h>
#include <edelib/Child.h>
#include <edelib/Nls.h>
#include <config.h>

#include "color.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Color_Chooser.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Output.H>
#include <FL/fl_draw.H>
#include <FL/platform.H>

#include <edelib/Ede.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unistd.h>
#include <vector>

namespace {

using picker::Color;

// The window has to be gone before the screen is taken
constexpr double HIDE_TIME = 0.35;
constexpr double POLL_TIME = 0.03;
constexpr int CELLS = 15;  // pixels shown around the point, on each side of the magnifier
constexpr int CELL = 12;

Fl_Color fl_color_of(Color c) {
	// index 0 of fl_rgb_color() is FL_FOREGROUND_COLOR, which is black here
	return c == Color{} ? FL_BLACK : fl_rgb_color(c.r, c.g, c.b);
}

void chosen(Color c);

// The pixels around the point, enlarged. A click or the arrows choose one of them.
class Magnifier : public Fl_Widget {
public:
	Magnifier(int x, int y, const char *l) : Fl_Widget(x, y, CELLS * CELL + 4, CELLS * CELL + 4, nullptr) {
		copy_label(l);  // not drawn: the name for screen readers
		set_visible_focus();
	}

	void picture(picker::Picture p) {
		picture_ = std::move(p);
		px_ = picture_.width / 2;
		py_ = picture_.height / 2;
		redraw();
	}
	bool empty() const { return picture_.pixels.empty(); }
	Color selected() const { return picture_.at(px_, py_); }

	void draw() override {
		fl_draw_box(FL_DOWN_BOX, x(), y(), w(), h(), FL_BACKGROUND2_COLOR);
		if (empty()) {
			fl_color(FL_FOREGROUND_COLOR);
			fl_font(FL_HELVETICA, FL_NORMAL_SIZE);
			fl_draw(_("Pick a colour to see its pixels here."), x() + 8, y() + 8, w() - 16, h() - 16,
			        Fl_Align(FL_ALIGN_CENTER | FL_ALIGN_WRAP), nullptr, 0);
			return;
		}
		const int left = origin_x(), top = origin_y();
		for (int row = 0; row < CELLS; row++)
			for (int col = 0; col < CELLS; col++)
				fl_rectf(x() + 2 + col * CELL, y() + 2 + row * CELL, CELL, CELL,
				         fl_color_of(picture_.at(left + col, top + row)));
		const int sx = x() + 2 + (px_ - left) * CELL, sy = y() + 2 + (py_ - top) * CELL;
		// two frames, so that one shows on any colour
		fl_rect(sx, sy, CELL, CELL, FL_BLACK);
		fl_rect(sx + 1, sy + 1, CELL - 2, CELL - 2, FL_WHITE);
		if (Fl::focus() == this) fl_rect(x() + 1, y() + 1, w() - 2, h() - 2, FL_SELECTION_COLOR);
	}

	int handle(int event) override {
		if (empty()) return 0;
		switch (event) {
			case FL_FOCUS:
			case FL_UNFOCUS:
				redraw();
				return 1;
			case FL_PUSH:
			case FL_DRAG: {
				take_focus();
				const int col = (Fl::event_x() - x() - 2) / CELL, row = (Fl::event_y() - y() - 2) / CELL;
				if (col >= 0 && col < CELLS && row >= 0 && row < CELLS) select(origin_x() + col, origin_y() + row);
				return 1;
			}
			case FL_KEYBOARD: {
				const int key = Fl::event_key();
				const int dx = key == FL_Left ? -1 : key == FL_Right ? 1 : 0;
				const int dy = key == FL_Up ? -1 : key == FL_Down ? 1 : 0;
				if (!dx && !dy) return 0;
				select(px_ + dx, py_ + dy);
				return 1;
			}
			default:
				return Fl_Widget::handle(event);
		}
	}

private:
	// the first pixel shown: the point of the screen stays in the middle
	int origin_x() const { return picture_.width / 2 - CELLS / 2; }
	int origin_y() const { return picture_.height / 2 - CELLS / 2; }

	void select(int px, int py) {
		px_ = std::clamp(px, std::max(origin_x(), 0), std::min(origin_x() + CELLS, picture_.width) - 1);
		py_ = std::clamp(py, std::max(origin_y(), 0), std::min(origin_y() + CELLS, picture_.height) - 1);
		redraw();
		chosen(selected());
	}

	picker::Picture picture_;
	int px_ = 0, py_ = 0;
};

// One of the colours kept: it is painted with it and named with its HEX
class Swatch : public Fl_Button {
public:
	using Fl_Button::Fl_Button;
	Color colour;

	void draw() override {
		fl_draw_box(value() ? FL_DOWN_BOX : FL_UP_BOX, x(), y(), w(), h(), fl_color_of(colour));
		fl_color(fl_contrast(FL_BLACK, fl_color_of(colour)));
		fl_font(FL_COURIER, 10);
		fl_draw(label(), x(), y(), w(), h(), FL_ALIGN_CENTER);
		if (Fl::focus() == this) draw_focus(FL_UP_BOX, x(), y(), w(), h(), fl_color_of(colour));
	}
};

Fl_Double_Window *win;
Magnifier *magnifier;
Fl_Box *sample, *status_line;
Fl_Input *hex_field;
Fl_Output *rgb_field, *hsl_field, *hsv_field;
Fl_Button *pick_button;
Swatch *swatches[picker::MAX_RECENT];

edelib::Child selector, grabber;
std::vector<Color> recent;
std::string recent_path;
Color current{255, 255, 255};
bool busy = false, quitting = false;

void say(const std::string &text) {
	status_line->copy_label(text.c_str());  // no '@' in any of these texts
	win->redraw();
}

void show_colour(Color c) {
	current = c;
	sample->color(fl_color_of(c));
	hex_field->value(picker::hex(c).c_str());
	rgb_field->value(picker::rgb(c).c_str());
	hsl_field->value(picker::hsl(c).c_str());
	hsv_field->value(picker::hsv(c).c_str());
	win->redraw();
}

void chosen(Color c) { show_colour(c); }

void show_recent() {
	for (std::size_t i = 0; i < picker::MAX_RECENT; i++) {
		if (i < recent.size()) {
			swatches[i]->colour = recent[i];
			swatches[i]->copy_label(picker::hex(recent[i]).c_str());
			swatches[i]->show();
		} else
			swatches[i]->hide();
	}
	win->redraw();
}

void keep(Color c) {
	// what another window of the program has kept is not lost
	if (auto stored = picker::read_recent(recent_path); !stored.empty()) recent = std::move(stored);
	picker::remember(recent, c);
	if (!picker::write_recent(recent_path, recent)) say(_("Can't save the recent colours."));
	show_recent();
}

void show_window() {
	busy = false;
	win->show();
}

void fail(const std::string &text) {
	show_window();
	say(text);
}

std::string first_line(const std::string &text) { return text.substr(0, text.find('\n')); }

// The screen is taken before the point is chosen: the pointer, where it is drawn into the
// picture (virtual machines, screens with no cursor plane), is then not on top of the point.
std::string screen_file;   // at the scale of the screens
std::string logical_file;  // at scale 1, to know that scale

std::string temporary_file() {
	const char *run = std::getenv("XDG_RUNTIME_DIR");
	std::string name = std::string(run && *run ? run : "/tmp") + "/ede-colorpicker-XXXXXX";
	const int fd = mkstemp(name.data());
	if (fd < 0) return {};
	close(fd);
	return name;
}

void remove_files() {
	for (std::string *file : {&screen_file, &logical_file})
		if (!file->empty()) {
			unlink(file->c_str());
			file->clear();
		}
}

void take_point(const std::string &point) {
	int x = 0, y = 0, width = 0, height = 0, logical = 0, unused = 0;
	picker::Picture picture;
	const bool read = picker::parse_point(point, x, y) && picker::ppm_size(screen_file, width, height) &&
	                  picker::ppm_size(logical_file, logical, unused) &&
	                  picker::crop_ppm(screen_file, picker::to_pixel(x, width, logical),
	                                   picker::to_pixel(y, width, logical), CELLS, picture);
	remove_files();
	if (!read) {
		fail(_("Can't read the screen."));
		return;
	}
	magnifier->picture(std::move(picture));
	show_window();
	say("");
	show_colour(magnifier->selected());
	keep(current);
	magnifier->take_focus();
}

void select_poll(void *) {
	if (!selector.poll()) {
		Fl::repeat_timeout(POLL_TIME, select_poll);
		return;
	}
	if (!selector.succeeded()) {
		remove_files();
		show_window();  // cancelled with Escape
		return;
	}
	take_point(first_line(selector.output()));
}

void select() {
	// no dimming: the colours are seen as they are while choosing
	if (!selector.start({"slurp", "-p", "-b", "00000000"})) {
		remove_files();
		fail(_("Can't run slurp."));
		return;
	}
	Fl::add_timeout(POLL_TIME, select_poll);
}

void grab(const std::string &file, bool logical);

void grab_poll(void *logical) {
	if (!grabber.poll()) {
		Fl::repeat_timeout(POLL_TIME, grab_poll, logical);
		return;
	}
	if (!grabber.succeeded()) {
		remove_files();
		// grim's own words: the usual one is a compositor that does not allow captures
		fail(std::string(_("Can't read the screen.")) + " " + first_line(grabber.errors()));
		return;
	}
	if (logical) select();
	else grab(logical_file, true);
}

void grab(const std::string &file, bool logical) {
	std::vector<std::string> argv = {"grim", "-t", "ppm"};
	if (logical) argv.insert(argv.end(), {"-s", "1"});
	argv.push_back(file);
	if (!grabber.start(argv)) {
		remove_files();
		fail(_("Can't run grim."));
		return;
	}
	Fl::add_timeout(POLL_TIME, grab_poll, logical ? &busy : nullptr);
}

void start_pick(void *) {
	screen_file = temporary_file();
	logical_file = temporary_file();
	if (screen_file.empty() || logical_file.empty()) {
		remove_files();
		fail(_("Can't create a temporary file."));
		return;
	}
	grab(screen_file, false);
}

void pick_cb(Fl_Widget *, void *) {
	if (busy) return;
	busy = true;
	win->hide();
	Fl::add_timeout(HIDE_TIME, start_pick);
}

void hex_cb(Fl_Widget *, void *) {
	Color c;
	if (!picker::parse(hex_field->value(), c)) {
		say(_("That is not a colour. Write it as #RRGGBB or as R, G, B."));
		return;
	}
	say("");
	show_colour(c);
	keep(c);
}

void copy_cb(Fl_Widget *, void *field) {
	const char *text = field == hex_field ? hex_field->value() : static_cast<Fl_Output *>(field)->value();
	Color c;
	// a HEX half written is not copied
	if (field == hex_field && !picker::parse(text, c)) {
		hex_cb(nullptr, nullptr);
		return;
	}
	if (field == hex_field) {
		show_colour(c);
		text = hex_field->value();
	}
	Fl::copy(text, int(std::strlen(text)), 1);
	say(std::string(_("Copied: ")) + text);
	keep(current);
}

void adjust_cb(Fl_Widget *, void *) {
	unsigned char r = current.r, g = current.g, b = current.b;
	if (!fl_color_chooser(_("Adjust the colour"), r, g, b)) return;
	say("");
	show_colour({r, g, b});
	keep(current);
}

void swatch_cb(Fl_Widget *w, void *) {
	say("");
	show_colour(static_cast<Swatch *>(w)->colour);
}

void close_cb(Fl_Widget *, void *) {
	quitting = true;
	win->hide();
}

Fl_Button *copy_button(int x, int y, const char *tip, void *field) {
	auto *b = new Fl_Button(x, y, 70, 26, _("Copy"));
	edelib::button_icon(b, "edit-copy");
	b->tooltip(tip);
	b->callback(copy_cb, field);
	return b;
}

void make_window() {
	constexpr int W = 520, H = 340;
	win = new edelib::Window(W, H, _("Colour picker"));
	magnifier = new Magnifier(8, 8, _("Pixels around the point (arrows choose one)"));

	constexpr int LX = 200, FX = 242, FW = W - FX - 86, BX = W - 78;
	sample = new Fl_Box(FL_DOWN_BOX, LX, 8, W - LX - 8, 48, nullptr);

	hex_field = new Fl_Input(FX, 64, FW, 26, _("HEX"));
	hex_field->when(FL_WHEN_ENTER_KEY | FL_WHEN_NOT_CHANGED);
	hex_field->callback(hex_cb);
	hex_field->maximum_size(24);
	auto *first = copy_button(BX, 64, _("Copy the HEX (Ctrl+C)"), hex_field);
	first->shortcut(FL_CTRL + 'c');
	rgb_field = new Fl_Output(FX, 94, FW, 26, _("RGB"));
	copy_button(BX, 94, _("Copy the RGB"), rgb_field);
	hsl_field = new Fl_Output(FX, 124, FW, 26, _("HSL"));
	copy_button(BX, 124, _("Copy the HSL"), hsl_field);
	hsv_field = new Fl_Output(FX, 154, FW, 26, _("HSV"));
	copy_button(BX, 154, _("Copy the HSV"), hsv_field);

	status_line = new Fl_Box(LX, 184, W - LX - 8, 40);
	status_line->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_WRAP | FL_ALIGN_CLIP);

	auto *recent_label = new Fl_Box(8, 228, W - 16, 18, _("Recent colours"));
	recent_label->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
	constexpr int PER_ROW = 8, SW = (W - 16) / PER_ROW;
	for (int i = 0; i < int(picker::MAX_RECENT); i++) {
		swatches[i] = new Swatch(8 + (i % PER_ROW) * SW, 248 + (i / PER_ROW) * 26, SW, 26);
		swatches[i]->callback(swatch_cb);
	}

	const int BY = H - 36;
	pick_button = new Fl_Button(8, BY, 140, 28, _("&Pick a colour"));
	edelib::button_icon(pick_button, "color-picker");
	pick_button->callback(pick_cb);
	auto *adjust = new Fl_Button(154, BY, 110, 28, _("&Adjust..."));
	edelib::button_icon(adjust, "color-management");
	adjust->callback(adjust_cb);
	auto *close_button = new Fl_Button(W - 96, BY, 88, 28, _("Close"));
	close_button->callback(close_cb);
	win->end();
	win->callback(close_cb);
}

// Without its programs the screen cannot be read, and it says why; the rest still works
bool check_programs() {
	const char *missing = !edelib::have_program("grim") ? "grim" : !edelib::have_program("slurp") ? "slurp" : nullptr;
	if (!missing) return true;
	pick_button->deactivate();
	char text[128];
	std::snprintf(text, sizeof(text), _("Picking needs the program %s, which is not installed."), missing);
	say(text);
	return false;
}

void usage() {
	std::printf("%s", _("Usage: ede-colorpicker [--pick]\n\n"
	                    "Takes the colour of a point of the screen. With --pick the point is asked\n"
	                    "for at once.\n"));
}

}  // namespace

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-colorpicker");

	bool at_once = false;
	for (int i = 1; i < argc; i++) {
		if (std::strcmp(argv[i], "--help") == 0) {
			usage();
			return 0;
		}
		if (std::strcmp(argv[i], "--pick") == 0) at_once = true;
		else {
			usage();
			return 1;
		}
	}

	const char *home = std::getenv("HOME");
	const char *state = std::getenv("XDG_STATE_HOME");
	recent_path = picker::recent_file(home ? home : "", state ? state : "");
	recent = picker::read_recent(recent_path);

	fl_open_display();
	make_window();
	show_recent();
	show_colour(recent.empty() ? current : recent.front());

	if (check_programs() && at_once) {
		busy = true;  // no window to hide yet: it appears with the colour
		Fl::add_timeout(0, start_pick);
	} else
		win->show();

	// not Fl::run(): the window is hidden while the point is chosen
	while (!quitting && (busy || win->shown())) Fl::wait(1.0);

	selector.stop();
	grabber.stop();
	remove_files();
	delete win;
	return 0;
}
