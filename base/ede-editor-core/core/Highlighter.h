// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Incremental syntax highlighter for Fl_Text_Buffer.
//
// The style buffer holds one byte per text byte: 'A' + style index.
// The style index combines the base style (Style) with an overlay used for
// the current line, bookmarked lines and the matching bracket:
//     index = overlay * kStyleCount + base
//
// Highlighting works line by line. The state at the start of each line
// (inside a multi-line syntax item or not) is remembered, so after an edit
// only the edited lines are processed again, plus the following lines
// while their start state changes. Work is done in slices (run()) so the
// interface stays responsive with big files.
#pragma once

#include "Language.h"

#include <functional>
#include <vector>

class Fl_Text_Buffer;

namespace glimmer {

enum class Overlay : unsigned char {
    None = 0,
    CurrentLine,
    Bookmark,
    Bracket,
    Count
};

constexpr int kOverlayCount = int(Overlay::Count);

inline char style_char(Style base, Overlay ov) {
    return char('A' + int(ov) * kStyleCount + int(base));
}
inline Style style_base(char c) {
    return Style(((unsigned char)c - 'A') % kStyleCount);
}

class Highlighter {
public:
    Highlighter(Fl_Text_Buffer *text, Fl_Text_Buffer *style);
    ~Highlighter();

    Highlighter(const Highlighter &) = delete;
    Highlighter &operator=(const Highlighter &) = delete;

    // nullptr or disabled: everything gets the default style.
    void set_language(const LanguageDef *lang);
    const LanguageDef *language() const { return lang_; }
    void set_enabled(bool on);
    bool enabled() const { return enabled_; }

    // Overlay for a line (0-based index), e.g. current line or bookmark.
    std::function<Overlay(int line)> line_overlay;

    // Must be called from the text buffer modify callback, before
    // anything reads the style buffer. Keeps the style buffer the same
    // length as the text and schedules the affected lines.
    void text_modified(int pos, int inserted, int deleted, const char *deleted_text);

    // Process up to max_lines lines. Returns true while work is pending.
    bool run(int max_lines);
    bool pending() const { return dirty_from_ >= 0; }
    // Process everything now.
    void run_all();
    // Highlight everything again (language or settings changed).
    void rehighlight();

    // Re-apply the overlays of a line without running the regexes.
    void refresh_overlay(int line);
    // Overlay a single character (matching bracket); pos < 0 clears.
    void set_bracket_positions(int a, int b);

    // Called after a slice of work.
    std::function<void()> on_progress;
    // Called when the styles of [start, end) changed: Fl_Text_Display does
    // not watch the style buffer, so the owner must redraw that range.
    std::function<void(int start, int end)> on_restyle;

private:
    Fl_Text_Buffer *text_;
    Fl_Text_Buffer *style_;
    const LanguageDef *lang_ = nullptr;
    bool enabled_ = true;

    // State at the start of each line: -1 normal, otherwise the index of
    // the open syntax item.
    std::vector<int> line_state_;
    int dirty_from_ = -1;     // first line to process, -1 when clean
    int must_reach_ = -1;     // process at least up to this line
    int bracket_[2] = {-1, -1};

    bool active() const { return enabled_ && lang_ != nullptr; }
    void reset_states();
    void mark_dirty(int first, int last);
    // Highlight one line of text; returns the state at the next line.
    int highlight_line(const std::string &line, int state, std::string &styles) const;
    void write_styles(int start, const std::string &styles, int line);
    Overlay overlay_for(int line) const;
};

}  // namespace glimmer
