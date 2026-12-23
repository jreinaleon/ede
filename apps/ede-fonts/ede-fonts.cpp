// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// ede-fonts: see the installed fonts and font files, and add or remove the user's own.

#include <edelib/ToolBar.h>
#include <edelib/MessageBox.h>
#include <edelib/Nls.h>
#include <edelib/SingleInstance.h>
#include <edelib/SizeFormat.h>
#include <edelib/Util.h>
#include <edelib/Window.h>
#include <edelib/WindowUtils.h>
#include <config.h>

#include "fonts.h"
#include "sample.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Hold_Browser.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Native_File_Chooser.H>
#include <FL/Fl_Return_Button.H>
#include <FL/Fl_Scroll.H>
#include <FL/Fl_Text_Buffer.H>
#include <FL/Fl_Text_Display.H>
#include <FL/fl_accessibility.H>
#include <FL/fl_draw.H>

#include <edelib/Ede.h>

#include <fontconfig/fontconfig.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

constexpr int WIN_W = 820, WIN_H = 560, GAP = 8, LINE = 26, SIDE_W = 230, BUTTON_W = 110;
constexpr int LABEL_W = 70, INFO_H = 60;
constexpr double TYPING_DELAY = 0.2, NOTE_TIME = 4.0;

// fonts given on the command line; empty shows the installed ones
std::vector<fs::path> files;
std::vector<fonts::Family> families, shown;
std::vector<fonts::Face> faces;  // of the chosen family
fonts::UserDirs dirs;

edelib::Window *win;
Fl_Input *search, *text;
Fl_Hold_Browser *side;
Fl_Choice *style;
Fl_Scroll *scroll;
Sample *sample;
Fl_Box *info, *note;
Fl_Button *about_button, *install_button, *remove_button, *copy_button;

// FLTK reads '@' in a label as the start of a symbol
std::string literal(const std::string &s) {
	std::string out;
	for (char c : s) {
		out += c;
		if (c == '@') out += '@';
	}
	return out;
}

std::string format_one(const char *fmt, const std::string &a) {
	char out[2048];
	std::snprintf(out, sizeof(out), fmt, a.c_str());
	return out;
}

void say(const std::string &s) {
	note->copy_label(literal(s).c_str());
	win->redraw();
}

void say_nothing(void *) { say(""); }

void say_briefly(const std::string &s) {
	say(s);
	Fl::remove_timeout(say_nothing);
	Fl::add_timeout(NOTE_TIME, say_nothing);
	fl_accessible_announce(s.c_str());
}

const fonts::Face *current_face() {
	const int i = style->value();
	return i >= 0 && i < static_cast<int>(faces.size()) ? &faces[static_cast<std::size_t>(i)] : nullptr;
}

// the sheet as wide as the view and as high as its letters need
void fit_sample() {
	const int inner_w = std::max(1, scroll->w() - Fl::box_dw(scroll->box()) - Fl::scrollbar_size());
	const int inner_h = std::max(1, scroll->h() - Fl::box_dh(scroll->box()));
	const int x = scroll->x() + Fl::box_dx(scroll->box()), y = scroll->y() + Fl::box_dy(scroll->box());
	sample->resize(x, y, inner_w, inner_h);
	sample->size(inner_w, std::max(inner_h, sample->needed_height()));
	scroll->redraw();
}

class View : public Fl_Scroll {
public:
	using Fl_Scroll::Fl_Scroll;
	void resize(int x, int y, int w, int h) override {
		const int old_w = this->w(), old_h = this->h();
		Fl_Scroll::resize(x, y, w, h);
		if (sample && (w != old_w || h != old_h)) {
			scroll_to(0, 0);
			fit_sample();
		}
	}
};

// Fl_Input takes F1..F12 on Wayland; Down and Enter lead from the search to the list
class Field : public Fl_Input {
public:
	using Fl_Input::Fl_Input;
	bool leads_to_list = false;
	int handle(int event) override {
		if (event == FL_KEYBOARD) {
			const int key = Fl::event_key();
			if (key > FL_F && key <= FL_F_Last) return 0;
			if (leads_to_list && side->size() && (key == FL_Down || key == FL_Enter || key == FL_KP_Enter)) {
				side->take_focus();
				return 1;
			}
		}
		return Fl_Input::handle(event);
	}
};

void show_face() {
	const fonts::Face *face = current_face();
	sample->show_face(face, text->value());
	scroll->scroll_to(0, 0);
	fit_sample();
	std::string summary;
	bool mine = false, installable = false;
	if (face) {
		const fonts::Details d = fonts::details(*face);
		summary = fonts::printable(d.format);
		// what follows the version number is the maker's build stamp
		if (!d.version.empty()) summary += " \u00B7 " + d.version.substr(0, d.version.find(';'));
		char counts[200];
		std::snprintf(counts, sizeof(counts), _("%ld characters, %ld glyphs"), d.characters, d.glyphs);
		summary += std::string(" \u00B7 ") + counts + " \u00B7 " + edelib::format_size(d.size);
		if (d.fixed_width) summary += std::string(" \u00B7 ") + _("fixed width");
		if (d.color) summary += std::string(" \u00B7 ") + _("in color");
		mine = fonts::is_users(face->file, dirs);
		summary += "\n" + fonts::printable(face->file, 300);
		installable = !files.empty() && !mine;
	}
	info->copy_label(literal(summary).c_str());
	fl_accessible_name(sample, face ? (face->family + " " + face->style).c_str() : "");
	auto enable = [](Fl_Widget *w, bool on) {
		if (on) w->activate();
		else w->deactivate();
	};
	enable(about_button, face != nullptr);
	enable(copy_button, face != nullptr);
	enable(remove_button, mine);
	// without a file, "Install..." asks for one
	enable(install_button, files.empty() || installable);
	win->redraw();
}

void show_family() {
	style->clear();
	faces.clear();
	const int line = side->value();
	if (line >= 1 && line <= static_cast<int>(shown.size())) faces = shown[static_cast<std::size_t>(line - 1)].faces;
	for (const auto &f : faces) {
		const int i = style->add("-");
		std::string label = fonts::printable(f.style);
		if (label.empty()) label = _("Regular");
		style->replace(i, label.c_str());  // as it is: add() would read '/' and '&'
	}
	if (!faces.empty()) style->value(0);
	style->redraw();
	show_face();
}

// every part of the query, without regard to case
bool matches(const std::string &name, const std::string &query) {
	return std::search(name.begin(), name.end(), query.begin(), query.end(), [](char x, char y) {
		       return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
	       }) != name.end();
}

// fills the list with what the search matches and chooses `wanted`, else the first
void refill(const std::string &wanted = "") {
	shown.clear();
	side->clear();
	const std::string query = search->value();
	int chosen = 0;
	for (const auto &f : families) {
		if (!query.empty() && !matches(f.name, query)) continue;
		shown.push_back(f);
		side->add(("@." + fonts::printable(f.name)).c_str());
		if (f.name == wanted) chosen = side->size();
	}
	if (!chosen && side->size()) chosen = 1;
	if (chosen) {
		side->value(chosen);
		side->middleline(chosen);
	}
	if (families.empty()) say(files.empty() ? _("No fonts are installed.") : _("This is not a TrueType or OpenType font file."));
	else if (shown.empty()) say(_("Nothing found."));
	else say("");
	show_family();
}

void load() {
	if (files.empty()) {
		families = fonts::installed();
		return;
	}
	std::vector<fonts::Face> all;
	for (const auto &f : files) {
		auto got = fonts::read_file(f);
		all.insert(all.end(), got.begin(), got.end());
	}
	families = fonts::group(std::move(all));
}

std::string chosen_family() {
	const int line = side->value();
	return line >= 1 && line <= static_cast<int>(shown.size()) ? shown[static_cast<std::size_t>(line - 1)].name : "";
}

// reads the fonts again after a change on the disk
void reload(const std::string &wanted) {
	FcInitReinitialize();
	load();
	refill(wanted);
}

void install_one(const fs::path &file) {
	const std::string name = fonts::printable(file.filename().string(), 80);
	fs::path to;
	const fonts::Result result = fonts::install(file, dirs, to);
	if (result == fonts::Result::Done) {
		// a file that was being looked at is now the installed one
		std::ranges::replace(files, file, to);
		const auto got = fonts::read_file(to);
		search->value("");
		reload(got.empty() ? chosen_family() : got.front().family);
		// show the style that came in, not the family's first one
		for (std::size_t i = 0; i < faces.size(); i++)
			if (faces[i].file == to.string()) {
				style->value(static_cast<int>(i));
				show_face();
				break;
			}
		say_briefly(_("Installed. Programs already open may have to be opened again to see it."));
	} else if (result == fonts::Result::NotAFont) {
		edelib::alert("%s", literal(format_one(_("\"%s\" is not a TrueType or OpenType font file."), name)).c_str());
	} else if (result == fonts::Result::Exists) {
		edelib::alert("%s", literal(format_one(_("There is already another font file named \"%s\". "
		                                          "Remove it first."), name)).c_str());
	} else {
		edelib::alert("%s", literal(format_one(_("Cannot install \"%s\"."), name)).c_str());
	}
}

void install_cb(Fl_Widget *, void *) {
	if (!files.empty()) {
		if (const fonts::Face *face = current_face()) install_one(fs::path(face->file));
		return;
	}
	Fl_Native_File_Chooser fc;
	fc.title(_("Install a font"));
	fc.type(Fl_Native_File_Chooser::BROWSE_MULTI_FILE);
	static std::string filter;  // FLTK keeps the pointer
	filter = std::string(_("Fonts")) + "\t*.{ttf,otf,ttc,otc,TTF,OTF,TTC}";
	fc.filter(filter.c_str());
	const std::string home = edelib::dir_home();
	fc.directory(home.c_str());
	if (fc.show() != 0) return;
	std::vector<fs::path> chosen;
	for (int i = 0; i < fc.count(); i++) chosen.emplace_back(fc.filename(i));
	for (const auto &f : chosen) install_one(f);
}

void remove_cb(Fl_Widget *, void *) {
	const fonts::Face *face = current_face();
	if (!face || !fonts::is_users(face->file, dirs)) return;
	const fs::path file = face->file;
	// a file may hold several styles, or even families
	std::string lost;
	for (const auto &f : fonts::read_file(file))
		lost += "\n" + fonts::printable(f.family + " " + f.style, 80);
	std::string question = format_one(_("Delete the file \"%s\"? It cannot be undone."),
	                                  fonts::printable(file.filename().string(), 80));
	if (!lost.empty()) question += std::string("\n\n") + _("It holds:") + lost.substr(0, 600);
	{
		// Enter and Escape keep the file
		edelib::MessageBox box;
		box.set_theme_icon(MSGBOX_ICON_QUESTION);
		box.set_text(literal(question).c_str());
		box.add_button(_("Cancel"), edelib::MSGBOX_BUTTON_RETURN);
		box.add_button(_("&Delete"));
		if (box.run() != 1) return;
	}
	if (fonts::remove(file, dirs) != fonts::Result::Done) {
		edelib::alert("%s", _("Cannot delete the file."));
		return;
	}
	const std::string family = chosen_family();
	std::erase(files, file);
	// with no file left to look at, the installed fonts are shown
	if (files.empty()) install_button->label(_("&Install..."));
	reload(family);
	say_briefly(_("Removed."));
}

// a window of its own: a licence is often longer than a message box holds
void show_text(const std::string &body) {
	Fl_Window box(520, 380, _("About font"));
	auto *view = new Fl_Text_Display(GAP, GAP, box.w() - 2 * GAP, box.h() - 3 * GAP - LINE);
	Fl_Text_Buffer buffer;
	view->buffer(&buffer);
	view->wrap_mode(Fl_Text_Display::WRAP_AT_BOUNDS, 0);
	buffer.text(body.c_str());
	auto *close = new Fl_Return_Button(box.w() - GAP - BUTTON_W, box.h() - GAP - LINE, BUTTON_W, LINE, _("C&lose"));
	close->callback([](Fl_Widget *w, void *) { w->window()->hide(); });
	box.resizable(view);
	box.end();
	box.set_modal();
	edelib::window_center_on_screen(&box);
	box.show();
	close->take_focus();
	while (box.shown()) Fl::wait();
	view->buffer(nullptr);
}

void about_cb(Fl_Widget *, void *) {
	const fonts::Face *face = current_face();
	if (!face) return;
	const fonts::Details d = fonts::details(*face);
	std::string out = fonts::printable(face->family + " " + face->style);
	auto add = [&](const char *label, const std::string &value) {
		if (!value.empty()) out += "\n\n" + std::string(label) + "\n" + value;
	};
	add(_("Designer:"), d.designer);
	add(_("Maker:"), d.vendor);
	add(_("Copyright:"), d.copyright);
	add(_("License:"), d.license);
	if (out.find('\n') == std::string::npos) out += std::string("\n\n") + _("The font says nothing about its author.");
	show_text(out);
}

void copy_cb(Fl_Widget *, void *) {
	const fonts::Face *face = current_face();
	if (!face) return;
	Fl::copy(face->family.c_str(), static_cast<int>(face->family.size()), 1);
	say_briefly(format_one(_("Copied: %s"), fonts::printable(face->family)));
}

void search_now(void *) { refill(chosen_family()); }
void search_cb(Fl_Widget *, void *) {
	Fl::remove_timeout(search_now);
	Fl::add_timeout(TYPING_DELAY, search_now);
}

void text_now(void *) {
	sample->show_face(current_face(), text->value());
	fit_sample();
}
void text_cb(Fl_Widget *, void *) {
	Fl::remove_timeout(text_now);
	Fl::add_timeout(TYPING_DELAY, text_now);
}

void close_cb(Fl_Widget *, void *) {
	// Escape empties the search before it closes the window
	if (Fl::event() == FL_SHORTCUT && Fl::event_key() == FL_Escape && search->size() > 0) {
		search->value("");
		refill(chosen_family());
		search->take_focus();
		return;
	}
	win->hide();
}

int shortcuts(int event) {
	if (event != FL_SHORTCUT || Fl::first_window() != win) return 0;
	if (Fl::event_state(FL_CTRL) && Fl::event_key() == 'f') {
		search->take_focus();
		search->insert_position(search->size(), 0);
		return 1;
	}
	return 0;
}

void make_window() {
	win = new edelib::Window(WIN_W, WIN_H, _("Fonts"));
	win->begin();

	const int bottom_y = WIN_H - 2 * GAP - 2 * LINE;
	const int body_h = bottom_y - GAP;
	auto *body = new Fl_Group(0, GAP, WIN_W, body_h);

	auto *left = new Fl_Group(GAP, GAP, SIDE_W, body_h);
	auto *find = new Field(GAP + LABEL_W, GAP, SIDE_W - LABEL_W, LINE, _("&Search:"));
	search = find;
	find->leads_to_list = true;
	search->when(FL_WHEN_CHANGED);
	search->callback(search_cb);
	side = new Fl_Hold_Browser(GAP, 2 * GAP + LINE, SIDE_W, body_h - LINE - GAP);
	side->callback([](Fl_Widget *, void *) { show_family(); });
	fl_accessible_name(side, _("Font families"));
	left->resizable(side);
	left->end();

	const int rx = 2 * GAP + SIDE_W, rw = WIN_W - rx - GAP;
	auto *right = new Fl_Group(rx, GAP, rw, body_h);
	style = new Fl_Choice(rx + LABEL_W, GAP, 220, LINE, _("St&yle:"));
	style->callback([](Fl_Widget *, void *) { show_face(); });
	const int text_y = GAP + body_h - INFO_H - GAP - LINE;
	const int sample_y = 2 * GAP + LINE;
	scroll = new View(rx, sample_y, rw, text_y - GAP - sample_y);
	scroll->box(FL_DOWN_BOX);
	scroll->color(FL_BACKGROUND2_COLOR);
	scroll->type(Fl_Scroll::VERTICAL);
	sample = new Sample(rx, sample_y, rw, 10);
	scroll->end();
	text = new Field(rx + LABEL_W, text_y, rw - LABEL_W, LINE, _("&Text:"));
	text->when(FL_WHEN_CHANGED);
	text->callback(text_cb);
	text->maximum_size(500);
	text->tooltip(_("Your own words to try the font with"));
	info = new Fl_Box(rx, text_y + LINE + GAP, rw, INFO_H);
	info->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_CLIP);
	right->resizable(scroll);
	right->end();

	body->resizable(right);
	body->end();

	auto *bottom = new Fl_Group(0, bottom_y, WIN_W, WIN_H - bottom_y);
	auto *close = new Fl_Button(WIN_W - GAP - BUTTON_W, bottom_y, BUTTON_W, LINE, _("C&lose"));
	close->callback(close_cb);
	copy_button = new Fl_Button(close->x() - GAP - BUTTON_W, bottom_y, BUTTON_W, LINE, _("&Copy name"));
	edelib::button_icon(copy_button, "edit-copy");
	copy_button->callback(copy_cb);
	about_button = new Fl_Button(copy_button->x() - GAP - BUTTON_W, bottom_y, BUTTON_W, LINE, _("&About font"));
	edelib::button_icon(about_button, "help-about");
	about_button->callback(about_cb);
	remove_button = new Fl_Button(GAP + BUTTON_W + GAP, bottom_y, BUTTON_W, LINE, _("&Remove"));
	edelib::button_icon(remove_button, "list-remove");
	remove_button->callback(remove_cb);
	install_button = new Fl_Button(GAP, bottom_y, BUTTON_W, LINE,
	                               files.empty() ? _("&Install...") : _("&Install"));
	edelib::button_icon(install_button, "list-add");
	install_button->callback(install_cb);
	note = new Fl_Box(GAP, bottom_y + LINE + GAP, WIN_W - 2 * GAP, LINE);
	note->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
	auto *stretch = new Fl_Box(remove_button->x() + BUTTON_W, bottom_y,
	                           about_button->x() - remove_button->x() - BUTTON_W, WIN_H - bottom_y);
	bottom->resizable(stretch);
	bottom->end();

	win->resizable(body);
	win->size_range(680, 420);
	win->callback(close_cb);
	win->end();
	Fl::add_handler(shortcuts);
}

}  // namespace

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-fonts");

	int first = 1;
	Fl::args(argc, argv, first);
	for (int i = first; i < argc; i++) {
		if (argv[i][0] == '-') {
			std::printf("%s", _("Usage: ede-fonts [FILE...]\n\nSee the installed fonts or font files, "
			                    "and install or remove your own.\n"));
			return std::strcmp(argv[i], "--help") == 0 ? 0 : 1;
		}
		std::error_code ec;
		const fs::path file = fs::absolute(argv[i], ec);
		files.push_back(ec ? fs::path(argv[i]) : file);
	}
	// each opened file has its own window
	if (files.empty() && !edelib::single_instance("ede-fonts", argc, argv)) return 0;

	const std::string data = edelib::user_data_dir(), home = edelib::dir_home();
	if (!data.empty()) dirs.install = fs::path(data) / "fonts";
	if (!home.empty()) dirs.legacy = fs::path(home) / ".fonts";
	load();

	make_window();
	edelib::window_center_on_screen(win);
	win->show(1, argv);
	refill();
	search->take_focus();
	return Fl::run();
}
