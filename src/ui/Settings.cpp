#include "Settings.h"

#include <algorithm>

namespace glimmer {

void Settings::load(const IniFile &ini) {
    const Settings d;  // defaults
    name = ini.get("general", "name", d.name);
    email = ini.get("general", "email", d.email);
    terminal = ini.get("general", "terminal", d.terminal);
    // Older versions saved this default; it now means "automatic".
    if (terminal == "x-terminal-emulator")
        terminal.clear();
    use_gtk_dialogs = ini.get_bool("general", "gtk-dialogs", d.use_gtk_dialogs);
    full_path_in_title = ini.get_bool("general", "full-path-in-title", d.full_path_in_title);
    restore_session = ini.get_bool("general", "restore-session", d.restore_session);
    tab_position = ini.get("general", "tab-position", "top") == "bottom" ? TabPosition::Bottom
                                                                         : TabPosition::Top;

    font = ini.get("editor", "font", d.font);
    font_size = std::clamp(ini.get_int("editor", "font-size", d.font_size), 6, 72);
    color_scheme = ini.get("editor", "color-scheme", d.color_scheme);
    tab_width = std::clamp(ini.get_int("editor", "tab-width", d.tab_width), 1, 16);
    insert_spaces = ini.get_bool("editor", "insert-spaces", d.insert_spaces);
    auto_indent = ini.get_bool("editor", "auto-indent", d.auto_indent);
    bracket_match = ini.get_bool("editor", "bracket-match", d.bracket_match);
    smart_home_end = ini.get_bool("editor", "smart-home-end", d.smart_home_end);
    show_right_margin = ini.get_bool("editor", "show-right-margin", d.show_right_margin);
    right_margin = std::clamp(ini.get_int("editor", "right-margin", d.right_margin), 20, 200);

    line_numbers = ini.get_bool("view", "line-numbers", d.line_numbers);
    highlight_line = ini.get_bool("view", "highlight-line", d.highlight_line);
    wrap_lines = ini.get_bool("view", "wrap-lines", d.wrap_lines);
    syntax_highlight = ini.get_bool("view", "syntax-highlight", d.syntax_highlight);
    show_toolbar = ini.get_bool("view", "toolbar", d.show_toolbar);
    show_statusbar = ini.get_bool("view", "statusbar", d.show_statusbar);
    show_output = ini.get_bool("view", "output", d.show_output);

    window_width = std::clamp(ini.get_int("window", "width", d.window_width), 300, 10000);
    window_height = std::clamp(ini.get_int("window", "height", d.window_height), 200, 10000);
    window_maximized = ini.get_bool("window", "maximized", d.window_maximized);
    output_height = std::clamp(ini.get_int("window", "output-height", d.output_height), 40, 5000);

    print_font = ini.get("print", "font", d.print_font);
    print_font_size = std::clamp(ini.get_int("print", "font-size", d.print_font_size), 5, 40);
    print_line_numbers = ini.get_bool("print", "line-numbers", d.print_line_numbers);
    print_header = ini.get_bool("print", "header", d.print_header);
    print_wrap = ini.get_bool("print", "wrap", d.print_wrap);

    search_match_case = ini.get_bool("search", "match-case", d.search_match_case);
    search_whole_word = ini.get_bool("search", "whole-word", d.search_whole_word);
    search_regex = ini.get_bool("search", "regex", d.search_regex);
}

void Settings::save(IniFile &ini) const {
    ini.set("general", "name", name);
    ini.set("general", "email", email);
    ini.set("general", "terminal", terminal);
    ini.set_bool("general", "gtk-dialogs", use_gtk_dialogs);
    ini.set_bool("general", "full-path-in-title", full_path_in_title);
    ini.set_bool("general", "restore-session", restore_session);
    ini.set("general", "tab-position", tab_position == TabPosition::Bottom ? "bottom" : "top");

    ini.set("editor", "font", font);
    ini.set_int("editor", "font-size", font_size);
    ini.set("editor", "color-scheme", color_scheme);
    ini.set_int("editor", "tab-width", tab_width);
    ini.set_bool("editor", "insert-spaces", insert_spaces);
    ini.set_bool("editor", "auto-indent", auto_indent);
    ini.set_bool("editor", "bracket-match", bracket_match);
    ini.set_bool("editor", "smart-home-end", smart_home_end);
    ini.set_bool("editor", "show-right-margin", show_right_margin);
    ini.set_int("editor", "right-margin", right_margin);

    ini.set_bool("view", "line-numbers", line_numbers);
    ini.set_bool("view", "highlight-line", highlight_line);
    ini.set_bool("view", "wrap-lines", wrap_lines);
    ini.set_bool("view", "syntax-highlight", syntax_highlight);
    ini.set_bool("view", "toolbar", show_toolbar);
    ini.set_bool("view", "statusbar", show_statusbar);
    ini.set_bool("view", "output", show_output);

    ini.set_int("window", "width", window_width);
    ini.set_int("window", "height", window_height);
    ini.set_bool("window", "maximized", window_maximized);
    ini.set_int("window", "output-height", output_height);

    ini.set("print", "font", print_font);
    ini.set_int("print", "font-size", print_font_size);
    ini.set_bool("print", "line-numbers", print_line_numbers);
    ini.set_bool("print", "header", print_header);
    ini.set_bool("print", "wrap", print_wrap);

    ini.set_bool("search", "match-case", search_match_case);
    ini.set_bool("search", "whole-word", search_whole_word);
    ini.set_bool("search", "regex", search_regex);
}

}  // namespace glimmer
