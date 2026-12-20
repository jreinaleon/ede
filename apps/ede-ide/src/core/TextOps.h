// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Editing operations on an Fl_Text_Buffer, independent of any widget.
//
// Each operation that changes several lines does it with a single
// replace(), so one undo step reverts it.
#pragma once

#include <optional>
#include "Regex.h"

#include <string>

class Fl_Text_Buffer;

namespace glimmer {

struct IndentSettings {
    int tab_width = 4;
    bool use_spaces = false;
    // One level of indentation ("\t" or tab_width spaces).
    std::string unit() const { return use_spaces ? std::string(tab_width, ' ') : "\t"; }
};

// Text of [start, end).
std::string buffer_text(Fl_Text_Buffer *buf, int start, int end);

// Start of the line holding pos and position after its newline (or the
// buffer end).
int line_start(Fl_Text_Buffer *buf, int pos);
int line_end_with_newline(Fl_Text_Buffer *buf, int pos);

// Lines covered by [start, end): a range that ends at a line start does not
// include that line (so a selection of whole lines works as expected).
void line_span(Fl_Text_Buffer *buf, int start, int end, int &first, int &last_end);

// Delete the whole line (with its newline). Returns the new cursor.
int delete_line(Fl_Text_Buffer *buf, int pos);
int delete_to_line_start(Fl_Text_Buffer *buf, int pos);
int delete_to_line_end(Fl_Text_Buffer *buf, int pos);

// Word at pos: [start, end); start == end if none.
void word_at(Fl_Text_Buffer *buf, int pos, int &start, int &end);

// Indent or unindent the lines of [start, end). Returns the new range of
// the affected lines in start/end.
void indent_lines(Fl_Text_Buffer *buf, int &start, int &end, const IndentSettings &s);
void unindent_lines(Fl_Text_Buffer *buf, int &start, int &end, const IndentSettings &s);

// Comment or uncomment the lines of [start, end). With a line comment
// marker every line is prefixed (after its indentation); otherwise the
// block markers surround the range. If all non-blank lines are already
// commented, they are uncommented. Returns false if the language has no
// comment syntax.
bool toggle_comment(Fl_Text_Buffer *buf, int &start, int &end,
                    const std::string &line_comment,
                    const std::string &block_start, const std::string &block_end);

// Position of the bracket matching the one at pos (or just before pos),
// or -1. If style is not null, brackets with a different base style (in
// strings or comments) are ignored. bracket_pos receives the position of
// the bracket that was used.
// The search stops after limit characters.
int matching_bracket(Fl_Text_Buffer *buf, Fl_Text_Buffer *style, int pos,
                     int *bracket_pos = nullptr, int limit = 1 << 30);

// Text to insert for a newline with automatic indentation, given the
// text of the line before the cursor.
std::string newline_indent(const std::string &before_cursor, const IndentSettings &s,
                           const std::optional<Regex> &indent_after);

// Smart Home: first non-blank character of the line, or the line start if
// already there.
int smart_home(Fl_Text_Buffer *buf, int pos);

// "Go to line" input: "N", "N:C", "+N", "-N" (relative). Lines and columns
// are 1-based. Returns nothing for invalid input.
struct GotoTarget {
    int line = 1;
    int column = 1;
};
std::optional<GotoTarget> parse_goto(const std::string &input, int current_line);

// Byte position of a 1-based line and column (character based), clamped.
int position_of(Fl_Text_Buffer *buf, int line, int column);

// Convert line endings of a text. "lf", "crlf" or "cr".
std::string convert_eol(const std::string &text, const std::string &eol);
// Detect line endings: "crlf" if any "\r\n", "cr" if only "\r", else "lf".
std::string detect_eol(const std::string &text);

// Replace leading tabs by spaces or the other way round (whole buffer or
// the range), keeping alignment. Returns the number of lines changed.
int tabs_to_spaces(Fl_Text_Buffer *buf, int start, int end, int tab_width);
int spaces_to_tabs(Fl_Text_Buffer *buf, int start, int end, int tab_width);

}  // namespace glimmer
