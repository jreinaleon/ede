// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Main window: menu, toolbar, tabs with editors, find bar, output panel
// and status bar.
#pragma once

#include "Search.h"

#include <FL/Fl_Double_Window.H>

#include <functional>
#include <memory>
#include <string>
#include <vector>

class Fl_Box;
class Fl_Group;
class Fl_Menu_Bar;
class Fl_Menu_Button;
class Fl_Tabs;
class Fl_Text_Editor;

namespace glimmer {

class Document;
class EditorWidget;
class FindBar;
class OutputPanel;
class Process;
struct LanguageDef;

class EditorWindow : public Fl_Double_Window {
public:
    EditorWindow(int w, int h);
    ~EditorWindow() override;

    // Open a file (or switch to it if it is already open). Returns false if
    // it could not be read (an error was shown).
    bool open_file(const std::string &path, int line = 0, int column = 0);
    Document *new_document();

    // Close every document, asking about unsaved changes. Returns false if
    // the user cancelled.
    bool close_all_documents();
    // Close the window (asks first); false if cancelled.
    bool close_window();

    bool load_session(const std::string &file, bool quiet = false);
    bool save_session(const std::string &file);

    void apply_settings();
    void update_recent_menu();
    void update_scripts_menu();
    void update_window_menu();

    int handle(int event) override;
    void resize(int x, int y, int w, int h) override;
    void show() override;

    // Number of open documents.
    int document_count() const;

    // Show a message in the status bar for a few seconds.
    void flash(const std::string &text, bool error = false);

private:
    struct Page;
    std::vector<std::unique_ptr<Page>> pages_;

    Fl_Menu_Bar *menu_ = nullptr;
    Fl_Group *toolbar_ = nullptr;
    Fl_Tabs *tabs_ = nullptr;
    FindBar *findbar_ = nullptr;
    Fl_Box *splitter_ = nullptr;
    OutputPanel *output_ = nullptr;
    Fl_Group *statusbar_ = nullptr;
    Fl_Box *status_msg_ = nullptr;
    Fl_Box *status_pos_ = nullptr;
    Fl_Box *status_mode_ = nullptr;
    Fl_Menu_Button *status_lang_ = nullptr;
    Fl_Box *status_enc_ = nullptr;

    // Menu and toolbar actions. List 0 is fixed; lists 1-3 belong to the
    // menus that are rebuilt (recent files, scripts, window list).
    std::vector<std::function<void()>> actions_[4];
    std::unique_ptr<Process> build_process_;
    std::unique_ptr<Process> tool_process_;  // filters, shell output, man
    std::string tool_output_;
    std::string tool_errors_;
    Searcher searcher_;
    int search_origin_ = -1;  // cursor when incremental search started
    bool fullscreen_ = false;
    int saved_x_ = 0, saved_y_ = 0, saved_w_ = 0, saved_h_ = 0;
    bool checking_disk_ = false;

    // Layout and widgets.
    void build_menu();
    void build_toolbar();
    void build_statusbar();
    void layout();
    void *add_action(std::function<void()> fn, int list = 0);
    void add_item(const char *path, int shortcut, std::function<void()> fn, int flags = 0);
    void set_toggle(const char *path, bool on);
    static void menu_cb(Fl_Widget *w, void *data);

    // Pages and documents.
    Page *current_page() const;
    Document *current_document() const;
    EditorWidget *current_editor() const;
    Page *page_for(Document *doc) const;
    Page *page_for_path(const std::string &path) const;
    Page *add_page(std::unique_ptr<Document> doc);
    bool close_page(Page *p);
    void activate_page(Page *p);
    void page_changed();
    void update_tab_label(Page *p);
    void update_title();
    void update_status();
    void configure_editor(Page *p);
    void detect_language(Document *doc);
    void set_document_language(const LanguageDef *lang);
    bool maybe_save(Page *p);  // ask about unsaved changes; false = cancel
    void check_disk_changes();
    static void tabs_cb(Fl_Widget *w, void *data);
    static void page_close_cb(Fl_Widget *w, void *data);

    // File menu.
    void cmd_new();
    void cmd_open();
    bool cmd_save(Page *p);
    bool cmd_save_as(Page *p);
    void cmd_save_all();
    void cmd_revert();
    void cmd_print();
    void cmd_open_session();
    void cmd_save_session();
    void cmd_close();
    void cmd_close_all();
    void cmd_quit();

    // Edit and Search menus (EditorWindowEdit.cpp).
    void cmd_editor_key(int (*fn)(int, Fl_Text_Editor *));
    void cmd_clear_selection();
    void cmd_toggle_bookmark();
    void cmd_clear_bookmarks();
    void cmd_goto_bookmark(bool next);
    void cmd_clear_line(int which);  // 0 line, 1 to start, 2 to end
    void cmd_properties();
    void cmd_find(bool replace);
    void do_find(bool forward, bool incremental);
    void do_replace();
    void do_replace_all();
    void cmd_find_again(bool forward);
    void cmd_goto_line();
    void cmd_zoom(int delta);
    void close_findbar();
    bool prepare_searcher(bool quiet);

    // Insert, Build, Scripts and tools (EditorWindowTools.cpp).
    void insert_text(const std::string &text);
    void cmd_insert_file();
    void cmd_insert_color();
    void cmd_filter(bool shell_output);
    void cmd_man_page();
    void cmd_build(const std::string &which);
    void cmd_stop();
    void cmd_build_settings();
    void cmd_run_script(const std::string &path);
    void cmd_open_scripts_folder();
    void run_tool(const std::string &command, const std::string &stdin_text,
                  std::function<void(int status, const std::string &out,
                                     const std::string &err)> done,
                  const std::string &label = {});
    void goto_output_location(const std::string &file, int line, int column,
                              const std::string &dir);
    void show_output(bool on);
    std::string document_dir(Document *doc) const;

    // View.
    void cmd_fullscreen();
    void cmd_toggle_view(bool &setting, const char *path);

    void cmd_preferences();
    void cmd_about();

    static void flash_timeout(void *data);
    static void disk_check_timeout(void *data);
};

}  // namespace glimmer
