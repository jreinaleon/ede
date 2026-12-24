// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Screen.h"

#include <algorithm>
#include <cstdlib>

namespace edeterm {

namespace {

constexpr size_t MAX_TITLE = 512;

Color to_color(const VTermColor &c) {
	if (VTERM_COLOR_IS_DEFAULT_FG(&c) || VTERM_COLOR_IS_DEFAULT_BG(&c)) return {};
	if (VTERM_COLOR_IS_INDEXED(&c)) return {Color::Indexed, c.indexed.idx};
	return {Color::Rgb, uint32_t(c.rgb.red) << 16 | uint32_t(c.rgb.green) << 8 | c.rgb.blue};
}

Line blank_line(int cols) { return {std::vector<Cell>(cols), false}; }

void trim(std::vector<Cell> &cells) {
	while (!cells.empty() && cells.back().blank()) cells.pop_back();
}

}  // namespace

void append_utf8(std::string &out, char32_t c) {
	if (c < 0x80) {
		out += char(c);
	} else if (c < 0x800) {
		out += char(0xc0 | c >> 6);
		out += char(0x80 | (c & 0x3f));
	} else if (c < 0x10000) {
		out += char(0xe0 | c >> 12);
		out += char(0x80 | ((c >> 6) & 0x3f));
		out += char(0x80 | (c & 0x3f));
	} else if (c < 0x110000) {
		out += char(0xf0 | c >> 18);
		out += char(0x80 | ((c >> 12) & 0x3f));
		out += char(0x80 | ((c >> 6) & 0x3f));
		out += char(0x80 | (c & 0x3f));
	}
}

Screen::Screen(int rows, int cols, int history_limit)
	: rows_(std::clamp(rows, MIN_ROWS, MAX_SIDE)), cols_(std::clamp(cols, MIN_COLS, MAX_SIDE)),
	  history_limit_(std::max(history_limit, 0)) {
	primary_.assign(rows_, blank_line(cols_));
	other_ = primary_;
	// born with the most rows: its line information is then as long as any later size needs,
	// also for what libvterm 0.3 leaves pointing below a screen made shorter
	vt_ = vterm_new(MAX_SIDE, cols_);
	if (!vt_) std::abort();
	vterm_set_utf8(vt_, 1);
	vterm_output_set_callback(vt_, [](const char *s, size_t len, void *data) {
		auto *self = static_cast<Screen *>(data);
		if (self->on_output) self->on_output({s, len});
	}, this);
	static const VTermStateCallbacks callbacks = {
		cb_putglyph, cb_movecursor, cb_scrollrect, nullptr, cb_erase, cb_initpen,
		cb_setpenattr, cb_settermprop, cb_bell, cb_resize, nullptr, cb_sb_clear};
	state_ = vterm_obtain_state(vt_);
	vterm_state_set_callbacks(state_, &callbacks, this);
	vterm_state_reset(state_, 1);
	const int wanted = rows_;
	rows_ = MAX_SIDE;
	primary_.assign(rows_, blank_line(cols_));
	other_ = primary_;
	cursor_ = {0, 0};
	resize(wanted, cols_);
	history_.clear();
	dropped_ = 0;
}

Screen::~Screen() { vterm_free(vt_); }

// libvterm 0.3 never returns from "repeat the last character" (CSI n b) when that character has
// no width: nothing printed yet, or a control code written in UTF-8. Any file shown with cat
// could freeze the window, so such a sequence is made into one that does nothing.
void Screen::write(const char *data, size_t len) {
	size_t from = 0;
	for (size_t i = 0; i < len; i++) {
		const unsigned char c = data[i];
		if (c == 0x1b) {
			scan_ = Scan::Escape;
		} else if (c == 0x18 || c == 0x1a) {
			scan_ = Scan::Text;
		} else if (c < 0x20 || c == 0x7f) {
			// controls are obeyed in the middle of a sequence, which goes on
		} else if (scan_ == Scan::Escape) {
			scan_ = c == '[' ? Scan::Params : Scan::Text;
		} else if (scan_ == Scan::Params || scan_ == Scan::Other) {
			if (c >= 0x40 && c <= 0x7e) {
				if (c == 'b' && scan_ == Scan::Params) {
					vterm_input_write(vt_, data + from, i - from);  // now last_width_ is true
					from = i;
					if (last_width_ <= 0) {
						vterm_input_write(vt_, "y", 1);
						from = i + 1;
					}
				}
				scan_ = Scan::Text;
			} else if (!(c >= '0' && c <= '9') && c != ';' && c != ':') {
				scan_ = Scan::Other;  // with a prefix or an intermediate it is another sequence
			}
		}
	}
	vterm_input_write(vt_, data + from, len - from);
	if (scan_ == Scan::Text && (cursor_.row >= rows_ || cursor_.col >= cols_)) {
		const std::string back = "\x1b[" + std::to_string(std::min(cursor_.row + 1, rows_)) + ";" +
		                         std::to_string(std::min(cursor_.col + 1, cols_)) + "H";
		vterm_input_write(vt_, back.data(), back.size());
	}
}

void Screen::reset() {
	history_.clear();
	primary_.assign(rows_, blank_line(cols_));
	other_ = primary_;
	alt_ = reverse_ = false;
	mouse_ = VTERM_PROP_MOUSE_NONE;
	title_.clear();
	vterm_state_reset(state_, 1);
}

void Screen::resize(int rows, int cols, bool prompt_redraws) {
	rows = std::clamp(rows, MIN_ROWS, MAX_SIDE);
	cols = std::clamp(cols, MIN_COLS, MAX_SIDE);
	if (rows == rows_ && cols == cols_) return;
	prompt_redraws_ = prompt_redraws && cols != cols_;
	vterm_set_size(vt_, rows, cols);
	prompt_redraws_ = false;
	// libvterm keeps a scroll region that may now be outside the screen, and crashes on the
	// next line feed: it is dropped, as xterm does. CAN first: we may be inside a sequence.
	const std::string reset = "\x18\x1b[?69l\x1b[r\x1b[" + std::to_string(cursor_.row + 1) + ";" +
	                          std::to_string(cursor_.col + 1) + "H";
	vterm_input_write(vt_, reset.data(), reset.size());
	scan_ = Scan::Text;
}

void Screen::set_history_limit(int lines) {
	history_limit_ = std::max(lines, 0);
	trim_history();
}

void Screen::push_history(Line line) {
	trim(line.cells);
	line.cells.shrink_to_fit();
	history_.push_back(std::move(line));
	trim_history();
}

void Screen::trim_history() {
	while (history_.size() > size_t(history_limit_)) {
		history_.pop_front();
		dropped_++;
		if (!history_.empty()) history_.front().wrapped = false;
	}
}

const Line &Screen::line(long long n) const {
	static const Line none;
	if (n < dropped_ || n >= end_line()) return none;
	if (n < top_line()) return history_[n - dropped_];
	return grid()[n - top_line()];
}

std::string Screen::text(Pos from, Pos to) const {
	std::string out;
	from = std::max(from, Pos{first_line(), 0});
	for (long long n = from.line; n <= to.line && n < end_line(); n++) {
		const Line &l = line(n);
		const int size = int(l.cells.size());
		const int a = n == from.line ? from.col : 0;
		const int b = std::min(n == to.line ? to.col : size, size);
		if (n > from.line && !l.wrapped) out += '\n';
		const bool goes_on = n < to.line && n + 1 < end_line() && line(n + 1).wrapped;
		std::string part;
		for (int c = a; c < b; c++) {
			const Cell &cell = l.cells[c];
			if (cell.width == 0) continue;
			append_utf8(part, cell.ch ? cell.ch : U' ');
			for (char32_t m : cell.combining)
				if (m) append_utf8(part, m);
		}
		if (!goes_on)
			while (!part.empty() && part.back() == ' ') part.pop_back();
		out += part;
	}
	return out;
}

std::string Screen::all_text() const {
	std::string out = text({first_line(), 0}, {end_line() - 1, cols_});
	while (!out.empty() && out.back() == '\n') out.pop_back();
	return out;
}

void Screen::paste(std::string_view text) {
	std::string clean;
	clean.reserve(text.size());
	// no control characters: a pasted text must not end the bracketed paste or send keys
	for (size_t i = 0; i < text.size(); i++) {
		const unsigned char c = text[i];
		if (c == '\n') {
			if (i == 0 || text[i - 1] != '\r') clean += '\r';
		} else if (c == 0xc2 && i + 1 < text.size() && (unsigned char)text[i + 1] < 0xa0) {
			i++;  // C1 controls
		} else if ((c >= 0x20 && c != 0x7f) || c == '\t' || c == '\r') {
			clean += char(c);
		}
	}
	vterm_keyboard_start_paste(vt_);
	if (on_output && !clean.empty()) on_output(clean);
	vterm_keyboard_end_paste(vt_);
}

void Screen::focus(bool in) {
	if (in) vterm_state_focus_in(state_);
	else vterm_state_focus_out(state_);
}

int Screen::cb_putglyph(VTermGlyphInfo *info, VTermPos pos, void *data) {
	auto *self = static_cast<Screen *>(data);
	self->last_width_ = info->width;
	// a cursor restored from a larger screen may be outside: libvterm does not clamp it
	pos.row = std::clamp(pos.row, 0, self->rows_ - 1);
	pos.col = std::clamp(pos.col, 0, self->cols_ - 1);
	Line &line = self->grid()[pos.row];
	auto &cells = line.cells;
	const int width = std::clamp(info->width, 1, 2);
	// half of a wide character that is overwritten does not stay
	if (cells[pos.col].width == 0 && pos.col > 0) cells[pos.col - 1] = Cell{};
	const int after = pos.col + width;
	if (after < self->cols_ && cells[after].width == 0) cells[after] = Cell{};
	Cell cell = self->pen_;
	cell.ch = info->chars[0];
	for (int i = 0; i < 2 && cell.ch && info->chars[i + 1]; i++) cell.combining[i] = info->chars[i + 1];
	cell.width = uint8_t(width);
	cells[pos.col] = cell;
	if (width == 2 && pos.col + 1 < self->cols_) {
		cell.ch = 0;
		cell.combining[0] = cell.combining[1] = 0;
		cell.width = 0;
		cells[pos.col + 1] = cell;
	}
	if (pos.col == 0) line.wrapped = vterm_state_get_lineinfo(self->state_, pos.row)->continuation;
	return 1;
}

int Screen::cb_movecursor(VTermPos pos, VTermPos, int, void *data) {
	static_cast<Screen *>(data)->cursor_ = {std::max(pos.row, 0), std::max(pos.col, 0)};
	return 1;
}

int Screen::cb_scrollrect(VTermRect rect, int downward, int rightward, void *data) {
	auto *self = static_cast<Screen *>(data);
	auto &grid = self->grid();
	const int top = std::max(rect.start_row, 0), bottom = std::min(rect.end_row, self->rows_);
	const int left = std::max(rect.start_col, 0), right = std::min(rect.end_col, self->cols_);
	const int height = bottom - top, width = right - left;
	if (height <= 0 || width <= 0) return 1;
	Cell empty;
	empty.bg = self->pen_.bg;

	if (rightward == 0 && left == 0 && right == self->cols_) {
		const int n = std::min(std::abs(downward), height);
		if (downward > 0) {
			// only what leaves the top of the whole screen goes to the scrollback
			if (top == 0 && !self->alt_)
				for (int i = 0; i < n; i++) self->push_history(std::move(grid[i]));
			std::move(grid.begin() + top + n, grid.begin() + bottom, grid.begin() + top);
			for (int r = bottom - n; r < bottom; r++) grid[r] = {std::vector<Cell>(self->cols_, empty), false};
		} else {
			std::move_backward(grid.begin() + top, grid.begin() + bottom - n, grid.begin() + bottom);
			for (int r = top; r < top + n; r++) grid[r] = {std::vector<Cell>(self->cols_, empty), false};
		}
		return 1;
	}

	// a part of the screen: move cell by cell
	std::vector<std::vector<Cell>> old;
	for (int r = top; r < bottom; r++)
		old.emplace_back(grid[r].cells.begin() + left, grid[r].cells.begin() + right);
	for (int r = 0; r < height; r++)
		for (int c = 0; c < width; c++) {
			const int sr = r + downward, sc = c + rightward;
			grid[top + r].cells[left + c] =
				sr >= 0 && sr < height && sc >= 0 && sc < width ? old[sr][sc] : empty;
		}
	return 1;
}

int Screen::cb_erase(VTermRect rect, int, void *data) {
	auto *self = static_cast<Screen *>(data);
	auto &grid = self->grid();
	Cell empty;
	empty.bg = self->pen_.bg;
	const int left = std::max(rect.start_col, 0), right = std::min(rect.end_col, self->cols_);
	for (int r = std::max(rect.start_row, 0); r < std::min(rect.end_row, self->rows_); r++) {
		for (int c = left; c < right; c++) grid[r].cells[c] = empty;
		if (left == 0 && right == self->cols_) grid[r].wrapped = false;
		if (right == self->cols_ && r + 1 < self->rows_) grid[r + 1].wrapped = false;
	}
	return 1;
}

int Screen::cb_initpen(void *data) {
	static_cast<Screen *>(data)->pen_ = Cell{};
	return 1;
}

int Screen::cb_setpenattr(VTermAttr attr, VTermValue *val, void *data) {
	Cell &pen = static_cast<Screen *>(data)->pen_;
	auto flag = [&](uint8_t f, bool on) { pen.attrs = on ? pen.attrs | f : pen.attrs & ~f; };
	switch (attr) {
		case VTERM_ATTR_BOLD: flag(Bold, val->boolean); break;
		case VTERM_ATTR_UNDERLINE: flag(Underline, val->number); break;
		case VTERM_ATTR_ITALIC: flag(Italic, val->boolean); break;
		case VTERM_ATTR_REVERSE: flag(Reverse, val->boolean); break;
		case VTERM_ATTR_CONCEAL: flag(Conceal, val->boolean); break;
		case VTERM_ATTR_STRIKE: flag(Strike, val->boolean); break;
		case VTERM_ATTR_FOREGROUND: pen.fg = to_color(val->color); break;
		case VTERM_ATTR_BACKGROUND: pen.bg = to_color(val->color); break;
		default: break;
	}
	return 1;
}

int Screen::cb_settermprop(VTermProp prop, VTermValue *val, void *data) {
	auto *self = static_cast<Screen *>(data);
	switch (prop) {
		case VTERM_PROP_CURSORVISIBLE: self->cursor_visible_ = val->boolean; break;
		case VTERM_PROP_CURSORSHAPE: self->cursor_shape_ = val->number; break;
		case VTERM_PROP_REVERSE: self->reverse_ = val->boolean; break;
		case VTERM_PROP_MOUSE: self->mouse_ = val->number; break;
		case VTERM_PROP_ALTSCREEN: self->alt_ = val->boolean; break;
		case VTERM_PROP_TITLE: {
			if (val->string.initial) self->title_part_.clear();
			if (self->title_part_.size() < MAX_TITLE)
				self->title_part_.append(val->string.str, std::min<size_t>(val->string.len, MAX_TITLE));
			if (val->string.final) self->title_ = self->title_part_;
			break;
		}
		default: break;
	}
	return 1;
}

int Screen::cb_bell(void *data) {
	auto *self = static_cast<Screen *>(data);
	if (self->on_bell) self->on_bell();
	return 1;
}

int Screen::cb_sb_clear(void *data) {
	auto *self = static_cast<Screen *>(data);
	self->dropped_ += (long long)self->history_.size();
	self->history_.clear();
	return 1;
}

// Wraps the scrollback and the primary screen again for a new size. A logical line is a line
// with the wrapped ones below it; the cursor keeps its place in its logical line.
void Screen::reflow(int rows, int cols, VTermPos &cursor, bool move_cursor) {
	std::vector<Line> old(std::make_move_iterator(history_.begin()), std::make_move_iterator(history_.end()));
	const size_t cursor_at = old.size() + size_t(std::max(cursor.row, 0));
	for (auto &l : primary_) old.push_back(std::move(l));
	// empty lines below the cursor are not content
	while (old.size() > cursor_at + 1) {
		trim(old.back().cells);
		if (!old.back().cells.empty()) break;
		old.pop_back();
	}

	// the rows of the cursor's logical line that are above it, at the old width
	size_t above = 0;
	while (cursor_at > above && cursor_at < old.size() && old[cursor_at - above].wrapped) above++;

	std::vector<Line> out;
	size_t cursor_line = 0;
	int cursor_col = 0;
	for (size_t i = 0; i < old.size();) {
		std::vector<Cell> logical;
		long long mark = -1;  // the cursor, counted in cells from the start of the logical line
		size_t j = i;
		do {
			auto &cells = old[j].cells;
			const bool goes_on = j + 1 < old.size() && old[j + 1].wrapped;
			if (!goes_on) trim(cells);
			if (move_cursor && j == cursor_at) mark = (long long)logical.size() + cursor.col;
			logical.insert(logical.end(), cells.begin(), cells.end());
			j++;
		} while (j < old.size() && old[j].wrapped);
		i = j;

		if (mark >= 0 && prompt_redraws_ && j == old.size()) {
			for (size_t k = 0; k <= above; k++) out.push_back({{}, false});
			cursor_line = out.size() - 1;
			cursor_col = 0;
			continue;
		}
		if (mark >= (long long)logical.size()) logical.resize(size_t(mark) + 1);
		size_t at = 0;
		bool first = true;
		do {
			size_t n = std::min(logical.size() - at, size_t(cols));
			// a wide character does not stay half on each line
			if (at + n < logical.size() && n > 1 && logical[at + n].width == 0) n--;
			Line line{std::vector<Cell>(logical.begin() + at, logical.begin() + at + n), !first};
			if (mark >= (long long)at && mark < (long long)(at + n)) {
				cursor_line = out.size();
				cursor_col = int(mark - (long long)at);
			}
			out.push_back(std::move(line));
			at += n;
			first = false;
		} while (at < logical.size());
	}

	size_t top = out.size() > size_t(rows) ? out.size() - rows : 0;
	if (move_cursor && cursor_line < top) top = cursor_line;

	history_.clear();
	primary_.clear();
	for (size_t i = 0; i < out.size() && i < top + rows; i++) {
		if (i < top) {
			push_history(std::move(out[i]));
		} else {
			out[i].cells.resize(cols);
			primary_.push_back(std::move(out[i]));
		}
	}
	primary_.resize(rows, blank_line(cols));
	for (auto &l : primary_) l.cells.resize(cols);
	if (move_cursor) cursor = {int(cursor_line - top), cursor_col};
}

int Screen::cb_resize(int rows, int cols, VTermStateFields *fields, void *data) {
	auto *self = static_cast<Screen *>(data);
	VTermPos pos = fields->pos;
	// on the alternate screen the program draws again by itself; the other one is still wrapped
	self->reflow(rows, cols, pos, !self->alt_);
	self->other_.resize(rows, blank_line(cols));
	for (auto &l : self->other_) l.cells.resize(cols);
	self->rows_ = rows;
	self->cols_ = cols;
	if (!self->alt_) fields->pos = pos;

	// the callback owns the line information of libvterm
	for (int b = 0; b < 2; b++) {
		if (!fields->lineinfos[b]) continue;
		auto *info = static_cast<VTermLineInfo *>(std::calloc(MAX_SIDE, sizeof(VTermLineInfo)));
		if (!info) std::abort();
		const auto &grid = b == 0 ? self->primary_ : self->other_;
		for (int r = 0; r < rows; r++) info[r].continuation = grid[r].wrapped;
		std::free(fields->lineinfos[b]);
		fields->lineinfos[b] = info;
	}
	return 1;
}

}  // namespace edeterm
