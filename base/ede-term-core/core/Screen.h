// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// The content of a terminal, with no window and no process. libvterm parses the escape sequences
// and keeps the modes; the lines live here, screen and scrollback together, so that a change of
// width wraps every line again instead of cutting or repeating it.

#pragma once

#include <vterm.h>

#include <cstdint>
#include <deque>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace edeterm {

// A colour as the program asked for it; it is turned into RGB when drawn, with the scheme.
struct Color {
	enum Kind : uint8_t { Default, Indexed, Rgb };
	Kind kind = Default;
	uint32_t value = 0;  // index or 0xRRGGBB
	bool operator==(const Color &) const = default;
};

enum Attr : uint8_t {
	Bold = 1, Underline = 2, Italic = 4, Reverse = 8, Conceal = 16, Strike = 32
};

struct Cell {
	char32_t ch = 0;            // 0: never written
	char32_t combining[2] = {}; // accents and the like, drawn over ch
	Color fg, bg;
	uint8_t attrs = 0;
	uint8_t width = 1;          // 2: wide; 0: the right half of a wide character
	bool blank() const { return (ch == 0 || ch == U' ') && bg.kind == Color::Default && !attrs; }
};

struct Line {
	std::vector<Cell> cells;
	bool wrapped = false;  // it goes on from the line above
};

// A place in the text. Lines are numbered for the whole life of the terminal, so a position
// stays valid while old lines are dropped from the scrollback.
struct Pos {
	long long line = 0;
	int col = 0;
	auto operator<=>(const Pos &) const = default;
};

void append_utf8(std::string &out, char32_t c);

class Screen {
public:
	static constexpr int MIN_COLS = 2, MIN_ROWS = 1, MAX_SIDE = 1000;

	Screen(int rows, int cols, int history_limit);
	~Screen();
	Screen(const Screen &) = delete;
	Screen &operator=(const Screen &) = delete;

	std::function<void(std::string_view)> on_output;  // answers and keys for the process
	std::function<void()> on_bell;

	void write(const char *data, size_t len);  // what the process printed
	// With prompt_redraws, a shell is editing the line of the cursor and will write it again on
	// hearing of the new size: it is left blank, the cursor as far below its start as before, so
	// that the shell does not leave a second copy of it behind.
	void resize(int rows, int cols, bool prompt_redraws = false);
	void reset();
	void set_history_limit(int lines);

	int rows() const { return rows_; }
	int cols() const { return cols_; }

	long long first_line() const { return dropped_; }  // oldest line kept
	long long top_line() const { return dropped_ + (long long)history_.size(); }  // first of the screen
	long long end_line() const { return top_line() + rows_; }
	const Line &line(long long n) const;  // an empty line outside the range

	int cursor_row() const { return cursor_.row < rows_ ? cursor_.row : rows_ - 1; }
	int cursor_col() const { return cursor_.col < cols_ ? cursor_.col : cols_ - 1; }
	bool cursor_visible() const { return cursor_visible_; }
	int cursor_shape() const { return cursor_shape_; }  // VTERM_PROP_CURSORSHAPE_*
	bool alt_screen() const { return alt_; }
	bool reverse_screen() const { return reverse_; }
	int mouse_mode() const { return mouse_; }           // VTERM_PROP_MOUSE_*
	const std::string &title() const { return title_; }

	// The text between two positions (end not included). Wrapped lines are joined.
	std::string text(Pos from, Pos to) const;
	std::string all_text() const;

	void key(VTermKey key, VTermModifier mod) { vterm_keyboard_key(vt_, key, mod); }
	void character(char32_t c, VTermModifier mod) { vterm_keyboard_unichar(vt_, c, mod); }
	void paste(std::string_view text);  // bracketed if the program asked for it
	void mouse_move(int row, int col, VTermModifier mod) { vterm_mouse_move(vt_, row, col, mod); }
	void mouse_button(int button, bool pressed, VTermModifier mod) {
		vterm_mouse_button(vt_, button, pressed, mod);
	}
	void focus(bool in);

private:
	static int cb_putglyph(VTermGlyphInfo *, VTermPos, void *);
	static int cb_movecursor(VTermPos, VTermPos, int, void *);
	static int cb_scrollrect(VTermRect, int, int, void *);
	static int cb_erase(VTermRect, int, void *);
	static int cb_initpen(void *);
	static int cb_setpenattr(VTermAttr, VTermValue *, void *);
	static int cb_settermprop(VTermProp, VTermValue *, void *);
	static int cb_bell(void *);
	static int cb_resize(int, int, VTermStateFields *, void *);
	static int cb_sb_clear(void *);

	std::vector<Line> &grid() { return alt_ ? other_ : primary_; }
	const std::vector<Line> &grid() const { return alt_ ? other_ : primary_; }
	void push_history(Line line);
	void trim_history();
	void reflow(int rows, int cols, VTermPos &cursor, bool move_cursor);

	VTerm *vt_ = nullptr;
	VTermState *state_ = nullptr;
	int rows_, cols_;
	std::deque<Line> history_;
	std::vector<Line> primary_, other_;
	long long dropped_ = 0;
	int history_limit_;
	VTermPos cursor_{0, 0};
	Cell pen_;
	bool prompt_redraws_ = false;
	bool alt_ = false, cursor_visible_ = true, reverse_ = false;
	int cursor_shape_ = VTERM_PROP_CURSORSHAPE_BLOCK;
	int mouse_ = VTERM_PROP_MOUSE_NONE;
	std::string title_, title_part_;
	int last_width_ = 0;        // of the last character printed
	enum class Scan : uint8_t { Text, Escape, Params, Other } scan_ = Scan::Text;
};

}  // namespace edeterm
