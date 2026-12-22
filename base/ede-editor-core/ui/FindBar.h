// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Search and replace bar shown under the editor.
#pragma once

#include "Search.h"

#include <FL/Fl_Group.H>

#include <functional>
#include <string>

class Fl_Box;
class Fl_Button;
class Fl_Check_Button;
class Fl_Input;

namespace glimmer {

class FindBar : public Fl_Group {
public:
    static constexpr int kRowHeight = 28;

    FindBar(int x, int y, int w);

    // Show the bar (with the replace row or not) and focus the input.
    void open(bool replace, const std::string &text);
    bool replace_mode() const { return replace_mode_; }
    int wanted_height() const { return replace_mode_ ? 2 * kRowHeight : kRowHeight; }

    std::string pattern() const;
    std::string replacement() const;
    SearchOptions options() const;
    void set_options(const SearchOptions &o);
    bool in_selection() const;

    // Message on the right ("Not found", "3 replacements", errors).
    void message(const std::string &text, bool error = false);

    // Actions. incremental is true while typing in the search field.
    std::function<void(bool forward, bool incremental)> on_find;
    std::function<void()> on_replace;
    std::function<void()> on_replace_all;
    std::function<void()> on_close;

    int handle(int event) override;
    void resize(int x, int y, int w, int h) override;

private:
    Fl_Input *find_;
    Fl_Input *replace_;
    Fl_Button *next_, *prev_, *close_;
    Fl_Button *replace_btn_, *replace_all_btn_;
    Fl_Check_Button *case_, *word_, *regex_, *selection_;
    Fl_Box *msg_;
    Fl_Box *replace_label_;
    bool replace_mode_ = false;
    void layout_children();
};

}  // namespace glimmer
