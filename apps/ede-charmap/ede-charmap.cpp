// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// ede-charmap: find any character or emoji and copy it. The list comes from the files of
// unicode-data and unicode-cldr-core; fontconfig says what the installed fonts can draw.

#include <edelib/ToolBar.h>
#include <edelib/Nls.h>
#include <edelib/SingleInstance.h>
#include <edelib/Util.h>
#include <edelib/Window.h>
#include <edelib/WindowUtils.h>
#include <config.h>

#include "chars.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Hold_Browser.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Table.H>
#include <FL/fl_accessibility.H>
#include <FL/fl_draw.H>

#include <edelib/Ede.h>

#include <fontconfig/fontconfig.h>

#include <algorithm>
#include <clocale>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace {

constexpr int WIN_W = 760, WIN_H = 520, GAP = 8, LINE = 26, SIDE_W = 210, BUTTON_W = 90;
constexpr int CELL = 40, GLYPH = 24, PREVIEW = 96, PREVIEW_GLYPH = 56, FONT_W = 200, TONE_W = 130;
constexpr int FONT_LABEL_W = 110;
constexpr std::size_t MAX_RECENT = 48, MAX_FOUND = 2000;
constexpr double SEARCH_DELAY = 0.2, NOTE_TIME = 3.0;
// the fonts chosen by the user are loaded into this slot of FLTK
constexpr Fl_Font CHOSEN = FL_FREE_FONT;

// the groups of emoji-test.txt, to translate them
const char *const GROUPS[] = {N_("Smileys & Emotion"), N_("People & Body"), N_("Animals & Nature"),
                              N_("Food & Drink"),      N_("Travel & Places"), N_("Activities"),
                              N_("Objects"),           N_("Symbols"),         N_("Flags")};

charmap::Database db;
bool have_data = false;
std::vector<std::string> recent, shown_items;
std::string recent_file, picked;
Fl_Font font = FL_HELVETICA;
int tone = -1;

// ------------------------------------------------------------------ fonts

struct CharSet {
	FcCharSet *set = FcCharSetCreate();
	~CharSet() { FcCharSetDestroy(set); }
	bool has(char32_t cp) const { return FcCharSetHasChar(set, cp); }
};

std::unique_ptr<CharSet> any_font, one_font;
std::vector<std::string> families;

// What the installed fonts (or those of a family) can draw, and the families
std::unique_ptr<CharSet> coverage(const char *family) {
	FcPattern *pattern = FcPatternCreate();
	if (family) FcPatternAddString(pattern, FC_FAMILY, reinterpret_cast<const FcChar8 *>(family));
	FcObjectSet *wanted = FcObjectSetBuild(FC_FAMILY, FC_CHARSET, nullptr);
	FcFontSet *fonts = FcFontList(nullptr, pattern, wanted);
	auto out = std::make_unique<CharSet>();
	std::set<std::string> names;
	for (int i = 0; fonts && i < fonts->nfont; i++) {
		FcCharSet *cs = nullptr;
		if (FcPatternGetCharSet(fonts->fonts[i], FC_CHARSET, 0, &cs) == FcResultMatch)
			FcCharSetMerge(out->set, cs, nullptr);
		FcChar8 *name = nullptr;
		if (FcPatternGetString(fonts->fonts[i], FC_FAMILY, 0, &name) == FcResultMatch)
			names.insert(reinterpret_cast<const char *>(name));
	}
	if (fonts) FcFontSetDestroy(fonts);
	FcObjectSetDestroy(wanted);
	FcPatternDestroy(pattern);
	if (!family) families.assign(names.begin(), names.end());
	if (FcCharSetCount(out->set) == 0) return nullptr;  // fontconfig knows nothing: show all
	return out;
}

// spaces and joiners have no shape of their own, so they are never filtered out
bool can_draw(char32_t cp) {
	const std::string gc = db.general_category(charmap::utf8(cp));
	if (gc == "Zs" || gc == "Zl" || gc == "Zp" || gc == "Cf") return true;
	const CharSet *set = one_font ? one_font.get() : any_font.get();
	return !set || set->has(cp);
}

// ------------------------------------------------------------------ drawing

// What to draw for a character: a combining mark needs something to sit on, and a space or a
// format character would not be seen
std::string visible(const std::string &ch, std::string &tag) {
	const std::string gc = db.general_category(ch);
	tag.clear();
	if (gc.starts_with("M")) return "\u25CC" + ch;
	if (gc == "Zs" || gc == "Zl" || gc == "Zp" || gc == "Cf") {
		tag = charmap::code_text(ch).substr(2);
		return "";
	}
	return ch;
}

void draw_char(const std::string &ch, int size, int x, int y, int w, int h) {
	std::string tag;
	const std::string text = visible(ch, tag);
	fl_push_clip(x, y, w, h);
	if (!tag.empty()) {
		fl_font(FL_COURIER, size / 2);
		fl_rect(x + 4, y + h / 4, w - 8, h / 2);
		fl_draw(tag.c_str(), x, y, w, h, FL_ALIGN_CENTER, nullptr, 0);
	} else {
		fl_font(font, size);
		const int len = static_cast<int>(text.size());
		const int tw = static_cast<int>(fl_width(text.c_str(), len));
		fl_draw(text.c_str(), len, x + (w - tw) / 2, y + (h + fl_height()) / 2 - fl_descent());
	}
	fl_pop_clip();
}

class Preview : public Fl_Widget {
public:
	Preview(int x, int y, int w, int h) : Fl_Widget(x, y, w, h) {}
	void draw() override {
		fl_draw_box(FL_DOWN_BOX, x(), y(), w(), h(), FL_BACKGROUND2_COLOR);
		if (picked.empty()) return;
		fl_color(FL_FOREGROUND_COLOR);
		draw_char(picked, PREVIEW_GLYPH, x() + 2, y() + 2, w() - 4, h() - 4);
	}
};

void select(int index);
void use(const std::string &ch);
void copy_string(const std::string &text);
std::string with_tone(const std::string &ch) { return db.toned(ch, tone); }

class Grid : public Fl_Table {
public:
	Grid(int x, int y, int w, int h) : Fl_Table(x, y, w, h) {
		row_header(0);
		col_header(0);
		tab_cell_nav(0);
		when(FL_WHEN_RELEASE);
		end();
	}

	int cursor = -1;

	void fill() {
		const int columns = std::max(1, (w() - Fl::box_dw(box()) - Fl::scrollbar_size()) / CELL);
		const int count = static_cast<int>(shown_items.size());
		cols(columns);
		rows((count + columns - 1) / columns);
		col_width_all(CELL);
		row_height_all(CELL);
		redraw();
	}

	void set_cursor(int index) {
		const int count = static_cast<int>(shown_items.size());
		cursor = count ? std::clamp(index, 0, count - 1) : -1;
		if (cursor < 0) {
			set_selection(-1, -1, -1, -1);
		} else {
			const int r = cursor / cols(), c = cursor % cols();
			set_selection(r, c, r, c);
			int top, left, bottom, right;
			visible_cells(top, bottom, left, right);
			// keep one full row of margin: the last one seen may be cut
			if (r <= top) row_position(r);
			else if (r >= bottom) row_position(std::max(0, r - tih / CELL + 1));
		}
		redraw();
	}

	void resize(int x, int y, int w, int h) override {
		const int old = cols();
		Fl_Table::resize(x, y, w, h);
		if (this->w() > 0 && old != std::max(1, (w - Fl::box_dw(box()) - Fl::scrollbar_size()) / CELL)) {
			fill();
			set_cursor(cursor);
		}
	}

	// the index under the pointer, -1 outside the characters
	int at_event() {
		if (!Fl::event_inside(tix, tiy, tiw, tih)) return -1;
		int r = 0, c = 0;
		ResizeFlag flag = RESIZE_NONE;
		if (cursor2rowcol(r, c, flag) != CONTEXT_CELL) return -1;
		const int index = r * cols() + c;
		return index < static_cast<int>(shown_items.size()) ? index : -1;
	}

	int handle(int event) override {
		if (event == FL_PUSH) {
			const int index = at_event();
			if (index >= 0) {
				take_focus();
				select(index);
				if (Fl::event_button() == FL_LEFT_MOUSE && Fl::event_clicks() > 0) {
					Fl::event_clicks(0);
					use(picked);
				}
				return 1;
			}
		}
		if (event == FL_FOCUS || event == FL_UNFOCUS) {
			redraw();
			return 1;
		}
		if (event == FL_KEYBOARD && !shown_items.empty()) {
			const int page = std::max(1, tih / CELL) * cols();
			int to = cursor;
			switch (Fl::event_key()) {
				case FL_Left: to--; break;
				case FL_Right: to++; break;
				case FL_Up: to = to >= cols() ? to - cols() : to; break;
				case FL_Down: to = to + cols() < static_cast<int>(shown_items.size()) ? to + cols() : to; break;
				case FL_Page_Up: to -= page; break;
				case FL_Page_Down: to += page; break;
				case FL_Home: to = 0; break;
				case FL_End: to = static_cast<int>(shown_items.size()) - 1; break;
				case FL_Enter:
				case FL_KP_Enter:
				case ' ':
					if (!picked.empty()) use(picked);
					return 1;
				default: return Fl_Table::handle(event);
			}
			select(std::max(0, to));
			return 1;
		}
		return Fl_Table::handle(event);
	}

	void draw() override {
		Fl_Table::draw();
		// a screen reader moves the selection without a key or a click
		int r1, c1, r2, c2;
		get_selection(r1, c1, r2, c2);
		if (r1 >= 0 && c1 >= 0 && cols() > 0 && r1 * cols() + c1 != cursor &&
		    r1 * cols() + c1 < static_cast<int>(shown_items.size()))
			Fl::add_timeout(0, [](void *p) {
				auto *g = static_cast<Grid *>(p);
				int top, left, bottom, right;
				g->get_selection(top, left, bottom, right);
				if (top >= 0 && left >= 0) select(top * g->cols() + left);
			}, this);
	}

	void draw_cell(TableContext context, int r, int c, int X, int Y, int W, int H) override {
		if (context != CONTEXT_CELL) return;
		const int index = r * cols() + c;
		const bool there = index < static_cast<int>(shown_items.size());
		const bool chosen = there && index == cursor;
		const Fl_Color back = chosen ? FL_SELECTION_COLOR : FL_BACKGROUND2_COLOR;
		fl_rectf(X, Y, W, H, back);
		if (!there) return;
		fl_color(FL_BACKGROUND_COLOR);
		fl_rect(X, Y, W, H);
		fl_color(fl_contrast(FL_FOREGROUND_COLOR, back));
		draw_char(with_tone(shown_items[static_cast<std::size_t>(index)]), GLYPH, X + 1, Y + 1, W - 2, H - 2);
		if (chosen && Fl::focus() == this) {
			fl_color(fl_contrast(FL_FOREGROUND_COLOR, back));
			fl_line_style(FL_DOT);
			fl_rect(X + 1, Y + 1, W - 2, H - 2);
			fl_line_style(0);
		}
	}
};

// Fl_Input takes F1..F12 on Wayland, and Down and Enter lead from the search to the grid
class Field : public Fl_Input {
public:
	using Fl_Input::Fl_Input;
	int handle(int event) override {
		if (event == FL_KEYBOARD && Fl::event_key() > FL_F && Fl::event_key() <= FL_F_Last) return 0;
		return Fl_Input::handle(event);
	}
};

// Down or Enter in the search leads to what was found; FLTK would move the focus elsewhere
class SearchField : public Field {
public:
	using Field::Field;
	Fl_Widget *results = nullptr;
	int handle(int event) override {
		const int key = Fl::event_key();
		if (event == FL_KEYBOARD && results && !shown_items.empty() &&
		    (key == FL_Down || key == FL_Enter || key == FL_KP_Enter)) {
			results->take_focus();
			results->redraw();
			return 1;
		}
		return Field::handle(event);
	}
};

edelib::Window *win;
SearchField *search;
Field *text;
Fl_Choice *font_choice, *tone_choice;
Fl_Hold_Browser *side;
Grid *grid;
Preview *preview;
Fl_Box *name_box, *codes_box, *note;
// the categories behind the lines of the side list: -1 recent, else an index of db
std::vector<int> side_categories;
int chosen_line = 1;

std::string format_one(const char *fmt, const std::string &a) {
	char out[1024];
	std::snprintf(out, sizeof(out), fmt, a.c_str());
	return out;
}

// FLTK reads '@' in a label as the start of a symbol
std::string literal(const std::string &s) {
	std::string out;
	for (char c : s) {
		out += c;
		if (c == '@') out += '@';
	}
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

void show_detail() {
	std::string name, codes;
	if (!picked.empty()) {
		name = db.name(picked);
		const std::string english = db.unicode_name(picked);
		if (name.empty()) name = _("Unnamed character");
		else if (!english.empty() && english != name) name += " (" + english + ")";
		codes = charmap::code_text(picked) + "\nUTF-8: " + charmap::bytes_text(picked) +
		        "\nHTML: " + charmap::html_text(picked);
	}
	name_box->copy_label(literal(name).c_str());
	codes_box->copy_label(codes.c_str());
	fl_accessible_name(preview, name.c_str());
	win->redraw();
}

void select(int index) {
	grid->set_cursor(index);
	picked = grid->cursor < 0 ? std::string()
	                           : with_tone(shown_items[static_cast<std::size_t>(grid->cursor)]);
	show_detail();
}

const char *cell_text(Fl_Table *, int r, int c) {
	static std::string out;
	const std::size_t index = static_cast<std::size_t>(r * grid->cols() + c);
	if (index >= shown_items.size()) return nullptr;
	const std::string ch = with_tone(shown_items[index]);
	out = db.name(ch) + " " + charmap::code_text(ch);
	return out.c_str();
}

void show_items(std::vector<std::string> items) {
	shown_items = std::move(items);
	grid->fill();
	grid->row_position(0);
	select(0);
}

void refill() {
	const std::string query = search->value();
	const charmap::Filter shown = can_draw;
	if (!query.empty()) {
		show_items(db.search(query, shown, MAX_FOUND));
		if (shown_items.empty()) say(_("Nothing found."));
		else if (shown_items.size() == MAX_FOUND) say(_("Too many results: write more."));
		else say("");
		return;
	}
	say(have_data ? "" : _("The names of the characters are missing: install unicode-data."));
	const int line = side->value() > 0 ? side->value() : chosen_line;
	if (line < 1 || line > static_cast<int>(side_categories.size())) return show_items({});
	const int cat = side_categories[static_cast<std::size_t>(line - 1)];
	if (cat < 0) return show_items(recent);
	show_items(db.items(db.categories()[static_cast<std::size_t>(cat)], shown));
}

void search_now(void *) { refill(); }

void search_cb(Fl_Widget *, void *) {
	Fl::remove_timeout(search_now);
	Fl::add_timeout(SEARCH_DELAY, search_now);
}

void side_cb(Fl_Widget *, void *) {
	if (side->value() < 1) {
		side->value(chosen_line);
		return;
	}
	chosen_line = side->value();
	Fl::remove_timeout(search_now);
	search->value("");
	refill();
}

void font_cb(Fl_Widget *, void *) {
	const int i = font_choice->value();
	if (i <= 0 || i > static_cast<int>(families.size())) {
		one_font.reset();
		font = FL_HELVETICA;
	} else {
		static std::string name;  // FLTK keeps the pointer
		// the comma ends the family for Pango, so that "Foo Bold" is not read as a style
		name = families[static_cast<std::size_t>(i - 1)] + ",";
		Fl::set_font(CHOSEN, name.c_str());
		one_font = coverage(families[static_cast<std::size_t>(i - 1)].c_str());
		font = CHOSEN;
	}
	refill();
	preview->redraw();
}

void tone_cb(Fl_Widget *, void *) {
	tone = tone_choice->value() - 1;
	select(grid->cursor);
}

void save_recent() {
	if (!charmap::write_recent(recent_file, recent)) say(_("Cannot save the recently used characters."));
}

void use(const std::string &ch) {
	if (ch.empty()) return;
	text->insert(ch.c_str(), static_cast<int>(ch.size()));
	charmap::add_recent(recent, ch, MAX_RECENT);
	save_recent();
}

void copy_string(const std::string &s) {
	Fl::copy(s.c_str(), static_cast<int>(s.size()), 1);
	say_briefly(format_one(_("Copied: %s"), s));
}

// the composed text, or the chosen character when there is none
void copy_cb(Fl_Widget *, void *) {
	if (text->size() > 0) {
		copy_string(text->value());
	} else if (!picked.empty()) {
		copy_string(picked);
		charmap::add_recent(recent, picked, MAX_RECENT);
		save_recent();
	}
}

void clear_cb(Fl_Widget *, void *) {
	text->value("");
	text->take_focus();
}

void close_cb(Fl_Widget *, void *) {
	// Escape empties the search before it closes the window
	if (Fl::event() == FL_SHORTCUT && Fl::event_key() == FL_Escape && search->size() > 0) {
		search->value("");
		refill();
		search->take_focus();
		return;
	}
	win->hide();
}

int shortcuts(int event) {
	if (event != FL_SHORTCUT || Fl::first_window() != win) return 0;
	const int key = Fl::event_key();
	if (Fl::event_state(FL_CTRL) && key == 'f') {
		search->take_focus();
		search->insert_position(search->size(), 0);
		return 1;
	}
	if (Fl::event_state(FL_CTRL) && key == 'c') {
		copy_cb(nullptr, nullptr);
		return 1;
	}
	return 0;
}

void fill_side() {
	side->clear();
	side_categories.clear();
	auto add = [](const std::string &label, int cat) {
		side->add(("@." + label).c_str());
		side_categories.push_back(cat);
	};
	add(_("Recently used"), -1);
	const auto &cats = db.categories();
	int first_block = 0;
	for (int i = 0; i < static_cast<int>(cats.size()); i++) {
		const auto &c = cats[static_cast<std::size_t>(i)];
		const bool group = c.emoji;
		if (!group && !first_block) first_block = static_cast<int>(side_categories.size()) + 1;
		std::string label = c.name;
		if (group)
			for (const char *g : GROUPS)
				if (c.name == g) label = _(g);
		add(label, i);
	}
	// the first list is what was used last time, else the Latin letters with accents
	chosen_line = 1;
	if (recent.empty() && first_block) {
		chosen_line = first_block;
		for (std::size_t i = 0; i < side_categories.size(); i++)
			if (side_categories[i] >= 0 &&
			    cats[static_cast<std::size_t>(side_categories[i])].name == "Latin-1 Supplement")
				chosen_line = static_cast<int>(i) + 1;
	}
	side->value(chosen_line);
}

void make_window() {
	win = new edelib::Window(WIN_W, WIN_H, _("Character map"));
	win->begin();

	auto *top = new Fl_Group(0, GAP, WIN_W, LINE);
	const int search_x = GAP + 70, tone_x = WIN_W - GAP - TONE_W, font_x = tone_x - GAP - FONT_W;
	search = new SearchField(search_x, GAP, font_x - search_x - FONT_LABEL_W, LINE, _("&Search:"));
	search->when(FL_WHEN_CHANGED);
	search->callback(search_cb);
	search->tooltip(_("Words of the name, a code such as U+20AC, or a character"));
	font_choice = new Fl_Choice(font_x, GAP, FONT_W, LINE, _("Font:"));
	tone_choice = new Fl_Choice(tone_x, GAP, TONE_W, LINE);
	fl_accessible_name(tone_choice, _("Skin tone"));
	tone_choice->tooltip(_("Skin tone"));
	for (const char *t : {N_("Default tone"), N_("Light"), N_("Medium-light"), N_("Medium"),
	                      N_("Medium-dark"), N_("Dark")})
		tone_choice->add(_(t));
	tone_choice->value(0);
	tone_choice->callback(tone_cb);
	top->resizable(search);
	top->end();

	font_choice->add(_("Any font"));
	for (const auto &f : families) {
		const int i = font_choice->add("-");
		font_choice->replace(i, f.c_str());  // as it is: add() would read '/' and '&'
	}
	font_choice->value(0);
	font_choice->callback(font_cb);

	const int body_y = 2 * GAP + LINE;
	const int detail_y = WIN_H - 3 * GAP - 2 * LINE - PREVIEW;
	const int body_h = detail_y - GAP - body_y;
	auto *body = new Fl_Group(0, body_y, WIN_W, body_h);
	side = new Fl_Hold_Browser(GAP, body_y, SIDE_W, body_h);
	side->callback(side_cb);
	fl_accessible_name(side, _("Categories"));
	grid = new Grid(2 * GAP + SIDE_W, body_y, WIN_W - 3 * GAP - SIDE_W, body_h);
	fl_accessible_name(grid, _("Characters"));
	fl_accessible_table(grid, cell_text);
	search->results = grid;
	body->resizable(grid);
	body->end();

	auto *bottom = new Fl_Group(0, detail_y, WIN_W, WIN_H - detail_y);
	preview = new Preview(GAP, detail_y, PREVIEW, PREVIEW);
	const int info_x = 2 * GAP + PREVIEW, info_w = WIN_W - info_x - GAP;
	name_box = new Fl_Box(info_x, detail_y, info_w, LINE);
	name_box->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
	name_box->labelfont(FL_HELVETICA_BOLD);
	codes_box = new Fl_Box(info_x, detail_y + LINE, info_w, PREVIEW - LINE);
	codes_box->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_CLIP);

	const int row_y = detail_y + PREVIEW + GAP;
	auto *close = new Fl_Button(WIN_W - GAP - BUTTON_W, row_y, BUTTON_W, LINE, _("C&lose"));
	close->callback(close_cb);
	auto *copy = new Fl_Button(close->x() - GAP - BUTTON_W, row_y, BUTTON_W, LINE, _("&Copy"));
	edelib::button_icon(copy, "edit-copy");
	copy->callback(copy_cb);
	auto *clear = new Fl_Button(copy->x() - GAP - BUTTON_W, row_y, BUTTON_W, LINE, _("C&lear"));
	edelib::button_icon(clear, "edit-clear");
	clear->callback(clear_cb);
	const int text_x = GAP + 120;
	text = new Field(text_x, row_y, clear->x() - GAP - text_x, LINE, _("&Text to copy:"));
	text->textsize(FL_NORMAL_SIZE + 2);
	note = new Fl_Box(GAP, row_y + LINE, WIN_W - 2 * GAP, LINE);
	note->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
	auto *stretch = new Fl_Box(text_x, detail_y, clear->x() - GAP - text_x, WIN_H - detail_y);
	bottom->resizable(stretch);
	bottom->end();

	win->resizable(body);
	win->size_range(640, 400);
	win->callback(close_cb);
	win->end();
	Fl::add_handler(shortcuts);
}

// "es_ES.UTF-8" gives "es_ES" and "es"
std::vector<std::string> languages() {
	const char *locale = std::setlocale(LC_MESSAGES, nullptr);
	std::string name = locale ? locale : "";
	name = name.substr(0, name.find_first_of(".@"));
	std::vector<std::string> out;
	if (name.empty() || name == "C" || name == "POSIX") return {"en"};
	out.push_back(name);
	if (const auto u = name.find('_'); u != std::string::npos) out.push_back(name.substr(0, u));
	return out;
}

}  // namespace

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-charmap");

	int first = 1;
	Fl::args(argc, argv, first);
	if (first < argc) {
		std::printf("%s", _("Usage: ede-charmap\n\nFind characters and emoji and copy them.\n"));
		return std::strcmp(argv[first], "--help") == 0 ? 0 : 1;
	}
	if (!edelib::single_instance("ede-charmap", argc, argv)) return 0;

	// other places for the data, for tests
	const char *unicode = std::getenv("EDE_UNICODE_DIR");
	const std::string dir = unicode && *unicode ? unicode : "/usr/share/unicode";
	have_data = db.load(dir, dir + "/cldr/common", languages());

	recent_file = edelib::user_data_dir() + "/ede/charmap-recent";
	recent = charmap::read_recent(recent_file, MAX_RECENT);
	any_font = coverage(nullptr);

	make_window();
	edelib::window_center_on_screen(win);
	win->show(argc, argv);
	fill_side();
	refill();
	search->take_focus();
	return Fl::run();
}
