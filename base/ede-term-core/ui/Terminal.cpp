// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Terminal.h"

#include <FL/Fl.H>
#include <FL/Fl_Menu_Item.H>
#include <FL/fl_draw.H>
#include <FL/fl_utf8.h>
#include <FL/platform.H>

#include <libintl.h>

#include <algorithm>
#include <cmath>
#include <deque>
#include <map>

namespace edeterm {

namespace {

// The widget is used by programs with a catalogue of their own: its texts are in ours
const char *tr(const char *text) {
	static const bool bound = bindtextdomain("ede-term-core", EDE_TERM_LOCALE_DIR) &&
	                          bind_textdomain_codeset("ede-term-core", "UTF-8");
	return bound ? dgettext("ede-term-core", text) : text;
}

constexpr int PAD = 3, BAR = 14;
constexpr double FRAME = 1.0 / 60, SIZE_WAIT = 0.08, POLL = 0.1;
constexpr size_t MAX_PENDING = 4 << 20;  // input not taken yet

// FLTK keeps the pointer to a font name: the names live as long as the program. Four faces for
// each family (plain, bold, italic, both), in numbers far from those of other users.
Fl_Font font_of(const std::string &family) {
	static std::map<std::string, Fl_Font> faces;
	static std::deque<std::string> names;
	auto it = faces.find(family);
	if (it != faces.end()) return it->second;
	const Fl_Font base = FL_FREE_FONT + 4000 + int(faces.size()) * 4;
	const char *styles[] = {"", " Bold", " Italic", " Bold Italic"};
	for (int i = 0; i < 4; i++) {
		names.push_back(family + styles[i]);
		Fl::set_font(base + i, names.back().c_str());
	}
	return faces[family] = base;
}

bool word_char(char32_t c) {
	if (c > 127) return c != 0x3000 && !(c >= 0x2500 && c <= 0x259f);
	return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
	       std::string_view("_-./~:@%+=?&#").find(char(c)) != std::string_view::npos;
}

Fl_Color fl_rgb(uint32_t c) {
	// pure black is color 0 for FLTK, which is FL_FOREGROUND_COLOR
	if (!c) return FL_BLACK;
	return fl_rgb_color(uchar(c >> 16), uchar(c >> 8), uchar(c));
}

}  // namespace

Terminal::Terminal(int X, int Y, int W, int H)
	: Fl_Group(X, Y, W, H), screen_(24, 80, Settings().scrollback) {
	bar_ = new Fl_Scrollbar(X + W - BAR, Y, BAR, H);
	bar_->type(FL_VERTICAL);
	bar_->linesize(3);
	bar_->visible_focus(0);
	bar_->callback(scroll_cb, this);
	end();
	resizable(nullptr);
	box(FL_NO_BOX);

	screen_.on_output = [this](std::string_view s) { send(std::string(s)); };
	apply_settings(load_settings());
}

Terminal::~Terminal() {
	on_exit = nullptr;
	on_title = nullptr;
	stop();
	for (auto cb : {poll_cb, draw_cb, size_cb, drag_cb}) Fl::remove_timeout(cb, this);
}

bool Terminal::start(const std::vector<std::string> &argv, const std::string &cwd) {
	stop();
	screen_.reset();
	clear_selection();
	view_ = -1;
	measure();
	apply_size();
	std::string error;
	if (!pty_.start(argv, cwd, screen_.rows(), screen_.cols(), error)) {
		const std::string message = std::string(tr("Can't start a terminal: ")) + error + "\r\n";
		print(message);
		return false;
	}
	running_ = true;
	Fl::add_fd(pty_.fd(), FL_READ, read_cb, this);
	Fl::add_timeout(POLL, poll_cb, this);
	changed();
	return true;
}

void Terminal::stop() {
	if (!running_) return;
	running_ = false;
	Fl::remove_fd(pty_.fd());
	Fl::remove_timeout(poll_cb, this);
	writing_ = false;
	pending_.clear();
	pty_.close();
}

void Terminal::finish(int status) {
	if (!running_) return;
	// what it wrote before ending; a program left behind may keep writing: not for ever
	for (int i = 0; i < 64 && read_some(); i++) {
	}
	stop();
	changed();
	if (on_exit) on_exit(status);  // last: it may ask to destroy the widget
}

void Terminal::poll_cb(void *data) {
	auto *self = static_cast<Terminal *>(data);
	const auto status = self->pty_.wait();
	if (status) {
		self->finish(*status);
		return;
	}
	Fl::repeat_timeout(POLL, poll_cb, data);
}

bool Terminal::read_some() {
	char data[16384];
	const long n = pty_.read(data, sizeof data);
	if (n <= 0) return false;
	screen_.write(data, size_t(n));
	return true;
}

void Terminal::read_cb(int fd, void *data) {
	auto *self = static_cast<Terminal *>(data);
	// a bounded amount each time, so that the window stays alive under a flood
	for (int i = 0; i < 8; i++) {
		char buf[16384];
		const long n = self->pty_.read(buf, sizeof buf);
		if (n < 0) Fl::remove_fd(fd);  // closed: poll_cb collects the process
		if (n <= 0) break;
		self->screen_.write(buf, size_t(n));
	}
	self->changed();
	if (self->screen_.title() != self->seen_title_) {
		self->seen_title_ = self->screen_.title();
		if (self->on_title) self->on_title();
	}
}

void Terminal::send(const std::string &bytes) {
	if (!running_ || pending_.size() + bytes.size() > MAX_PENDING) return;
	pending_ += bytes;
	flush();
}

void Terminal::flush() {
	while (!pending_.empty()) {
		const long n = pty_.write(pending_.data(), pending_.size());
		if (n < 0) pending_.clear();
		if (n <= 0) break;
		pending_.erase(0, size_t(n));
	}
	const bool more = !pending_.empty();
	if (more == writing_) return;
	writing_ = more;
	if (more) Fl::add_fd(pty_.fd(), FL_WRITE, write_cb, this);
	else Fl::remove_fd(pty_.fd(), FL_WRITE);
}

void Terminal::write_cb(int, void *data) { static_cast<Terminal *>(data)->flush(); }

void Terminal::print(const std::string &text) {
	screen_.write(text.data(), text.size());
	changed();
}

void Terminal::size_for(int cols, int rows, int &width, int &height) const {
	width = int(std::ceil(cols * cell_w_)) + BAR + 2 * PAD;
	height = rows * cell_h_ + 2 * PAD;
}

std::string Terminal::title() const {
	return !screen_.title().empty() ? screen_.title() : foreground();
}

void Terminal::apply_settings(const Settings &s) {
	settings_ = s;
	scheme_ = find_scheme(s.scheme);
	font_size_ = std::clamp(s.font_size, Settings::MIN_SIZE, Settings::MAX_SIZE);
	face_ = font_of(s.font);
	screen_.set_history_limit(s.scrollback);
	measure();
	apply_size();
	changed();
}

void Terminal::zoom(int step) {
	font_size_ = step ? std::clamp(font_size_ + step, Settings::MIN_SIZE, Settings::MAX_SIZE)
	                  : settings_.font_size;
	measure();
	apply_size();
	changed();
}

// The cell of the current font. Needs the display, as any FLTK measure.
void Terminal::measure() {
	fl_open_display();
	fl_font(face_, font_size_);
	cell_w_ = std::max(1.0, fl_width("MMMMMMMMMMMMMMMMMMMM") / 20);
	cell_h_ = std::max(1, fl_height());
	ascent_ = cell_h_ - fl_descent();
}

void Terminal::apply_size() {
	Fl::remove_timeout(size_cb, this);
	const int cols = int((w() - BAR - 2 * PAD) / cell_w_), rows = (h() - 2 * PAD) / cell_h_;
	const int old_rows = screen_.rows(), old_cols = screen_.cols();
	screen_.resize(rows, cols, running_ && pty_.at_prompt());
	if (old_rows != screen_.rows() || old_cols != screen_.cols()) {
		// the lines have new numbers: what was selected or looked at is not there any more
		clear_selection();
		view_ = -1;
		pty_.resize(screen_.rows(), screen_.cols());
	}
	changed();
}

// One new size once the window stops moving: each one makes the program draw again
void Terminal::size_cb(void *data) { static_cast<Terminal *>(data)->apply_size(); }

void Terminal::resize(int X, int Y, int W, int H) {
	const bool same = W == w() && H == h();
	Fl_Widget::resize(X, Y, W, H);
	bar_->resize(X + W - BAR, Y, BAR, H);
	if (same) return;
	Fl::remove_timeout(size_cb, this);
	if (running_) Fl::add_timeout(SIZE_WAIT, size_cb, this);
	else apply_size();
}

void Terminal::changed() {
	if (draw_waiting_) return;
	draw_waiting_ = true;
	Fl::add_timeout(FRAME, draw_cb, this);
}

void Terminal::draw_cb(void *data) {
	auto *self = static_cast<Terminal *>(data);
	self->draw_waiting_ = false;
	self->update_scrollbar();
	self->redraw();
}

long long Terminal::view_top() const {
	if (view_ < 0 || screen_.alt_screen()) return screen_.top_line();
	return std::clamp(view_, screen_.first_line(), screen_.top_line());
}

void Terminal::update_scrollbar() {
	const int history = screen_.alt_screen() ? 0 : int(screen_.top_line() - screen_.first_line());
	const int top = history ? int(view_top() - screen_.first_line()) : 0;
	bar_->value(top, screen_.rows(), 0, history + screen_.rows());
}

void Terminal::scroll_by(long long lines) {
	const long long top = std::max(view_top() + lines, screen_.first_line());
	view_ = top >= screen_.top_line() ? -1 : top;
	changed();
}

void Terminal::scroll_cb(Fl_Widget *, void *data) {
	auto *self = static_cast<Terminal *>(data);
	self->scroll_by(self->screen_.first_line() + self->bar_->value() - self->view_top());
}

uint32_t Terminal::rgb(const Color &c, uint32_t fallback) const {
	if (c.kind == Color::Indexed) return scheme_.indexed(c.value);
	return c.kind == Color::Rgb ? c.value : fallback;
}

void Terminal::draw() {
	fl_push_clip(x(), y(), w(), h());
	uint32_t back = scheme_.background, fore = scheme_.foreground;
	if (screen_.reverse_screen()) std::swap(back, fore);
	fl_color(fl_rgb(back));
	fl_rectf(x(), y(), w() - BAR, h());

	const long long top = view_top();
	const Pos a = std::min(anchor_, head_), b = std::max(anchor_, head_);
	const int cols = screen_.cols(), x0 = x() + PAD;
	auto left = [&](int col) { return x0 + int(std::lround(col * cell_w_)); };
	const bool focused = Fl::focus() == this;

	for (int row = 0; row < screen_.rows(); row++) {
		const long long n = top + row;
		const Line &line = screen_.line(n);
		const int y0 = y() + PAD + row * cell_h_;
		const bool cursor_row = screen_.cursor_visible() && n == screen_.top_line() + screen_.cursor_row();

		struct Look {
			uint32_t fg, bg;
			uint8_t attrs;
		};
		auto look = [&](int col) {
			static const Cell empty;
			const Cell &c = col < int(line.cells.size()) ? line.cells[col] : empty;
			Color fg = c.fg;
			if ((c.attrs & Bold) && fg.kind == Color::Indexed && fg.value < 8) fg.value += 8;
			Look l{rgb(fg, fore), rgb(c.bg, back), c.attrs};
			if (c.attrs & Reverse) std::swap(l.fg, l.bg);
			const Pos p{n, col};
			if (p >= a && p < b) l.bg = scheme_.selection;
			if (cursor_row && col == screen_.cursor_col() && focused &&
			    screen_.cursor_shape() == VTERM_PROP_CURSORSHAPE_BLOCK) {
				l.fg = l.bg;
				l.bg = scheme_.cursor;
			}
			return l;
		};

		// backgrounds, a run of one colour at a time
		for (int col = 0; col < cols;) {
			const uint32_t bg = look(col).bg;
			int end = col + 1;
			while (end < cols && look(end).bg == bg) end++;
			if (bg != back) {
				fl_color(fl_rgb(bg));
				fl_rectf(left(col), y0, left(end) - left(col), cell_h_);
			}
			col = end;
		}

		// the text: plain ASCII in runs, anything else in its own cell
		const int size = std::min(cols, int(line.cells.size()));
		for (int col = 0; col < size;) {
			const Cell &cell = line.cells[col];
			const Look l = look(col);
			std::string text;
			int end = col + 1;
			const bool hidden = (l.attrs & Conceal) || cell.width == 0;
			if (!hidden) append_utf8(text, cell.ch ? cell.ch : U' ');
			for (char32_t m : cell.combining)
				if (m && !hidden) append_utf8(text, m);
			if (!hidden && cell.ch < 127 && !cell.combining[0]) {
				for (; end < size; end++) {
					const Cell &next = line.cells[end];
					const Look o = look(end);
					if (next.ch >= 127 || next.combining[0] || next.width != 1 || o.fg != l.fg ||
					    o.attrs != l.attrs)
						break;
					text += next.ch ? char(next.ch) : ' ';
				}
			}
			const int width = left(end + (cell.width == 2)) - left(col);
			const bool lines = l.attrs & (Underline | Strike);
			if (!hidden && (lines || text.find_first_not_of(' ') != std::string::npos)) {
				fl_color(fl_rgb(l.fg));
				fl_font(face_ + ((l.attrs & Bold) ? 1 : 0) + ((l.attrs & Italic) ? 2 : 0), font_size_);
				fl_draw(text.data(), int(text.size()), left(col), y0 + ascent_);
				if (l.attrs & Underline) fl_xyline(left(col), y0 + ascent_ + 2, left(col) + width - 1);
				if (l.attrs & Strike) fl_xyline(left(col), y0 + cell_h_ / 2, left(col) + width - 1);
			}
			col = end;
		}

		if (cursor_row && screen_.cursor_col() < cols) {
			const int cx = left(screen_.cursor_col()), cw = std::max(1, int(cell_w_));
			fl_color(fl_rgb(scheme_.cursor));
			if (!focused) fl_rect(cx, y0, cw, cell_h_);
			else if (screen_.cursor_shape() == VTERM_PROP_CURSORSHAPE_UNDERLINE)
				fl_rectf(cx, y0 + cell_h_ - 2, cw, 2);
			else if (screen_.cursor_shape() == VTERM_PROP_CURSORSHAPE_BAR_LEFT)
				fl_rectf(cx, y0, 2, cell_h_);
		}
	}
	draw_child(*bar_);
	fl_pop_clip();
}

void Terminal::clear_selection() {
	if (has_selection()) changed();
	anchor_ = head_ = Pos{};
}

void Terminal::copy() {
	if (!has_selection()) return;
	const std::string s = screen_.text(std::min(anchor_, head_), std::max(anchor_, head_));
	Fl::copy(s.data(), int(s.size()), 1);
}

void Terminal::paste() { Fl::paste(*this, 1); }

void Terminal::select_all() {
	anchor_ = {screen_.first_line(), 0};
	head_ = {screen_.end_line() - 1, screen_.cols()};
	changed();
}

void Terminal::clear_scrollback() {
	static const char erase[] = "\033[3J";
	screen_.write(erase, sizeof erase - 1);
	clear_selection();
	view_ = -1;
	changed();
}

Pos Terminal::pos_at(int px, int py, bool half) const {
	const int row = std::clamp((py - y() - PAD) / cell_h_, 0, screen_.rows() - 1);
	const double col = (px - x() - PAD) / cell_w_ + (half ? 0.5 : 0);
	return {view_top() + row, std::clamp(int(col), 0, screen_.cols())};
}

// The word around p: anchor_ and pivot_end_ are its ends
void Terminal::select_word(Pos p) {
	const Line &line = screen_.line(p.line);
	const int size = int(line.cells.size());
	auto is_word = [&](int c) {
		return c >= 0 && c < size && (line.cells[c].width == 0 || word_char(line.cells[c].ch));
	};
	int a = p.col, b = p.col + 1;
	if (is_word(p.col)) {
		while (is_word(a - 1)) a--;
		while (is_word(b)) b++;
	}
	anchor_ = {p.line, a};
	head_ = {p.line, b};
}

void Terminal::drag_cb(void *data) {
	auto *self = static_cast<Terminal *>(data);
	if (!self->selecting_ || !Fl::event_buttons()) return;
	const int py = Fl::event_y();
	if (py < self->y() || py >= self->y() + self->h()) {
		self->scroll_by(py < self->y() ? -2 : 2);
		self->mouse_event(FL_DRAG);
	}
	Fl::repeat_timeout(0.05, drag_cb, data);
}

void Terminal::context_menu() {
	const int sel = has_selection() ? 0 : FL_MENU_INACTIVE;
	const Fl_Menu_Item items[] = {
		{tr("Copy"), FL_CTRL + FL_SHIFT + 'c', nullptr, (void *)1, sel},
		{tr("Paste"), FL_CTRL + 'v', nullptr, (void *)2},
		{tr("Select all"), 0, nullptr, (void *)3, FL_MENU_DIVIDER},
		{tr("Clear the scrollback"), 0, nullptr, (void *)4},
		{nullptr}};
	const Fl_Menu_Item *picked = items->popup(Fl::event_x(), Fl::event_y());
	if (!picked) return;
	switch (fl_intptr_t(picked->user_data())) {
		case 1: copy(); break;
		case 2: paste(); break;
		case 3: select_all(); break;
		case 4: clear_scrollback(); break;
	}
}

int Terminal::mouse_event(int event) {
	const int button = Fl::event_button();
	const bool shift = Fl::event_state(FL_SHIFT);
	const int mods = (shift ? VTERM_MOD_SHIFT : 0) | (Fl::event_state(FL_ALT) ? VTERM_MOD_ALT : 0) |
	                 (Fl::event_state(FL_CTRL) ? VTERM_MOD_CTRL : 0);
	const Pos cell = pos_at(Fl::event_x(), Fl::event_y(), false);
	const int row = int(cell.line - view_top()), col = std::min(cell.col, screen_.cols() - 1);
	// a program that asked for the mouse gets it; with Shift it is ours
	const bool theirs = screen_.mouse_mode() != VTERM_PROP_MOUSE_NONE && !shift && view_ < 0 && running_;

	if (event == FL_MOUSEWHEEL) {
		const int dy = Fl::event_dy();
		if (!dy) return 0;
		if (theirs) {
			screen_.mouse_move(row, col, VTermModifier(mods));
			screen_.mouse_button(dy < 0 ? 4 : 5, true, VTermModifier(mods));
		} else if (screen_.alt_screen()) {
			for (int i = 0; i < 3; i++) screen_.key(dy < 0 ? VTERM_KEY_UP : VTERM_KEY_DOWN, VTERM_MOD_NONE);
		} else {
			scroll_by(3 * dy);
		}
		return 1;
	}
	if (theirs && !selecting_) {
		screen_.mouse_move(row, col, VTermModifier(mods));
		if ((event == FL_PUSH || event == FL_RELEASE) && button >= 1 && button <= 3)
			screen_.mouse_button(button, event == FL_PUSH, VTermModifier(mods));
		return 1;
	}

	if (event == FL_PUSH && button == FL_MIDDLE_MOUSE) {
		Fl::paste(*this, 0);
	} else if (event == FL_PUSH && button == FL_RIGHT_MOUSE) {
		context_menu();
	} else if (event == FL_PUSH && button == FL_LEFT_MOUSE) {
		click_unit_ = Fl::event_clicks() % 3;
		selecting_ = true;
		if (click_unit_ == 1) {
			select_word(cell);
			pivot_end_ = head_;
		} else if (click_unit_ == 2) {
			anchor_ = {cell.line, 0};
			head_ = pivot_end_ = {cell.line, screen_.cols()};
		} else if (shift && has_selection()) {
			head_ = pos_at(Fl::event_x(), Fl::event_y(), true);
		} else {
			anchor_ = head_ = pivot_end_ = pos_at(Fl::event_x(), Fl::event_y(), true);
		}
		changed();
		Fl::remove_timeout(drag_cb, this);
		Fl::add_timeout(0.05, drag_cb, this);
	} else if (event == FL_DRAG && selecting_) {
		if (click_unit_ == 0) {
			head_ = pos_at(Fl::event_x(), Fl::event_y(), true);
		} else {
			// whole words or lines, on either side of the first one
			if (anchor_ == pivot_end_) std::swap(anchor_, head_);
			const Pos first = std::min(anchor_, pivot_end_), last = std::max(anchor_, pivot_end_);
			Pos from = {cell.line, click_unit_ == 1 ? cell.col : 0};
			Pos to = {cell.line, click_unit_ == 1 ? cell.col + 1 : screen_.cols()};
			anchor_ = first;
			head_ = last;
			if (from < first) {
				anchor_ = from;
				pivot_end_ = last;
			} else if (to > last) {
				head_ = to;
				pivot_end_ = first;
			}
		}
		changed();
	} else if (event == FL_RELEASE && selecting_) {
		selecting_ = false;
		Fl::remove_timeout(drag_cb, this);
		if (has_selection()) {
			const std::string s = screen_.text(std::min(anchor_, head_), std::max(anchor_, head_));
			Fl::copy(s.data(), int(s.size()), 0);  // the primary selection
		}
	}
	return 1;
}

int Terminal::key_event() {
	const int key = Fl::event_key();
	const bool ctrl = Fl::event_state(FL_CTRL), shift = Fl::event_state(FL_SHIFT),
	           alt = Fl::event_state(FL_ALT), meta = Fl::event_state(FL_META);
	if (meta) return 0;
	// the size of the letters
	if (ctrl && !alt) {
		if (key == '+' || key == '=' || key == FL_KP + '+') return zoom(1), 1;
		if (key == '-' || key == FL_KP + '-') return zoom(-1), 1;
		if (key == '0' || key == FL_KP + '0') return zoom(0), 1;
	}
	if (ctrl && shift) {
		if (key == 'c') return copy(), 1;
		if (key == 'v') return paste(), 1;
		return 0;  // for the window
	}
	if (ctrl && (key == FL_Tab || key == FL_Page_Up || key == FL_Page_Down)) return 0;
	if (ctrl && !alt && key == 'c' && has_selection()) {
		copy();
		clear_selection();
		return 1;
	}
	if (ctrl && !alt && key == 'v') return paste(), 1;
	if (key == FL_Insert && (ctrl || shift) && !alt) {
		if (ctrl) copy();
		else paste();
		return 1;
	}
	if (shift && !ctrl && !screen_.alt_screen() && (key == FL_Page_Up || key == FL_Page_Down)) {
		scroll_by((key == FL_Page_Up ? -1 : 1) * std::max(1, screen_.rows() - 1));
		return 1;
	}

	const int mods = (shift ? VTERM_MOD_SHIFT : 0) | (alt ? VTERM_MOD_ALT : 0) |
	                 (ctrl ? VTERM_MOD_CTRL : 0);
	VTermKey special = VTERM_KEY_NONE;
	switch (key) {
		case FL_Enter: special = VTERM_KEY_ENTER; break;
		case FL_KP_Enter: special = VTERM_KEY_ENTER; break;
		case FL_BackSpace: special = VTERM_KEY_BACKSPACE; break;
		case FL_Tab: special = VTERM_KEY_TAB; break;
		case 0xfe20: special = VTERM_KEY_TAB; break;  // Shift+Tab (ISO_Left_Tab)
		case FL_Escape: special = VTERM_KEY_ESCAPE; break;
		case FL_Up: special = VTERM_KEY_UP; break;
		case FL_Down: special = VTERM_KEY_DOWN; break;
		case FL_Left: special = VTERM_KEY_LEFT; break;
		case FL_Right: special = VTERM_KEY_RIGHT; break;
		case FL_Insert: special = VTERM_KEY_INS; break;
		case FL_Delete: special = VTERM_KEY_DEL; break;
		case FL_Home: special = VTERM_KEY_HOME; break;
		case FL_End: special = VTERM_KEY_END; break;
		case FL_Page_Up: special = VTERM_KEY_PAGEUP; break;
		case FL_Page_Down: special = VTERM_KEY_PAGEDOWN; break;
		default:
			if (key > FL_F && key <= FL_F + 12) special = VTermKey(VTERM_KEY_FUNCTION(key - FL_F));
	}
	const std::string typed(Fl::event_text(), size_t(Fl::event_length()));
	if (special != VTERM_KEY_NONE) {
		screen_.key(special, VTermModifier(mods));
	} else if (ctrl) {
		// the control characters, as every terminal sends them (libvterm would send CSI u)
		int c = -1;
		if (typed.size() == 1 && (unsigned char)typed[0] < 0x20) c = typed[0];
		else if (key >= 'a' && key <= 'z') c = key - 'a' + 1;
		else if (key == ' ' || key == '2' || key == '@') c = 0;
		else if (key >= '[' && key <= ']') c = key - '[' + 27;
		else if (key == '6' || key == '^') c = 30;
		else if (key == '/' || key == '_' || key == '7') c = 31;
		if (c < 0) return 0;
		send((alt ? std::string("\033") : std::string()) + char(c));
	} else if (alt) {
		if (!typed.empty()) send("\033" + typed);
		else if (key > ' ' && key < 127) send(std::string("\033") + char(key));
		else return 0;
	} else {
		int del = 0;
		if (!Fl::compose(del) && typed.empty()) return 0;
		if (Fl::compose_state) return 1;  // a dead key waits for its letter
		const std::string done(Fl::event_text(), size_t(Fl::event_length()));
		if (done.empty()) return 0;
		send(done);
	}
	clear_selection();
	scroll_to_end();
	return 1;
}

int Terminal::handle(int event) {
	const bool on_bar = Fl::event_inside(bar_);
	switch (event) {
		case FL_PUSH:
			take_focus();
			if (on_bar) return Fl_Group::handle(event);
			return mouse_event(event);
		case FL_DRAG:
		case FL_RELEASE:
			if (Fl::pushed() == bar_) return Fl_Group::handle(event);
			return mouse_event(event);
		case FL_MOVE:
			if (!on_bar && screen_.mouse_mode() == VTERM_PROP_MOUSE_MOVE) mouse_event(event);
			return Fl_Group::handle(event), 1;
		case FL_ENTER:
		case FL_LEAVE:
			return Fl_Group::handle(event), 1;
		case FL_MOUSEWHEEL:
			return mouse_event(event);
		case FL_FOCUS:
		case FL_UNFOCUS:
			screen_.focus(event == FL_FOCUS);
			changed();
			return 1;
		case FL_KEYBOARD:
			return key_event();
		case FL_PASTE:
			if (running_) {
				screen_.paste({Fl::event_text(), size_t(Fl::event_length())});
				scroll_to_end();
			}
			return 1;
		default:
			return Fl_Group::handle(event);
	}
}

std::vector<std::string> monospace_families() {
	static std::vector<std::string> families;
	if (!families.empty()) return families;
	fl_open_display();
	const Fl_Font count = Fl::set_fonts("*");
	for (Fl_Font f = FL_FREE_FONT; f < count; f++) {
		int attributes = 0;
		const char *name = Fl::get_font_name(f, &attributes);
		if (!name || attributes || !fl_utf_strncasecmp(name, "monospace", 10)) continue;
		fl_font(f, 20);
		if (std::fabs(fl_width("iiiiiiiiii") - fl_width("WWWWWWWWWW")) < 0.5) families.emplace_back(name);
	}
	std::ranges::sort(families);
	families.erase(std::ranges::unique(families).begin(), families.end());
	return families;
}

}  // namespace edeterm
