// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Tr.h"
#include "PadWindow.h"

#include "Ask.h"
#include "TextOps.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Menu_Bar.H>
#include <FL/Fl_Native_File_Chooser.H>
#include <FL/Fl_Text_Buffer.H>
#include <edelib/IconLoader.h>
#include <edelib/ToolBar.h>

#include <filesystem>

namespace fs = std::filesystem;

namespace glimmer {

namespace {

constexpr int kMenuH = 25;
constexpr int kStatusH = 22;
constexpr int kTopH = kMenuH + edelib::ToolBar::HEIGHT;
constexpr int kTabWidth = 8;

void run_action(Fl_Widget *, void *data) { (*static_cast<std::function<void()> *>(data))(); }

}  // namespace

PadWindow::PadWindow(int w, int h, Program program)
    : Fl_Double_Window(w, h), program_(std::move(program)) {
    menu_ = new Fl_Menu_Bar(0, 0, w, kMenuH);
    doc_ = std::make_unique<Document>();
    editor_ = new EditorWidget(0, kTopH, w, h - kTopH - kStatusH, doc_.get());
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

    search_.bar = find_;
    search_.editor = [this] { return editor_; };
    find_->on_find = [this](bool forward, bool incremental) {
        search_.find(forward, incremental);
    };
    find_->on_replace = [this] { search_.replace(); };
    find_->on_replace_all = [this] { search_.replace_all(); };
    find_->on_close = [this] { close_find(); };
    callback(close_cb, this);
}

PadWindow::~PadWindow() {
    // the editor lets go of the buffers before the document dies
    editor_->on_cursor_change = nullptr;
    editor_->buffer(nullptr);
}

void PadWindow::build() {
    add_command(_("&File/&New"), FL_CTRL + 'n', [this] { cmd_new(); });
    add_command(_("&File/&Open..."), FL_CTRL + 'o', [this] { cmd_open(); });
    add_command(_("&File/&Save"), FL_CTRL + 's', [this] { save(); });
    add_command(_("&File/Save &As..."), FL_CTRL + FL_SHIFT + 's', [this] { save_as(); },
            FL_MENU_DIVIDER);
    add_file_menus();
    add_command(_("&File/&Quit"), FL_CTRL + 'q', [this] { cmd_quit(); });
    add_command(_("&Edit/&Undo"), FL_CTRL + 'z', [this] { editor_key(Fl_Text_Editor::kf_undo); });
    add_command(_("&Edit/&Redo"), FL_CTRL + FL_SHIFT + 'z',
            [this] { editor_key(Fl_Text_Editor::kf_redo); }, FL_MENU_DIVIDER);
    add_command(_("&Edit/Cu&t"), FL_CTRL + 'x', [this] { editor_key(Fl_Text_Editor::kf_cut); });
    add_command(_("&Edit/&Copy"), FL_CTRL + 'c', [this] { editor_key(Fl_Text_Editor::kf_copy); });
    add_command(_("&Edit/&Paste"), FL_CTRL + 'v', [this] { editor_key(Fl_Text_Editor::kf_paste); });
    add_command(_("&Edit/Select &All"), FL_CTRL + 'a',
            [this] { editor_key(Fl_Text_Editor::kf_select_all); });
    add_command(_("&Search/&Find..."), FL_CTRL + 'f', [this] { show_find(false); });
    add_command(_("&Search/Find &Next"), FL_F + 3, [this] { find_again(true); });
    add_command(_("&Search/Find Pre&vious"), FL_SHIFT + FL_F + 3, [this] { find_again(false); });
    add_command(_("&Search/&Replace..."), FL_CTRL + 'h', [this] { show_find(true); });
    add_command(_("&Search/&Go to Line..."), FL_CTRL + 'l', [this] { cmd_goto_line(); });
    add_command(_("&View/&Word Wrap"), 0, [this] {
        editor_->wrap_mode(toggle_state() ? Fl_Text_Display::WRAP_AT_BOUNDS
                                          : Fl_Text_Display::WRAP_NONE, 0);
        editor_->redraw();
    }, FL_MENU_TOGGLE | (program_.word_wrap ? FL_MENU_VALUE : 0));
    add_command(_("&View/&Line Numbers"), 0, [this] {
        editor_->set_line_numbers(toggle_state());
        editor_->redraw();
    }, FL_MENU_TOGGLE);
    add_menus();
    add_command(_("&Help/&About"), 0, [this] {
        ask_message("%s\n%s", program_.name.c_str(), program_.about.c_str());
    });

    if (!edelib::IconLoader::inited())
        edelib::IconLoader::init();
    begin();
    tools_ = new edelib::ToolBar(0, kMenuH, w());
    add_tool("document-new", _("New"), [this] { cmd_new(); }, _("New"));
    add_tool("document-open", _("Open"), [this] { cmd_open(); }, _("Open"));
    add_tool("document-save", _("Save"), [this] { save(); }, _("Save"));
    tool_gap();
    add_tool("edit-undo", _("Undo"), [this] { editor_key(Fl_Text_Editor::kf_undo); }, _("Undo"));
    add_tool("edit-redo", _("Redo"), [this] { editor_key(Fl_Text_Editor::kf_redo); }, _("Redo"));
    add_tool("edit-cut", _("Cut"), [this] { editor_key(Fl_Text_Editor::kf_cut); }, _("Cut"));
    add_tool("edit-copy", _("Copy"), [this] { editor_key(Fl_Text_Editor::kf_copy); }, _("Copy"));
    add_tool("edit-paste", _("Paste"), [this] { editor_key(Fl_Text_Editor::kf_paste); },
             _("Paste"));
    add_tool("edit-find", _("Find"), [this] { show_find(false); }, _("Find"));
    add_tools();
    tools_->finish();
    end();

    if (program_.word_wrap)
        editor_->wrap_mode(Fl_Text_Display::WRAP_AT_BOUNDS, 0);
    doc_->on_status_change = [this] {
        update_title();
        update_status();
        document_changed();
    };
    doc_->on_text_change = [this](int, int, int) { text_changed(); };
    editor_->on_cursor_change = [this] { update_status(); };
    editor_->on_files_dropped = [this](const std::vector<std::string> &files) {
        if (!files.empty() && may_discard())
            open_file(files.front());
    };
    layout();
    update_title();
    update_status();
}

void PadWindow::add_command(const char *path, int shortcut, std::function<void()> action,
                            int flags) {
    actions_.push_back(std::move(action));
    menu_->add(path, shortcut, run_action, &actions_.back(), flags);
}

void PadWindow::add_tool(const char *icon, const char *tooltip, std::function<void()> action,
                         const char *fallback) {
    actions_.push_back(std::move(action));
    tools_->add(icon, tooltip, run_action, &actions_.back(), fallback);
}

void PadWindow::tool_gap() { tools_->gap(); }

bool PadWindow::toggle_state() const { return menu_->mvalue() && menu_->mvalue()->value(); }

void PadWindow::open_file(const std::string &path) {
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
        ask_alert(_("Could not open \"%s\":\n%s"), full.c_str(), err.c_str());
        return;
    }
    editor_->go_to(0);
    if (doc_->file_info().had_nul)
        ask_alert(_("\"%s\" does not look like a text file: saving it would change it."),
                  doc_->display_name().c_str());
    update_status();
}

void PadWindow::place_content(int x, int y, int w, int h) { editor_->resize(x, y, w, h); }

void PadWindow::layout() {
    int bottom = h() - kStatusH;
    if (find_->visible()) {
        int fh = find_->wanted_height();
        find_->resize(0, bottom - fh, w(), fh);
        bottom -= fh;
    }
    place_content(0, kTopH, w(), bottom - kTopH);
    menu_->resize(0, 0, w(), kMenuH);
    tools_->resize(0, kMenuH, w(), edelib::ToolBar::HEIGHT);
    status_->resize(0, h() - kStatusH, w() / 2, kStatusH);
    format_->resize(w() / 2, h() - kStatusH, w() - w() / 2, kStatusH);
    init_sizes();
}

void PadWindow::resize(int x, int y, int nw, int nh) {
    Fl_Double_Window::resize(x, y, nw, nh);
    layout();
}

int PadWindow::handle(int event) {
    if (event == FL_FOCUS)
        editor_->update_cursor_state();
    return Fl_Double_Window::handle(event);
}

void PadWindow::editor_key(int (*key)(int, Fl_Text_Editor *)) {
    key(0, editor_);
    editor_->show_insert_position();
    editor_->update_cursor_state(true);
    editor_->take_focus();
}

void PadWindow::update_title() {
    std::string t = doc_->display_name();
    if (doc_->modified())
        t = "*" + t;
    t += " - " + program_.name;
    copy_label(t.c_str());
}

void PadWindow::update_status() {
    std::string pos = "  " + std::string(_("Line ")) + std::to_string(editor_->cursor_line()) +
                      ", " + _("column ") + std::to_string(editor_->cursor_column());
    status_->copy_label(pos.c_str());
    const FileText &f = doc_->file_info();
    std::string eol = f.eol == "crlf" ? "CR+LF" : f.eol == "cr" ? "CR" : "LF";
    std::string fmt = f.encoding + "  " + eol + "  ";
    format_->copy_label(fmt.c_str());
}

// True if the text may be thrown away (saved, or the user says so).
bool PadWindow::may_discard() {
    if (!doc_->modified())
        return true;
    int r = ask_choice(_("Save the changes to \"%s\"?"), _("Cancel"), _("Save"),
                                _("Discard"), doc_->display_name().c_str());
    if (r == 1)
        return save();
    return r == 2;
}

void PadWindow::clear_document() {
    doc_->clear();
    editor_->go_to(0);
    update_status();
}

bool PadWindow::save_to(const std::string &path) {
    std::string err;
    int lost = 0;
    if (!doc_->save(path, err, lost)) {
        ask_alert(_("Could not save \"%s\":\n%s"),
                           path.empty() ? doc_->path().c_str() : path.c_str(), err.c_str());
        return false;
    }
    if (lost > 0)
        ask_alert(_("Saved, but %d characters do not exist in the encoding of the file."),
                           lost);
    update_title();
    update_status();
    return true;
}

bool PadWindow::save() {
    if (doc_->path().empty())
        return save_as();
    if (doc_->changed_on_disk() &&
        ask_choice(_("\"%s\" was changed by another program.\nOverwrite it?"),
                            _("Cancel"), _("Overwrite"), nullptr,
                            doc_->display_name().c_str()) != 1)
        return false;
    return save_to("");
}

std::string PadWindow::current_dir() const {
    return doc_->path().empty() ? std::string(".") : fs::path(doc_->path()).parent_path().string();
}

bool PadWindow::save_as() {
    Fl_Native_File_Chooser fc;
    fc.title(_("Save File As"));
    fc.type(Fl_Native_File_Chooser::BROWSE_SAVE_FILE);
    fc.options(Fl_Native_File_Chooser::SAVEAS_CONFIRM | Fl_Native_File_Chooser::NEW_FOLDER);
    if (!program_.file_filter.empty())
        fc.filter(program_.file_filter.c_str());
    std::string dir = current_dir();
    fc.directory(dir.c_str());
    std::string name = doc_->path().empty() ? "" : fs::path(doc_->path()).filename().string();
    fc.preset_file(name.c_str());
    if (fc.show() != 0)
        return false;
    std::string path = fc.filename();
    if (!program_.default_extension.empty() && fs::path(path).extension().empty()) {
        path += program_.default_extension;
        std::error_code ec;
        // the chooser asked about the name without the extension
        if (fs::exists(path, ec) &&
            ask_choice(_("\"%s\" already exists.\nOverwrite it?"), _("Cancel"), _("Overwrite"),
                       nullptr, fs::path(path).filename().c_str()) != 1)
            return false;
    }
    return save_to(path);
}

void PadWindow::cmd_new() {
    if (may_discard())
        clear_document();
}

void PadWindow::cmd_open() {
    if (!may_discard())
        return;
    Fl_Native_File_Chooser fc;
    fc.title(_("Open File"));
    fc.type(Fl_Native_File_Chooser::BROWSE_FILE);
    if (!program_.file_filter.empty())
        fc.filter(program_.file_filter.c_str());
    std::string dir = current_dir();
    fc.directory(dir.c_str());
    if (fc.show() == 0)
        open_file(fc.filename());
}

void PadWindow::cmd_quit() {
    if (may_discard())
        hide();
}

void PadWindow::close_cb(Fl_Widget *, void *d) {
    auto *w = static_cast<PadWindow *>(d);
    // FLTK closes a window on Escape: here Escape only closes the find bar.
    if (Fl::event() == FL_SHORTCUT && Fl::event_key() == FL_Escape) {
        w->close_find();
        return;
    }
    w->cmd_quit();
}

void PadWindow::show_find(bool replace) {
    bool was_visible = find_->visible();
    search_.open(replace);
    if (!was_visible || find_->h() != find_->wanted_height()) {
        layout();
        redraw();
    }
}

void PadWindow::close_find() {
    if (!find_->visible())
        return;
    find_->hide();
    layout();
    redraw();
    editor_->take_focus();
}

void PadWindow::find_again(bool forward) {
    if (find_->pattern().empty())
        show_find(false);
    else
        search_.find(forward, false);
}
void PadWindow::cmd_goto_line() {
    const char *r = ask_input("%s", nullptr, _("Go to line:"));
    if (!r)
        return;
    auto t = parse_goto(r, editor_->cursor_line());
    if (!t) {
        fl_beep();
        return;
    }
    editor_->go_to(position_of(doc_->buffer(), t->line, t->column));
    editor_->take_focus();
}

}  // namespace glimmer
