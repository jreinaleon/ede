#include "App.h"

#include "EdeIntegration.h"

#include "EditorWindow.h"
#include "Paths.h"

#include <FL/Fl.H>

#include <algorithm>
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
    // Without a terminal of its own, use the one EDE prefers.
    if (!ini_.has("general", "terminal")) {
        std::string t = ede_preferred_terminal();
        if (!t.empty())
            settings_.terminal = t;
    }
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

void App::settings_changed() {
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

}  // namespace glimmer
