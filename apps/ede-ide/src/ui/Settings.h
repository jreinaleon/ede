// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// User preferences, stored in ~/.config/ede/ede-ide.conf.
#pragma once

#include "IniFile.h"

#include <string>

namespace glimmer {

enum class TabPosition { Top, Bottom };

struct Settings {
    // General
    std::string name;      // empty: real name of the user
    std::string email;
    std::string terminal;  // empty: automatic (see App::terminal_command)
    bool full_path_in_title = false;
    bool restore_session = true;
    TabPosition tab_position = TabPosition::Top;

    // Editor
    std::string font = "Monospace";  // FLTK font name, see Fonts.h
    int font_size = 14;
    std::string color_scheme = "Classic";
    int tab_width = 4;
    bool insert_spaces = false;
    bool auto_indent = true;
    bool bracket_match = true;
    bool smart_home_end = true;
    bool show_right_margin = false;
    int right_margin = 80;

    // View
    bool line_numbers = true;
    bool highlight_line = true;
    bool wrap_lines = false;
    bool syntax_highlight = true;
    bool show_toolbar = true;
    bool show_statusbar = true;
    bool show_output = false;

    // Window
    int window_width = 900;
    int window_height = 680;
    bool window_maximized = false;
    int output_height = 150;

    // Printing
    std::string print_font = "Monospace";
    int print_font_size = 9;
    bool print_line_numbers = true;
    bool print_header = true;
    bool print_wrap = true;

    // Search (remembered between sessions)
    bool search_match_case = false;
    bool search_whole_word = false;
    bool search_regex = false;

    void load(const IniFile &ini);
    void save(IniFile &ini) const;
};

}  // namespace glimmer
