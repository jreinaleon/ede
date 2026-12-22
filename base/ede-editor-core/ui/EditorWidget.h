// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Text editor widget for one document.
#pragma once

#include "TextOps.h"

#include <FL/Fl_Text_Editor.H>

#include <functional>
#include <string>
#include <vector>

namespace glimmer {

class Document;

class EditorWidget : public Fl_Text_Editor {
public:
    EditorWidget(int x, int y, int w, int h, Document *doc);
    ~EditorWidget() override;

    Document *document() const { return doc_; }

    // Behaviour, set by the window from the preferences and the document.
    IndentSettings indent;
    bool auto_indent = true;
    bool smart_home_end = true;
    bool bracket_match = true;
    bool show_margin = false;
    int margin_column = 80;
    Fl_Color margin_color = FL_GRAY;
    // Current line band; FLTK cannot colour an empty line through styles.
    bool highlight_current_line = true;
    Fl_Color current_line_color = FL_WHITE;
    const std::optional<Regex> *indent_after = nullptr;

    // Called when the cursor or the text changed (status bar, etc.).
    std::function<void()> on_cursor_change;
    // Files dropped on the editor.
    std::function<void(const std::vector<std::string> &)> on_files_dropped;

    int handle(int event) override;
    void draw() override;
    void resize(int x, int y, int w, int h) override;

    // 1-based line and column (characters) of the cursor.
    int cursor_line() const;
    int cursor_column() const;

    // Move the cursor and scroll so it is visible, centred if far away.
    void go_to(int pos, bool select_line = false);
    void select_range(int start, int end);

    // Update the line number gutter width for the current line count.
    void update_gutter();
    void set_line_numbers(bool on);
    bool line_numbers() const { return line_numbers_; }

    // Refresh current line and bracket overlays (after a cursor move).
    void update_cursor_state(bool force = false);

    // Operations used by the menus.
    void indent_selection(bool unindent);
    void toggle_comment_selection();
    void select_line();
    void select_word();
    bool jump_to_bracket(bool select);

private:
    Document *doc_;
    bool line_numbers_ = true;
    bool dnd_ = false;
    int last_pos_ = -1;
    int last_length_ = -1;
    int last_lines_ = -1;
    bool last_insert_mode_ = true;

    bool handle_key();
    void notify();
};

}  // namespace glimmer
