#include "App.h"

#include "Ask.h"
#include "EdeIntegration.h"

#include "EditorWindow.h"
#include "Paths.h"

#include <FL/Fl.H>

#include <algorithm>
#include <cstdlib>
#include <unistd.h>
#include <filesystem>
#include <fstream>

namespace glimmer {

namespace {
constexpr size_t kMaxRecent = 15;
}

App &App::instance() {
    static App app;
    return app;
}

void App::init() {
    ini_.load(config_file());
    settings_.load(ini_);
    ede_terminal_ = ede_preferred_terminal();
    if (ede_terminal_ == "x-terminal-emulator")
        ede_terminal_.clear();
    apply_dialog_options();
    reload_languages();
    rebuild_style_table();
    load_recent();
}

void App::shutdown() {
    save_settings();
    save_recent();
}

void App::save_settings() {
    settings_.save(ini_);
    ini_.save(config_file());
}

void App::reload_languages() {
    langs_.load_directories(data_dirs("languages"));
}

const ColorScheme &App::scheme() const { return color_scheme(settings_.color_scheme); }

void App::rebuild_style_table() {
    editor_font_ = font_by_name(settings_.font);
    style_table_ = make_style_table(scheme(), editor_font_, settings_.font_size);
}

void App::apply_dialog_options() {
    // GTK dialogs open their own display connection: they cannot be placed
    // over a Wayland window, and under X11 some window managers put them
    // behind the editor. FLTK's own dialogs are used unless asked for.
    Fl::option(Fl::OPTION_FNFC_USES_GTK, settings_.use_gtk_dialogs);
    Fl::option(Fl::OPTION_PRINTER_USES_GTK, settings_.use_gtk_dialogs);
}

bool App::on_wayland() {
    const char *wd = std::getenv("WAYLAND_DISPLAY");
    const char *backend = std::getenv("FLTK_BACKEND");
    if (backend && std::string(backend) == "x11")
        return false;
    return wd && *wd;
}

namespace {

bool in_path(const std::string &prog) {
    if (prog.empty())
        return false;
    if (prog.find('/') != std::string::npos)
        return ::access(prog.c_str(), X_OK) == 0;
    const char *p = std::getenv("PATH");
    std::string path = p ? p : "/usr/bin:/bin";
    size_t a = 0;
    while (true) {
        size_t e = path.find(':', a);
        std::string dir = path.substr(a, e == std::string::npos ? std::string::npos : e - a);
        if (!dir.empty() && ::access((dir + "/" + prog).c_str(), X_OK) == 0)
            return true;
        if (e == std::string::npos)
            return false;
        a = e + 1;
    }
}

// What each terminal needs before the command to run.
std::string terminal_args(const std::string &prog) {
    std::string base = prog.substr(prog.rfind('/') == std::string::npos ? 0 : prog.rfind('/') + 1);
    if (base == "foot" || base == "kitty")
        return "";
    if (base == "wezterm")
        return "start --";
    if (base == "gnome-terminal" || base == "kgx")
        return "--";
    if (base == "xfce4-terminal")
        return "-x";
    return "-e";  // alacritty, konsole, xterm, x-terminal-emulator...
}

}  // namespace

std::string App::terminal_command(std::string &args) const {
    auto first_word = [](const std::string &s) { return s.substr(0, s.find_first_of(" \t")); };
    // A configured terminal may carry its own options ("foot -o font=x").
    for (const std::string &t : {settings_.terminal, ede_terminal_}) {
        if (t.empty())
            continue;
        std::string prog = first_word(t);
        if (in_path(prog)) {
            args = terminal_args(prog);
            return t;
        }
    }
    // Wayland-native terminals first; xterm would need XWayland.
    static const char *const wayland[] = {"foot", "alacritty", "kitty", "wezterm",
                                          "konsole", "gnome-terminal", "kgx",
                                          "xfce4-terminal"};
    for (const char *t : wayland)
        if (in_path(t)) {
            args = terminal_args(t);
            return t;
        }
    if (!on_wayland()) {
        for (const char *t : {"x-terminal-emulator", "xterm"})
            if (in_path(t)) {
                args = "-e";
                return t;
            }
    }
    return {};
}

void App::settings_changed() {
    apply_dialog_options();
    rebuild_style_table();
    save_settings();
    for (EditorWindow *w : windows_)
        w->apply_settings();
}

std::string App::build_command(const LanguageDef *lang, const std::string &which) const {
    std::string group = "build:" + (lang ? lang->id : std::string("*"));
    if (ini_.has(group, which))
        return ini_.get(group, which);
    if (lang) {
        if (which == "compile")
            return lang->compile;
        if (which == "debug")
            return lang->debug;
        if (which == "execute")
            return lang->execute;
    }
    // No language or no command: "make" is the classic default for compile.
    if (which == "compile")
        return ini_.get("build:*", "compile", "make");
    return ini_.get("build:*", which);
}

void App::set_build_command(const LanguageDef *lang, const std::string &which,
                            const std::string &cmd) {
    std::string group = "build:" + (lang ? lang->id : std::string("*"));
    std::string builtin;
    if (lang)
        builtin = which == "compile" ? lang->compile : which == "debug" ? lang->debug : lang->execute;
    if (lang && cmd == builtin)
        ini_.remove_key(group, which);  // back to the default
    else
        ini_.set(group, which, cmd);
    ini_.save(config_file());
}

void App::load_recent() {
    recent_.clear();
    std::ifstream f(app_config_dir() + "/recent-files");
    std::string line;
    while (std::getline(f, line))
        if (!line.empty() && recent_.size() < kMaxRecent)
            recent_.push_back(line);
}

void App::save_recent() const {
    std::string dir = app_config_dir();
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    std::ofstream f(dir + "/recent-files", std::ios::trunc);
    for (const auto &r : recent_)
        f << r << "\n";
}

void App::add_recent(const std::string &path) {
    std::string p = absolute_path(path);
    std::erase(recent_, p);
    recent_.insert(recent_.begin(), p);
    if (recent_.size() > kMaxRecent)
        recent_.resize(kMaxRecent);
    save_recent();
    for (EditorWindow *w : windows_)
        w->update_recent_menu();
}

void App::remove_recent(const std::string &path) {
    std::erase(recent_, path);
    save_recent();
    for (EditorWindow *w : windows_)
        w->update_recent_menu();
}

void App::clear_recent() {
    recent_.clear();
    save_recent();
    for (EditorWindow *w : windows_)
        w->update_recent_menu();
}

EditorWindow *App::new_window() {
    auto *w = new EditorWindow(settings_.window_width, settings_.window_height);
    windows_.push_back(w);
    active_ = w;
    return w;
}

void App::window_closed(EditorWindow *w) {
    std::erase(windows_, w);
    if (active_ == w)
        active_ = windows_.empty() ? nullptr : windows_.back();
    // Deleting inside its own callback is not safe: let FLTK do it later.
    Fl::delete_widget(w);
}

EditorWindow *App::active_window() const { return active_; }

void App::set_active_window(EditorWindow *w) { active_ = w; }

std::string App::sessions_dir() const { return app_config_dir() + "/sessions"; }

std::string App::last_session_file() const { return app_config_dir() + "/last-session"; }

int App::next_untitled() { return ++untitled_; }

void center_next_dialog() {
    EditorWindow *w = App::instance().active_window();
    if (w && w->shown() && w->visible())
        fl_message_position(w);
}

}  // namespace glimmer
