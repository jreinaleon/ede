// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// epad: the plain text editor of EDE. One window, one file. The document, the editor widget and
// the find bar are those of ede-editor-core.

#include <edelib/Nls.h>
#include <config.h>

#include "Ask.h"
#include "Document.h"
#include "EditorWidget.h"
#include "FindBar.h"
#include "SearchActions.h"
#include "TextOps.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Menu_Bar.H>
#include <FL/Fl_Native_File_Chooser.H>
#include <FL/Fl_Text_Buffer.H>
#include <edelib/Ede.h>

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>

namespace fs = std::filesystem;
using glimmer::Document;
using glimmer::EditorWidget;
using glimmer::FindBar;

namespace {

constexpr int kMenuH = 25;
constexpr int kStatusH = 22;
constexpr int kTabWidth = 8;

class PadWindow : public Fl_Double_Window {
public:
    PadWindow(int w, int h) : Fl_Double_Window(w, h) {
        menu_ = new Fl_Menu_Bar(0, 0, w, kMenuH);
        doc_ = std::make_unique<Document>();
        editor_ = new EditorWidget(0, kMenuH, w, h - kMenuH - kStatusH, doc_.get());
        find_ = new FindBar(0, h - kStatusH - FindBar::kRowHeight, w);
        find_->hide();
        status_ = new Fl_Box(0, h - kStatusH, w / 2, kStatusH);
        status_->box(FL_FLAT_BOX);
        status_->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
        format_ = new Fl_Box(w / 2, h - kStatusH, w - w / 2, kStatusH);
        format_->box(FL_FLAT_BOX);
        format_->align(FL_ALIGN_RIGHT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
        end();
        resizable(editor_);
        size_range(360, 200);

        setup_editor();
        setup_search();
        build_menu();
        callback(close_cb, this);
        layout();
        update_title();
        update_status();
    }

    ~PadWindow() override {
        // the editor lets go of the buffers before the document dies
        editor_->on_cursor_change = nullptr;
        editor_->buffer(nullptr);
    }

    // A file that does not exist yet becomes a new document with that name.
    void open_file(const std::string &path) {
        std::error_code ec;
        std::string full = fs::absolute(path, ec).lexically_normal().string();
        if (ec)
            full = path;
        if (!fs::exists(full, ec) && !ec) {
            clear_document();
            doc_->set_new_path(full);
            return;
        }
        std::string err;
        if (!doc_->load(full, err)) {
            glimmer::ask_alert(_("Could not open \"%s\":\n%s"), full.c_str(), err.c_str());
            return;
        }
        editor_->go_to(0);
        if (doc_->file_info().had_nul)
            glimmer::ask_alert(_("\"%s\" does not look like a text file: saving it would change it."),
                               doc_->display_name().c_str());
        update_status();
    }

    void layout() {
        int bottom = h() - kStatusH;
        if (find_->visible()) {
            int fh = find_->wanted_height();
            find_->resize(0, bottom - fh, w(), fh);
            bottom -= fh;
        }
        editor_->resize(0, kMenuH, w(), bottom - kMenuH);
        status_->resize(0, h() - kStatusH, w() / 2, kStatusH);
        format_->resize(w() / 2, h() - kStatusH, w() - w() / 2, kStatusH);
        init_sizes();
    }

    void resize(int x, int y, int nw, int nh) override {
        Fl_Double_Window::resize(x, y, nw, nh);
        layout();
    }

    int handle(int event) override {
        if (event == FL_FOCUS)
            editor_->update_cursor_state();
        return Fl_Double_Window::handle(event);
    }

private:
    Fl_Menu_Bar *menu_ = nullptr;
    std::unique_ptr<Document> doc_;
    EditorWidget *editor_ = nullptr;
    FindBar *find_ = nullptr;
    glimmer::SearchActions search_;
    Fl_Box *status_ = nullptr, *format_ = nullptr;

    void setup_editor() {
        editor_->textfont(FL_COURIER);
        editor_->textsize(FL_NORMAL_SIZE + 1);
        editor_->linenumber_font(FL_COURIER);
        editor_->linenumber_size(FL_NORMAL_SIZE);
        editor_->highlight_current_line = false;
        editor_->bracket_match = false;
        editor_->indent.tab_width = kTabWidth;
        doc_->buffer()->tab_distance(kTabWidth);
        doc_->set_highlight_current_line(false);
        editor_->set_line_numbers(false);

        doc_->on_status_change = [this] {
            update_title();
            update_status();
        };
        editor_->on_cursor_change = [this] { update_status(); };
        editor_->on_files_dropped = [this](const std::vector<std::string> &files) {
            if (!files.empty() && may_discard())
                open_file(files.front());
        };
    }

    void setup_search() {
        search_.bar = find_;
        search_.editor = [this] { return editor_; };
        find_->on_find = [this](bool forward, bool incremental) {
            search_.find(forward, incremental);
        };
        find_->on_replace = [this] { search_.replace(); };
        find_->on_replace_all = [this] { search_.replace_all(); };
        find_->on_close = [this] { close_find(); };
    }

    template <void (PadWindow::*F)()>
    static void cb(Fl_Widget *, void *d) {
        (static_cast<PadWindow *>(d)->*F)();
    }

    template <int (*F)(int, Fl_Text_Editor *)>
    void editor_key() {
        F(0, editor_);
        editor_->show_insert_position();
        editor_->update_cursor_state(true);
        editor_->take_focus();
    }

    void add(const char *path, int shortcut, Fl_Callback *fn, int flags = 0) {
        menu_->add(path, shortcut, fn, this, flags);
    }

    void build_menu() {
        add(_("&File/&New"), FL_CTRL + 'n', cb<&PadWindow::cmd_new>);
        add(_("&File/&Open..."), FL_CTRL + 'o', cb<&PadWindow::cmd_open>);
        add(_("&File/&Save"), FL_CTRL + 's', cb<&PadWindow::cmd_save>);
        add(_("&File/Save &As..."), FL_CTRL + FL_SHIFT + 's', cb<&PadWindow::cmd_save_as_menu>,
            FL_MENU_DIVIDER);
        add(_("&File/&Quit"), FL_CTRL + 'q', cb<&PadWindow::cmd_quit>);
        add(_("&Edit/&Undo"), FL_CTRL + 'z', cb<&PadWindow::editor_key<Fl_Text_Editor::kf_undo>>);
        add(_("&Edit/&Redo"), FL_CTRL + FL_SHIFT + 'z',
            cb<&PadWindow::editor_key<Fl_Text_Editor::kf_redo>>, FL_MENU_DIVIDER);
        add(_("&Edit/Cu&t"), FL_CTRL + 'x', cb<&PadWindow::editor_key<Fl_Text_Editor::kf_cut>>);
        add(_("&Edit/&Copy"), FL_CTRL + 'c', cb<&PadWindow::editor_key<Fl_Text_Editor::kf_copy>>);
        add(_("&Edit/&Paste"), FL_CTRL + 'v', cb<&PadWindow::editor_key<Fl_Text_Editor::kf_paste>>);
        add(_("&Edit/Select &All"), FL_CTRL + 'a',
            cb<&PadWindow::editor_key<Fl_Text_Editor::kf_select_all>>);
        add(_("&Search/&Find..."), FL_CTRL + 'f', cb<&PadWindow::cmd_find>);
        add(_("&Search/Find &Next"), FL_F + 3, cb<&PadWindow::cmd_find_next>);
        add(_("&Search/Find Pre&vious"), FL_SHIFT + FL_F + 3, cb<&PadWindow::cmd_find_previous>);
        add(_("&Search/&Replace..."), FL_CTRL + 'h', cb<&PadWindow::cmd_replace>);
        add(_("&Search/&Go to Line..."), FL_CTRL + 'l', cb<&PadWindow::cmd_goto_line>);
        add(_("&View/&Word Wrap"), 0, cb<&PadWindow::cmd_wrap>, FL_MENU_TOGGLE);
        add(_("&View/&Line Numbers"), 0, cb<&PadWindow::cmd_line_numbers>, FL_MENU_TOGGLE);
        add(_("&Help/&About"), 0, cb<&PadWindow::cmd_about>);
    }

    // Is the toggle item whose callback this is checked?
    bool checked() const { return menu_->mvalue() && menu_->mvalue()->value(); }

    void update_title() {
        std::string t = doc_->display_name();
        if (doc_->modified())
            t = "*" + t;
        t += " - epad";
        copy_label(t.c_str());
    }

    void update_status() {
        std::string pos = "  " + std::string(_("Line ")) + std::to_string(editor_->cursor_line()) +
                          ", " + _("column ") + std::to_string(editor_->cursor_column());
        status_->copy_label(pos.c_str());
        const glimmer::FileText &f = doc_->file_info();
        std::string eol = f.eol == "crlf" ? "CR+LF" : f.eol == "cr" ? "CR" : "LF";
        std::string fmt = f.encoding + "  " + eol + "  ";
        format_->copy_label(fmt.c_str());
    }

    // True if the text may be thrown away (saved, or the user says so).
    bool may_discard() {
        if (!doc_->modified())
            return true;
        int r = glimmer::ask_choice(_("Save the changes to \"%s\"?"), _("Cancel"), _("Save"),
                                    _("Discard"), doc_->display_name().c_str());
        if (r == 1)
            return save();
        return r == 2;
    }

    void clear_document() {
        doc_->clear();
        editor_->go_to(0);
        update_status();
    }

    bool save_to(const std::string &path) {
        std::string err;
        int lost = 0;
        if (!doc_->save(path, err, lost)) {
            glimmer::ask_alert(_("Could not save \"%s\":\n%s"),
                               path.empty() ? doc_->path().c_str() : path.c_str(), err.c_str());
            return false;
        }
        if (lost > 0)
            glimmer::ask_alert(_("Saved, but %d characters do not exist in the encoding of the file."),
                               lost);
        update_title();
        update_status();
        return true;
    }

    bool save() {
        if (doc_->path().empty())
            return save_as();
        if (doc_->changed_on_disk() &&
            glimmer::ask_choice(_("\"%s\" was changed by another program.\nOverwrite it?"),
                                _("Cancel"), _("Overwrite"), nullptr,
                                doc_->display_name().c_str()) != 1)
            return false;
        return save_to("");
    }

    std::string current_dir() const {
        return doc_->path().empty() ? std::string(".") : fs::path(doc_->path()).parent_path().string();
    }

    bool save_as() {
        Fl_Native_File_Chooser fc;
        fc.title(_("Save File As"));
        fc.type(Fl_Native_File_Chooser::BROWSE_SAVE_FILE);
        fc.options(Fl_Native_File_Chooser::SAVEAS_CONFIRM | Fl_Native_File_Chooser::NEW_FOLDER);
        std::string dir = current_dir();
        fc.directory(dir.c_str());
        std::string name = doc_->path().empty() ? "" : fs::path(doc_->path()).filename().string();
        fc.preset_file(name.c_str());
        if (fc.show() != 0)
            return false;
        return save_to(fc.filename());
    }

    void cmd_new() {
        if (may_discard())
            clear_document();
    }

    void cmd_open() {
        if (!may_discard())
            return;
        Fl_Native_File_Chooser fc;
        fc.title(_("Open File"));
        fc.type(Fl_Native_File_Chooser::BROWSE_FILE);
        std::string dir = current_dir();
        fc.directory(dir.c_str());
        if (fc.show() == 0)
            open_file(fc.filename());
    }

    void cmd_save() { save(); }
    void cmd_save_as_menu() { save_as(); }

    void cmd_quit() {
        if (may_discard())
            hide();
    }

    static void close_cb(Fl_Widget *, void *d) {
        auto *w = static_cast<PadWindow *>(d);
        // FLTK closes a window on Escape: here Escape only closes the find bar.
        if (Fl::event() == FL_SHORTCUT && Fl::event_key() == FL_Escape) {
            w->close_find();
            return;
        }
        w->cmd_quit();
    }

    void show_find(bool replace) {
        bool was_visible = find_->visible();
        search_.open(replace);
        if (!was_visible || find_->h() != find_->wanted_height()) {
            layout();
            redraw();
        }
    }

    void close_find() {
        if (!find_->visible())
            return;
        find_->hide();
        layout();
        redraw();
        editor_->take_focus();
    }

    void cmd_find() { show_find(false); }
    void cmd_replace() { show_find(true); }

    void find_again(bool forward) {
        if (find_->pattern().empty())
            show_find(false);
        else
            search_.find(forward, false);
    }
    void cmd_find_next() { find_again(true); }
    void cmd_find_previous() { find_again(false); }

    void cmd_goto_line() {
        const char *r = glimmer::ask_input("%s", nullptr, _("Go to line:"));
        if (!r)
            return;
        auto t = glimmer::parse_goto(r, editor_->cursor_line());
        if (!t) {
            fl_beep();
            return;
        }
        editor_->go_to(glimmer::position_of(doc_->buffer(), t->line, t->column));
        editor_->take_focus();
    }

    void apply_wrap(bool on) {
        editor_->wrap_mode(on ? Fl_Text_Display::WRAP_AT_BOUNDS : Fl_Text_Display::WRAP_NONE, 0);
        editor_->redraw();
    }

    void cmd_wrap() { apply_wrap(checked()); }
    void cmd_line_numbers() { editor_->set_line_numbers(checked()); editor_->redraw(); }

    void cmd_about() {
        glimmer::ask_message("epad %s\n%s", EDE_PROGRAM_VERSION, _("Plain text editor of EDE."));
    }
};

void print_help() {
    puts(_("Usage: epad [FILE]"));
    puts(_("Plain text editor of EDE."));
}

}  // namespace

int main(int argc, char **argv) {
    EDE_APPLICATION("epad");

    const char *file = nullptr;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-h") || !strcmp(argv[i], "--help")) {
            print_help();
            return 0;
        }
        if ((argv[i][0] == '-' && argv[i][1]) || file) {
            fprintf(stderr, _("epad: unexpected argument %s\n"), argv[i]);
            return 2;
        }
        file = argv[i];
    }

    PadWindow win(720, 520);
    glimmer::set_dialog_window([&win]() -> Fl_Window * { return &win; });
    win.show();
    if (file)
        win.open_file(file);
    int ret = Fl::run();
    glimmer::set_dialog_window(nullptr);
    return ret;
}
