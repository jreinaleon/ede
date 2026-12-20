// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Application state shared by all windows.
#pragma once

#include "IniFile.h"
#include "Language.h"
#include "Settings.h"
#include "Theme.h"

#include <FL/Fl_Text_Display.H>

#include <string>
#include <vector>

namespace glimmer {

class EditorWindow;

class App {
public:
    static App &instance();

    void init();  // load preferences, languages, recent files
    void shutdown();  // save everything

    Settings &settings() { return settings_; }
    void save_settings();
    // Apply changed preferences to every window.
    void settings_changed();

    LanguageManager &languages() { return langs_; }
    void reload_languages();

    // Style table for the current font and color scheme.
    const Fl_Text_Display::Style_Table_Entry *style_table() const { return style_table_.data(); }
    int style_table_size() const { return int(style_table_.size()); }
    const ColorScheme &scheme() const;
    Fl_Font editor_font() const { return editor_font_; }

    // Terminal for %term% commands: the preference, then EDE's preferred
    // terminal, then the first one installed of foot, alacritty, kitty...
    // Returns the program and sets args to what goes before the command
    // (e.g. "-e"); empty if none is installed.
    std::string terminal_command(std::string &args) const;
    // True when running as a Wayland client.
    static bool on_wayland();

    // Build commands, preferences first, then the language.
    std::string build_command(const LanguageDef *lang, const std::string &which) const;
    void set_build_command(const LanguageDef *lang, const std::string &which,
                           const std::string &cmd);

    // Recent files (most recent first).
    const std::vector<std::string> &recent_files() const { return recent_; }
    void add_recent(const std::string &path);
    void remove_recent(const std::string &path);
    void clear_recent();

    // Windows.
    EditorWindow *new_window();
    void window_closed(EditorWindow *w);
    const std::vector<EditorWindow *> &windows() const { return windows_; }
    EditorWindow *active_window() const;
    void set_active_window(EditorWindow *w);

    // The last session is saved when the last window closes.
    std::string last_session_file() const;
    std::string sessions_dir() const;

    // Messages about language files that failed to load.
    const std::vector<std::string> &language_errors() const { return langs_.errors(); }

    // Next number for "Untitled N".
    int next_untitled();

private:
    Settings settings_;
    IniFile ini_;
    LanguageManager langs_;
    std::vector<Fl_Text_Display::Style_Table_Entry> style_table_;
    Fl_Font editor_font_ = FL_COURIER;
    std::vector<std::string> recent_;
    std::vector<EditorWindow *> windows_;
    EditorWindow *active_ = nullptr;
    int untitled_ = 0;

    std::string ede_terminal_;  // from ede-launch.conf, read once
    void rebuild_style_table();
    void apply_dialog_options();
    void load_recent();
    void save_recent() const;
};

}  // namespace glimmer
