// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// The window of a one-file editor: menu, toolbar, editor, find bar and status line, with the File, Edit,
// Search and View commands. epad is this window; Writer adds a preview and two menus.
#pragma once

#include "Document.h"
#include "EditorWidget.h"
#include "FindBar.h"
#include "SearchActions.h"

#include <FL/Fl_Double_Window.H>

#include <deque>
#include <functional>
#include <memory>
#include <string>

class Fl_Box;
class Fl_Menu_Bar;

namespace edelib {
class ToolBar;
}

namespace glimmer {

class PadWindow : public Fl_Double_Window {
public:
    struct Program {
        std::string name;               // in the window title and the About box
        std::string about;              // one line that says what it is (translated)
        std::string default_extension;  // ".md": added by Save As to a name without one
        std::string file_filter;        // of the file chooser, "" for all files
        bool word_wrap = false;         // at the start
    };

    PadWindow(int w, int h, Program program);
    ~PadWindow() override;

    // Menus and first state. Call once, after the constructor of the subclass.
    void build();

    // A file that does not exist yet becomes a new document with that name.
    void open_file(const std::string &path);

    bool save();
    bool save_as();

    void resize(int x, int y, int w, int h) override;
    int handle(int event) override;

protected:
    // Commands of the File menu, before Quit.
    virtual void add_file_menus() {}
    // Buttons after those of the files and of editing.
    virtual void add_tools() {}
    // Extra menus, between View and Help.
    virtual void add_menus() {}
    // Where the text goes: the editor alone, unless the program shows more.
    virtual void place_content(int x, int y, int w, int h);
    // The text changed by editing.
    virtual void text_changed() {}
    // Another document, another name or saved.
    virtual void document_changed() {}

    // path as Fl_Menu_Bar wants it; flags may be FL_MENU_TOGGLE | FL_MENU_VALUE.
    void add_command(const char *path, int shortcut, std::function<void()> action, int flags = 0);
    // The state of the toggle item whose action is running.
    bool toggle_state() const;

    // A button of the toolbar: an icon of the theme, and fallback where the theme lacks it.
    void add_tool(const char *icon, const char *tooltip, std::function<void()> action,
                  const char *fallback);
    void tool_gap();

    Document &document() { return *doc_; }
    EditorWidget &editor() { return *editor_; }
    void layout();

private:
    Program program_;
    std::deque<std::function<void()>> actions_;  // stable addresses: the menu keeps them
    Fl_Menu_Bar *menu_ = nullptr;
    edelib::ToolBar *tools_ = nullptr;
    std::unique_ptr<Document> doc_;
    EditorWidget *editor_ = nullptr;
    FindBar *find_ = nullptr;
    SearchActions search_;
    Fl_Box *status_ = nullptr, *format_ = nullptr;

    bool may_discard();
    void clear_document();
    bool save_to(const std::string &path);
    std::string current_dir() const;
    void update_title();
    void update_status();
    void editor_key(int (*key)(int, Fl_Text_Editor *));
    void show_find(bool replace);
    void close_find();
    void find_again(bool forward);
    void cmd_new();
    void cmd_open();
    void cmd_quit();
    void cmd_goto_line();
    static void close_cb(Fl_Widget *, void *data);
};

}  // namespace glimmer
