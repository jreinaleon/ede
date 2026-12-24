// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// EditorWindow: construction, layout, pages and the File menu.

#include "Tr.h"
#include "EditorWindow.h"

#include "App.h"
#include "Ask.h"
#include "InsertText.h"
#include "Document.h"
#include "EditorWidget.h"
#include "FindBar.h"
#include "IniFile.h"
#include "OutputPanel.h"
#include "Paths.h"
#include "Printer.h"
#include "Process.h"
#include "Scripts.h"
#include "WindowPage.h"
#include "ede-ide-config.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Menu_Bar.H>
#include <FL/Fl_Menu_Button.H>
#include <FL/Fl_Native_File_Chooser.H>
#include <FL/Fl_SVG_Image.H>
#include <FL/Fl_Tabs.H>
#include <FL/Fl_Text_Buffer.H>
#include <FL/fl_ask.H>
#include <FL/fl_draw.H>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <sstream>

#if HAVE_EDELIB
#include <edelib/ToolBar.h>
#endif

namespace fs = std::filesystem;

namespace glimmer {

namespace {

constexpr int kMenuH = 25;
constexpr int kToolbarH = 30;
constexpr int kStatusH = 22;
constexpr int kTabH = 25;
constexpr int kSplitterH = 5;
constexpr int kTextGap = 2;

// Escape a file name for use as a menu label.
std::string menu_escape(const std::string &s) {
    std::string out;
    for (char c : s) {
        if (c == '/' || c == '\\' || c == '&' || c == '_')
            out += '\\';
        out += c;
    }
    return out;
}

// An icon on a toolbar button: from the icon theme, else the one shipped with the IDE.
void set_toolbar_icon(Fl_Button *b, const char *name) {
    constexpr int kSize = 20;
#if HAVE_EDELIB
    if (edelib::button_icon(b, name, kSize))
        return;
#endif
    const auto dirs = data_dirs("toolbar");
    for (auto it = dirs.rbegin(); it != dirs.rend(); ++it) {
        Fl_SVG_Image img((*it + "/" + name + ".svg").c_str());
        if (img.fail())
            continue;
        img.resize(kSize, kSize);
        b->bind_image(img.copy());
        Fl_Image *grey = img.copy();
        grey->inactive();
        b->bind_deimage(grey);
        return;
    }
    b->copy_label(b->tooltip());  // data not installed: at least say what it does
    b->labelsize(9);
    b->align(FL_ALIGN_CLIP);
}

// Tabs that close a tab with the middle mouse button and can be dragged to reorder them.
class EditorTabs : public Fl_Tabs {
public:
    using Fl_Tabs::Fl_Tabs;
    std::function<void(Fl_Widget *)> on_middle_click;
    std::function<void()> on_reorder;
    int handle(int e) override {
        if (e == FL_PUSH) {
            dragged_ = nullptr;
            moving_ = false;
            if (Fl::event_button() == FL_MIDDLE_MOUSE) {
                Fl_Widget *w = which(Fl::event_x(), Fl::event_y());
                if (w && on_middle_click) {
                    on_middle_click(w);
                    return 1;
                }
            } else if (Fl::event_button() == FL_LEFT_MOUSE) {
                dragged_ = which(Fl::event_x(), Fl::event_y());
                over_ = dragged_;
                push_x_ = Fl::event_x();
                push_y_ = Fl::event_y();
            }
        } else if (e == FL_DRAG && dragged_) {
            if (moving_ || std::abs(Fl::event_x() - push_x_) > 8) {
                moving_ = true;
                drag_to(Fl::event_x());
                return 1;
            }
        } else if (e == FL_RELEASE && moving_) {
            Fl_Widget *w = dragged_;
            dragged_ = nullptr;
            moving_ = false;
            push(nullptr);
            if (value() != w) {
                value(w);
                set_changed();
                do_callback(FL_REASON_CHANGED);
            } else if (on_reorder) {
                on_reorder();
            }
            redraw_tabs();
            return 1;
        }
        return Fl_Tabs::handle(e);
    }

private:
    Fl_Widget *dragged_ = nullptr;
    Fl_Widget *over_ = nullptr;  // tab last passed, not to swap back and forth over it
    bool moving_ = false;
    int push_x_ = 0, push_y_ = 0;

    void redraw_tabs() {
        redraw();
        if (window())
            window()->redraw();
    }
    void drag_to(int x) {
        // the pointer may leave the row of tabs vertically: the row of the push counts
        Fl_Widget *o = which(x, push_y_);
        if (o == over_ || !o)
            return;
        over_ = o;
        if (o == dragged_)
            return;
        const int from = find(dragged_), to = find(o);
        insert(*dragged_, to > from ? to + 1 : to);
        redraw_tabs();
        if (on_reorder)
            on_reorder();
    }
};

// Draggable bar between the editor and the output panel.
class Splitter : public Fl_Box {
public:
    Splitter(int x, int y, int w, int h) : Fl_Box(x, y, w, h) { box(FL_FLAT_BOX); }
    std::function<void(int dy)> on_drag;
    int handle(int e) override {
        switch (e) {
        case FL_ENTER:
            window()->cursor(FL_CURSOR_NS);
            return 1;
        case FL_LEAVE:
            window()->cursor(FL_CURSOR_DEFAULT);
            return 1;
        case FL_PUSH:
            last_ = Fl::event_y_root();
            return 1;
        case FL_DRAG: {
            int dy = Fl::event_y_root() - last_;
            last_ = Fl::event_y_root();
            if (dy && on_drag)
                on_drag(dy);
            return 1;
        }
        case FL_RELEASE:
            return 1;
        default:
            return Fl_Box::handle(e);
        }
    }

private:
    int last_ = 0;
};

}  // namespace

// ---------------------------------------------------------------------
// Construction and layout

EditorWindow::EditorWindow(int w, int h) : Fl_Double_Window(w, h, "ede-ide") {
    Settings &s = App::instance().settings();
    begin();
    menu_ = new Fl_Menu_Bar(0, 0, w, kMenuH);
    menu_->box(FL_FLAT_BOX);
    build_toolbar();

    auto *tabs = new EditorTabs(0, kMenuH + kToolbarH, w, 200);
    tabs->on_middle_click = [this](Fl_Widget *wd) {
        for (auto &p : pages_)
            if (p->group == wd) {
                close_page(p.get());
                break;
            }
    };
    tabs->on_reorder = [this] { update_window_menu(); };
    tabs_ = tabs;
    tabs_->callback(tabs_cb, this);
    tabs_->when(FL_WHEN_CHANGED);
    tabs_->handle_overflow(Fl_Tabs::OVERFLOW_PULLDOWN);
    tabs_->end();

    findbar_ = new FindBar(0, 0, w);
    findbar_->hide();
    search_.bar = findbar_;
    search_.editor = [this] { return current_editor(); };
    search_.on_options = [](const SearchOptions &o) {
        Settings &st = App::instance().settings();
        st.search_match_case = o.match_case;
        st.search_whole_word = o.whole_word;
        st.search_regex = o.regex;
    };
    findbar_->on_find = [this](bool fwd, bool inc) { search_.find(fwd, inc); };
    findbar_->on_replace = [this] { search_.replace(); };
    findbar_->on_replace_all = [this] { search_.replace_all(); };
    findbar_->on_close = [this] { close_findbar(); };
    SearchOptions so;
    so.match_case = s.search_match_case;
    so.whole_word = s.search_whole_word;
    so.regex = s.search_regex;
    findbar_->set_options(so);

    auto *split = new Splitter(0, 0, w, kSplitterH);
    split->on_drag = [this](int dy) {
        Settings &st = App::instance().settings();
        st.output_height = std::clamp(st.output_height - dy, 40, std::max(40, this->h() - 200));
        layout();
        redraw();
    };
    splitter_ = split;

    output_ = new OutputPanel(0, 0, w, 100);
    output_->on_location = [this](const OutputLocation &loc, const std::string &dir) {
        goto_output_location(loc.file, loc.line, loc.column, dir);
    };
    output_->on_stop = [this] { cmd_stop(); };
    output_->on_terminal_exit = [this](int status) {
        flash(status == 0 ? _("Finished") : _("Finished with errors"), status != 0);
        if (EditorWidget *e = current_editor())
            if (Fl::focus() && output_->contains(Fl::focus()))
                e->take_focus();
    };
    output_->on_close = [this] { show_output(false); };

    build_statusbar();
    end();

    build_menu();
    resizable(tabs_);
    size_range(400, 300);
    callback([](Fl_Widget *wd, void *) {
        // Escape must not close the window.
        if (Fl::event() == FL_SHORTCUT && Fl::event_key() == FL_Escape)
            return;
        static_cast<EditorWindow *>(wd)->close_window();
    });
    xclass("ede-ide");
    apply_settings();
    update_recent_menu();
    update_scripts_menu();
    Fl::add_timeout(2.0, disk_check_timeout, this);
}

EditorWindow::~EditorWindow() {
    Fl::remove_timeout(flash_timeout, this);
    Fl::remove_timeout(disk_check_timeout, this);
    // Editors must let go of the buffers before the documents go away.
    for (auto &p : pages_)
        p->detach();
    build_process_.reset();
    tool_process_.reset();
}

void EditorWindow::build_toolbar() {
    toolbar_ = new Fl_Group(0, kMenuH, w(), kToolbarH);
    toolbar_->box(FL_FLAT_BOX);
    int x = 4;
    // The theme's icon, or the IDE's own when the theme has none: never a text button.
    auto button = [&](const char *icon, const char *tip, std::function<void()> fn) {
        auto *b = new Fl_Button(x, kMenuH + 2, kToolbarH - 4, kToolbarH - 4);
        b->box(FL_FLAT_BOX);
        b->down_box(FL_DOWN_BOX);
        b->tooltip(tip);
        b->clear_visible_focus();
        b->callback(menu_cb, add_action(std::move(fn)));
        set_toolbar_icon(b, icon);
        x += b->w() + 2;
    };
    auto sep = [&] { x += 8; };
    button("document-new", _("New (Ctrl+N)"), [this] { cmd_new(); });
    button("document-open", _("Open (Ctrl+O)"), [this] { cmd_open(); });
    button("document-save", _("Save (Ctrl+S)"), [this] { cmd_save(current_page()); });
    button("document-save-as", _("Save As (Ctrl+Shift+S)"), [this] { cmd_save_as(current_page()); });
    button("window-close", _("Close (Ctrl+W)"), [this] { cmd_close(); });
    button("document-print", _("Print (Ctrl+P)"), [this] { cmd_print(); });
    sep();
    button("edit-undo", _("Undo (Ctrl+Z)"), [this] { cmd_editor_key(Fl_Text_Editor::kf_undo); });
    button("edit-redo", _("Redo (Ctrl+Shift+Z)"), [this] { cmd_editor_key(Fl_Text_Editor::kf_redo); });
    sep();
    button("edit-cut", _("Cut (Ctrl+X)"), [this] { cmd_editor_key(Fl_Text_Editor::kf_cut); });
    button("edit-copy", _("Copy (Ctrl+C)"), [this] { cmd_editor_key(Fl_Text_Editor::kf_copy); });
    button("edit-paste", _("Paste (Ctrl+V)"), [this] { cmd_editor_key(Fl_Text_Editor::kf_paste); });
    button("document-properties", _("Properties (Alt+Enter)"), [this] { cmd_properties(); });
    sep();
    button("edit-find", _("Find (Ctrl+F)"), [this] { cmd_find(false); });
    button("edit-find-replace", _("Replace (Ctrl+H)"), [this] { cmd_find(true); });
    sep();
    button("run-build", _("Compile (F9)"), [this] { cmd_build("compile"); });
    button("debug-run", _("Debug"), [this] { cmd_build("debug"); });
    button("media-playback-start", _("Execute (F5)"), [this] { cmd_build("execute"); });
    button("process-stop", _("Stop"), [this] { cmd_stop(); });
    auto *filler = new Fl_Box(x, kMenuH, 1, kToolbarH);
    toolbar_->resizable(filler);
    toolbar_->end();
}

void EditorWindow::build_statusbar() {
    statusbar_ = new Fl_Group(0, 0, w(), kStatusH);
    statusbar_->box(FL_FLAT_BOX);
    int W = w();
    status_msg_ = new Fl_Box(0, 0, W - 450, kStatusH);
    status_msg_->box(FL_FLAT_BOX);
    status_msg_->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
    status_msg_->labelsize(12);
    status_pos_ = new Fl_Box(W - 450, 0, 130, kStatusH);
    status_pos_->box(FL_THIN_DOWN_BOX);
    status_pos_->labelsize(12);
    status_mode_ = new Fl_Box(W - 320, 0, 40, kStatusH);
    status_mode_->box(FL_THIN_DOWN_BOX);
    status_mode_->labelsize(12);
    status_mode_->tooltip(_("Insert or overwrite mode (Insert key)"));
    status_lang_ = new Fl_Menu_Button(W - 280, 0, 130, kStatusH);
    status_lang_->box(FL_THIN_DOWN_BOX);
    status_lang_->labelsize(12);
    status_lang_->textsize(12);
    status_lang_->tooltip(_("Language of the document (click to change)"));
    status_enc_ = new Fl_Box(W - 150, 0, 150, kStatusH);
    status_enc_->box(FL_THIN_DOWN_BOX);
    status_enc_->labelsize(12);
    status_enc_->tooltip(_("Encoding and line endings (change them in Properties, Alt+Enter)"));
    statusbar_->resizable(status_msg_);
    statusbar_->end();

    // The language button lists every language.
    status_lang_->add(_("Plain Text"), 0, [](Fl_Widget *wd, void *) {
        static_cast<EditorWindow *>(wd->window())->set_document_language(nullptr);
    });
    for (const auto &l : App::instance().languages().languages()) {
        status_lang_->add(menu_escape(l->name).c_str(), 0, [](Fl_Widget *wd, void *d) {
            static_cast<EditorWindow *>(wd->window())
                ->set_document_language(static_cast<const LanguageDef *>(d));
        }, const_cast<LanguageDef *>(l.get()));
    }
}

void EditorWindow::set_document_language(const LanguageDef *lang) {
    Page *p = current_page();
    if (!p)
        return;
    p->doc->set_language(lang, true);
    configure_editor(p);
    update_status();
}

void *EditorWindow::add_action(std::function<void()> fn, int list) {
    actions_[list].push_back(std::move(fn));
    intptr_t key = (intptr_t(list) << 24) | intptr_t(actions_[list].size() - 1);
    return reinterpret_cast<void *>(key);
}

void EditorWindow::menu_cb(Fl_Widget *w, void *data) {
    auto *win = static_cast<EditorWindow *>(w->window());
    intptr_t key = reinterpret_cast<intptr_t>(data);
    size_t list = size_t(key >> 24) & 3, idx = size_t(key & 0xFFFFFF);
    if (win && idx < win->actions_[list].size()) {
        auto fn = win->actions_[list][idx];  // copy: the action may rebuild menus
        fn();
    }
}

void EditorWindow::add_item(const char *path, int shortcut, std::function<void()> fn, int flags) {
    menu_->add(path, shortcut, menu_cb, add_action(std::move(fn)), flags);
}

void EditorWindow::set_toggle(const char *path, bool on) {
    Fl_Menu_Item *it = const_cast<Fl_Menu_Item *>(menu_->find_item(path));
    if (!it)
        return;
    if (on)
        it->set();
    else
        it->clear();
}

void EditorWindow::layout() {
    Settings &s = App::instance().settings();
    int W = w(), H = h();
    int y = 0;
    menu_->resize(0, 0, W, kMenuH);
    y += kMenuH;
    if (s.show_toolbar && !fullscreen_) {
        toolbar_->resize(0, y, W, kToolbarH);
        toolbar_->show();
        y += kToolbarH;
    } else {
        toolbar_->hide();
    }
    int bottom = H;
    if (s.show_statusbar) {
        statusbar_->resize(0, H - kStatusH, W, kStatusH);
        statusbar_->show();
        bottom -= kStatusH;
    } else {
        statusbar_->hide();
    }
    if (s.show_output) {
        int oh = std::clamp(s.output_height, 40, std::max(40, bottom - y - 120));
        output_->resize(0, bottom - oh, W, oh);
        output_->show();
        bottom -= oh;
        splitter_->resize(0, bottom - kSplitterH, W, kSplitterH);
        splitter_->show();
        bottom -= kSplitterH;
    } else {
        output_->hide();
        splitter_->hide();
    }
    if (findbar_->visible()) {
        int fh = findbar_->wanted_height();
        findbar_->resize(0, bottom - fh, W, fh);
        bottom -= fh;
    }
    int th = std::max(60, bottom - y);
    tabs_->resize(0, y, W, th);
    bool top = s.tab_position == TabPosition::Top;
    for (auto &p : pages_) {
        if (top)
            p->group->resize(0, y + kTabH, W, th - kTabH);
        else
            p->group->resize(0, y, W, th - kTabH);
    }
    init_sizes();
}

void EditorWindow::resize(int x, int y, int w, int h) {
    Fl_Double_Window::resize(x, y, w, h);
    layout();
    Settings &s = App::instance().settings();
    if (!fullscreen_ && !maximize_active() && shown()) {
        s.window_width = w;
        s.window_height = h;
    }
}

void EditorWindow::show() {
    bool first = !shown();
    Fl_Double_Window::show();
    if (first) {
        layout();
        if (App::instance().settings().window_maximized)
            maximize();
    }
}

int EditorWindow::handle(int event) {
    if (event == FL_FOCUS || event == FL_PUSH || event == FL_SHOW)
        App::instance().set_active_window(this);
    return Fl_Double_Window::handle(event);
}

// ---------------------------------------------------------------------
// Menus

void EditorWindow::build_menu() {
    // Called once; the toolbar registered its actions before.
    menu_->clear();

    // File
    add_item(_("&File/&New"), FL_COMMAND + 'n', [this] { cmd_new(); });
    add_item(_("&File/&Open..."), FL_COMMAND + 'o', [this] { cmd_open(); });
    menu_->add(_("&File/Open &Recent"), 0, nullptr, nullptr, FL_SUBMENU);
    add_item(_("&File/Re&vert"), 0, [this] { cmd_revert(); }, FL_MENU_DIVIDER);
    add_item(_("&File/&Save"), FL_COMMAND + 's', [this] { cmd_save(current_page()); });
    add_item(_("&File/Save &As..."), FL_COMMAND + FL_SHIFT + 's', [this] { cmd_save_as(current_page()); });
    add_item(_("&File/Sa&ve All"), FL_COMMAND + FL_ALT + 's', [this] { cmd_save_all(); },
             FL_MENU_DIVIDER);
    add_item(_("&File/&Print..."), FL_COMMAND + 'p', [this] { cmd_print(); }, FL_MENU_DIVIDER);
    add_item(_("&File/Sess&ion/&Open Session..."), 0, [this] { cmd_open_session(); });
    add_item(_("&File/Sess&ion/&Save Session As..."), 0, [this] { cmd_save_session(); });
    menu_->mode(menu_->find_index(_("&File/Sess&ion")), FL_SUBMENU | FL_MENU_DIVIDER);
    add_item(_("&File/&Close"), FL_COMMAND + 'w', [this] { cmd_close(); });
    add_item(_("&File/C&lose All"), FL_COMMAND + FL_SHIFT + 'w', [this] { cmd_close_all(); },
             FL_MENU_DIVIDER);
    add_item(_("&File/&Quit"), FL_COMMAND + 'q', [this] { cmd_quit(); });

    // Edit
    add_item(_("&Edit/&Undo"), FL_COMMAND + 'z', [this] { cmd_editor_key(Fl_Text_Editor::kf_undo); });
    add_item(_("&Edit/&Redo"), FL_COMMAND + FL_SHIFT + 'z',
             [this] { cmd_editor_key(Fl_Text_Editor::kf_redo); });
    add_item(_("&Edit/Redo (Ctrl+Y)"), FL_COMMAND + 'y',
             [this] { cmd_editor_key(Fl_Text_Editor::kf_redo); }, FL_MENU_INVISIBLE);
    menu_->mode(menu_->find_index(_("&Edit/&Redo")), FL_MENU_DIVIDER);
    add_item(_("&Edit/Cu&t"), FL_COMMAND + 'x', [this] { cmd_editor_key(Fl_Text_Editor::kf_cut); });
    add_item(_("&Edit/&Copy"), FL_COMMAND + 'c', [this] { cmd_editor_key(Fl_Text_Editor::kf_copy); });
    add_item(_("&Edit/&Paste"), FL_COMMAND + 'v', [this] { cmd_editor_key(Fl_Text_Editor::kf_paste); });
    add_item(_("&Edit/C&lear"), 0, [this] { cmd_clear_selection(); }, FL_MENU_DIVIDER);
    add_item(_("&Edit/&Bookmark Line"), FL_COMMAND + 'b', [this] { cmd_toggle_bookmark(); });
    add_item(_("&Edit/Clear Boo&kmarks"), 0, [this] { cmd_clear_bookmarks(); }, FL_MENU_DIVIDER);
    add_item(_("&Edit/Clear Li&ne"), FL_COMMAND + 'd', [this] { cmd_clear_line(0); });
    add_item(_("&Edit/Clear to Line &Start"), 0, [this] { cmd_clear_line(1); });
    add_item(_("&Edit/Clear to Line &End"), FL_COMMAND + 'k', [this] { cmd_clear_line(2); },
             FL_MENU_DIVIDER);
    add_item(_("&Edit/Select &All"), FL_COMMAND + 'a',
             [this] { cmd_editor_key(Fl_Text_Editor::kf_select_all); });
    add_item(_("&Edit/Select L&ine"), FL_COMMAND + 'l', [this] {
        if (EditorWidget *e = current_editor())
            e->select_line();
    });
    add_item(_("&Edit/Select Current &Word"), 0, [this] {
        if (EditorWidget *e = current_editor())
            e->select_word();
    }, FL_MENU_DIVIDER);
    add_item(_("&Edit/&Indent"), FL_COMMAND + ']', [this] {
        if (EditorWidget *e = current_editor())
            e->indent_selection(false);
    });
    add_item(_("&Edit/U&nindent"), FL_COMMAND + '[', [this] {
        if (EditorWidget *e = current_editor())
            e->indent_selection(true);
    });
    add_item(_("&Edit/Toggle Co&mment"), FL_COMMAND + '/', [this] {
        if (EditorWidget *e = current_editor())
            e->toggle_comment_selection();
    }, FL_MENU_DIVIDER);
    add_item(_("&Edit/P&roperties..."), FL_ALT + FL_Enter, [this] { cmd_properties(); });

    // Search
    add_item(_("&Search/&Find..."), FL_COMMAND + 'f', [this] { cmd_find(false); });
    add_item(_("&Search/Find &Next"), FL_COMMAND + 'g', [this] { cmd_find_again(true); });
    add_item(_("&Search/Find Next (F3)"), FL_F + 3, [this] { cmd_find_again(true); },
             FL_MENU_INVISIBLE);
    add_item(_("&Search/Find Pre&vious"), FL_COMMAND + FL_SHIFT + 'g',
             [this] { cmd_find_again(false); });
    add_item(_("&Search/Find Previous (Shift+F3)"), FL_SHIFT + FL_F + 3,
             [this] { cmd_find_again(false); }, FL_MENU_INVISIBLE);
    add_item(_("&Search/&Replace..."), FL_COMMAND + 'h', [this] { cmd_find(true); },
             FL_MENU_DIVIDER);
    add_item(_("&Search/&Go to Line..."), FL_COMMAND + 'i', [this] { cmd_goto_line(); });
    add_item(_("&Search/Search &Man Pages..."), 0, [this] { cmd_man_page(); }, FL_MENU_DIVIDER);
    add_item(_("&Search/&Previous Bookmark"), FL_ALT + FL_Up, [this] { cmd_goto_bookmark(false); });
    add_item(_("&Search/&Next Bookmark"), FL_ALT + FL_Down, [this] { cmd_goto_bookmark(true); },
             FL_MENU_DIVIDER);
    add_item(_("&Search/Match &Bracket"), FL_COMMAND + 'm', [this] {
        if (EditorWidget *e = current_editor())
            e->jump_to_bracket(false);
    });
    add_item(_("&Search/Select &To Bracket"), FL_COMMAND + FL_SHIFT + 'm', [this] {
        if (EditorWidget *e = current_editor())
            e->jump_to_bracket(true);
    });

    // Insert
    add_item(_("&Insert/Filter Through &Command..."), 0, [this] { cmd_filter(false); });
    add_item(_("&Insert/&Shell Output..."), 0, [this] { cmd_filter(true); });
    add_item(_("&Insert/&File..."), 0, [this] { cmd_insert_file(); });
    add_item(_("&Insert/C&olor..."), 0, [this] { cmd_insert_color(); }, FL_MENU_DIVIDER);
    add_item(_("&Insert/Common &Text/ChangeLog &Entry"), 0, [this] {
        Settings &st = App::instance().settings();
        insert_text(text_changelog_entry(st.name, st.email));
    });
    add_item(_("&Insert/Common &Text/&Date && Time"), 0, [this] { insert_text(text_date_time()); });
    add_item(_("&Insert/Common &Text/&User Name"), 0, [this] { insert_text(user_login_name()); });
    add_item(_("&Insert/Common &Text/&Name"), 0, [this] {
        Settings &st = App::instance().settings();
        insert_text(st.name.empty() ? user_real_name() : st.name);
    });
    add_item(_("&Insert/Common &Text/Email &Address"), 0, [this] {
        Settings &st = App::instance().settings();
        if (st.email.empty())
            flash(_("Set your e-mail address in Settings > Preferences"), true);
        else
            insert_text(st.email);
    }, FL_MENU_DIVIDER);
    struct Notice {
        const char *label;
        License lic;
        CommentStyle style;
    };
    static const Notice notices[] = {
        {_("&Insert/Common &Text/GPL Notice"), License::GPL, CommentStyle::Auto},
        {_("&Insert/Common &Text/GPL Notice (C)"), License::GPL, CommentStyle::C},
        {_("&Insert/Common &Text/GPL Notice (C++)"), License::GPL, CommentStyle::Cpp},
        {_("&Insert/Common &Text/GPL Notice (#)"), License::GPL, CommentStyle::Hash},
        {_("&Insert/Common &Text/LGPL Notice"), License::LGPL, CommentStyle::Auto},
        {_("&Insert/Common &Text/LGPL Notice (C)"), License::LGPL, CommentStyle::C},
        {_("&Insert/Common &Text/LGPL Notice (C++)"), License::LGPL, CommentStyle::Cpp},
        {_("&Insert/Common &Text/LGPL Notice (#)"), License::LGPL, CommentStyle::Hash},
    };
    for (const auto &n : notices) {
        add_item(n.label, 0, [this, n] {
            Document *d = current_document();
            const LanguageDef *l = d ? d->language() : nullptr;
            insert_text(text_license_notice(n.lic, n.style, l ? l->line_comment : "",
                                            l ? l->block_comment_start : ""));
        }, n.style == CommentStyle::Hash && n.lic == License::GPL ? FL_MENU_DIVIDER : 0);
    }

    // Build
    add_item(_("&Build/&Compile"), FL_F + 9, [this] { cmd_build("compile"); });
    add_item(_("&Build/&Debug"), 0, [this] { cmd_build("debug"); });
    add_item(_("&Build/&Execute"), FL_F + 5, [this] { cmd_build("execute"); });
    add_item(_("&Build/&Stop"), 0, [this] { cmd_stop(); }, FL_MENU_DIVIDER);
    add_item(_("&Build/&Next Message"), FL_F + 8, [this] {
        show_output(true);
        if (!output_->next_location(true))
            flash(_("No messages with a location"));
    });
    add_item(_("&Build/&Previous Message"), FL_SHIFT + FL_F + 8, [this] {
        show_output(true);
        if (!output_->next_location(false))
            flash(_("No messages with a location"));
    }, FL_MENU_DIVIDER);
    add_item(_("&Build/Build &Commands..."), 0, [this] { cmd_build_settings(); });

    // Scripts (filled by update_scripts_menu)
    menu_->add(_("Sc&ripts"), 0, nullptr, nullptr, FL_SUBMENU);

    // View
    add_item(_("&View/&Toolbar"), 0, [this] { cmd_toggle_view(App::instance().settings().show_toolbar, _("&View/&Toolbar")); }, FL_MENU_TOGGLE);
    add_item(_("&View/&Status Bar"), 0, [this] { cmd_toggle_view(App::instance().settings().show_statusbar, _("&View/&Status Bar")); }, FL_MENU_TOGGLE);
    add_item(_("&View/&Output Panel"), FL_COMMAND + FL_ALT + 'o', [this] {
        show_output(!App::instance().settings().show_output);
    }, FL_MENU_TOGGLE | FL_MENU_DIVIDER);
    add_item(_("&View/&Line Numbers"), 0, [this] { cmd_toggle_view(App::instance().settings().line_numbers, _("&View/&Line Numbers")); }, FL_MENU_TOGGLE);
    add_item(_("&View/&Highlight Current Line"), 0, [this] { cmd_toggle_view(App::instance().settings().highlight_line, _("&View/&Highlight Current Line")); }, FL_MENU_TOGGLE);
    add_item(_("&View/&Wrap Lines"), 0, [this] { cmd_toggle_view(App::instance().settings().wrap_lines, _("&View/&Wrap Lines")); }, FL_MENU_TOGGLE);
    add_item(_("&View/Syntax H&ighlighting"), 0, [this] { cmd_toggle_view(App::instance().settings().syntax_highlight, _("&View/Syntax H&ighlighting")); }, FL_MENU_TOGGLE);
    add_item(_("&View/Show Right &Margin"), 0, [this] { cmd_toggle_view(App::instance().settings().show_right_margin, _("&View/Show Right &Margin")); }, FL_MENU_TOGGLE | FL_MENU_DIVIDER);
    add_item(_("&View/Zoom &In"), FL_COMMAND + '=', [this] { cmd_zoom(1); });
    add_item(_("&View/Zoom In (Ctrl++)"), FL_COMMAND + '+', [this] { cmd_zoom(1); }, FL_MENU_INVISIBLE);
    add_item(_("&View/Zoom &Out"), FL_COMMAND + '-', [this] { cmd_zoom(-1); });
    add_item(_("&View/&Normal Size"), FL_COMMAND + '0', [this] { cmd_zoom(0); }, FL_MENU_DIVIDER);
    add_item(_("&View/&Fullscreen"), FL_F + 11, [this] { cmd_fullscreen(); }, FL_MENU_TOGGLE);

    // Settings
    add_item(_("Se&ttings/&Preferences..."), FL_COMMAND + ',', [this] { cmd_preferences(); });

    // Window (the list of files is added by update_window_menu)
    add_item(_("&Window/New Main &Window"), FL_COMMAND + FL_SHIFT + 'n', [] {
        EditorWindow *w = App::instance().new_window();
        w->new_document();
        w->show();
    }, FL_MENU_DIVIDER);
    add_item(_("&Window/&Previous File"), FL_COMMAND + FL_Page_Up, [this] {
        int n = tabs_->children();
        if (n < 2)
            return;
        int i = tabs_->find(tabs_->value());
        tabs_->value(tabs_->child((i + n - 1) % n));
        page_changed();
    });
    add_item(_("&Window/&Next File"), FL_COMMAND + FL_Page_Down, [this] {
        int n = tabs_->children();
        if (n < 2)
            return;
        int i = tabs_->find(tabs_->value());
        tabs_->value(tabs_->child((i + 1) % n));
        page_changed();
    });
    add_item(_("&Window/Move File &Backward"), FL_COMMAND + FL_SHIFT + FL_Page_Up, [this] {
        Fl_Widget *v = tabs_->value();
        int i = tabs_->find(v);
        if (i > 0) {
            tabs_->insert(*v, i - 1);
            tabs_->value(v);
            tabs_->redraw();
            update_window_menu();
        }
    });
    add_item(_("&Window/Move File &Forward"), FL_COMMAND + FL_SHIFT + FL_Page_Down, [this] {
        Fl_Widget *v = tabs_->value();
        int i = tabs_->find(v);
        if (i >= 0 && i + 1 < tabs_->children()) {
            tabs_->insert(*v, i + 2);
            tabs_->value(v);
            tabs_->redraw();
            update_window_menu();
        }
    }, FL_MENU_DIVIDER);

    // Help
    add_item(_("&Help/&About ede-ide"), 0, [this] { cmd_about(); });
}

// ---------------------------------------------------------------------
// Pages

EditorWindow::Page *EditorWindow::current_page() const {
    Fl_Widget *v = tabs_->value();
    for (const auto &p : pages_)
        if (p->group == v)
            return p.get();
    return nullptr;
}

Document *EditorWindow::current_document() const {
    Page *p = current_page();
    return p ? p->doc.get() : nullptr;
}

EditorWidget *EditorWindow::current_editor() const {
    Page *p = current_page();
    return p ? p->editor : nullptr;
}

EditorWindow::Page *EditorWindow::page_for(Document *doc) const {
    for (const auto &p : pages_)
        if (p->doc.get() == doc)
            return p.get();
    return nullptr;
}

EditorWindow::Page *EditorWindow::page_for_path(const std::string &path) const {
    std::error_code ec;
    for (const auto &p : pages_) {
        const std::string &dp = p->doc->path();
        if (dp.empty())
            continue;
        if (dp == path || fs::equivalent(dp, path, ec))
            return p.get();
    }
    return nullptr;
}

int EditorWindow::document_count() const { return int(pages_.size()); }

EditorWindow::Page *EditorWindow::add_page(std::unique_ptr<Document> doc) {
    auto page = std::make_unique<Page>();
    Page *p = page.get();
    p->doc = std::move(doc);
    tabs_->begin();
    Settings &s = App::instance().settings();
    int ty = tabs_->y(), th = tabs_->h();
    bool top = s.tab_position == TabPosition::Top;
    p->group = new Fl_Group(tabs_->x(), top ? ty + kTabH : ty, tabs_->w(), th - kTabH);
    p->group->box(FL_FLAT_BOX);
    p->group->labelsize(12);
    p->group->when(FL_WHEN_CLOSED);
    p->group->callback(page_close_cb, this);
    // A few pixels between the tab row and the first line of text.
    p->editor = new EditorWidget(p->group->x(), p->group->y() + kTextGap, p->group->w(),
                                 p->group->h() - kTextGap, p->doc.get());
    p->group->resizable(p->editor);
    p->group->end();
    tabs_->end();

    Document *d = p->doc.get();
    EditorWidget *ed = p->editor;
    d->on_status_change = [this, p] {
        update_tab_label(p);
        if (p == current_page()) {
            update_title();
            update_status();
        }
    };
    d->on_restyle = [ed](int a, int b) { ed->redisplay_range(a, b); };
    ed->on_cursor_change = [this, p] {
        if (p == current_page())
            update_status();
    };
    ed->on_files_dropped = [this](const std::vector<std::string> &files) {
        for (const auto &f : files)
            open_file(f);
    };
    pages_.push_back(std::move(page));
    configure_editor(p);
    update_tab_label(p);
    activate_page(p);
    update_window_menu();
    return p;
}

void EditorWindow::activate_page(Page *p) {
    if (!p)
        return;
    tabs_->value(p->group);
    page_changed();
}

void EditorWindow::page_changed() {
    Page *p = current_page();
    if (p) {
        p->editor->take_focus();
        p->editor->update_cursor_state(true);
    }
    update_title();
    update_status();
    update_window_menu();
    if (p && p->doc->changed_on_disk())
        Fl::add_timeout(0.0, [](void *d) { static_cast<EditorWindow *>(d)->check_disk_changes(); }, this);
}

void EditorWindow::tabs_cb(Fl_Widget *, void *data) {
    static_cast<EditorWindow *>(data)->page_changed();
}

void EditorWindow::page_close_cb(Fl_Widget *w, void *data) {
    if (Fl::callback_reason() != FL_REASON_CLOSED)
        return;
    auto *win = static_cast<EditorWindow *>(data);
    for (auto &p : win->pages_)
        if (p->group == w) {
            win->close_page(p.get());
            return;
        }
}

void EditorWindow::update_tab_label(Page *p) {
    std::string label = p->doc->display_name();
    if (p->doc->modified())
        label = "*" + label;
    // '@' starts a symbol in FLTK labels; double it.
    std::string safe;
    for (char c : label) {
        safe += c;
        if (c == '@')
            safe += '@';
    }
    if (safe != p->label) {
        p->label = safe;
        p->group->copy_label(safe.c_str());
        p->group->tooltip(nullptr);
        tabs_->redraw();
    }
}

void EditorWindow::update_title() {
    Document *d = current_document();
    std::string t;
    if (d) {
        if (d->modified())
            t += "*";
        if (App::instance().settings().full_path_in_title && !d->path().empty())
            t += tilde_path(d->path());
        else
            t += d->display_name();
        t += " - ";
    }
    t += "ede-ide";
    copy_label(t.c_str());
}

void EditorWindow::update_status() {
    Page *p = current_page();
    if (!p) {
        status_pos_->copy_label("");
        status_mode_->copy_label("");
        status_lang_->copy_label("");
        status_enc_->copy_label("");
        return;
    }
    EditorWidget *e = p->editor;
    char buf[64];
    int s = 0, en = 0;
    if (p->doc->buffer()->selection_position(&s, &en) && en > s) {
        int chars = p->doc->buffer()->count_displayed_characters(s, en);
        std::snprintf(buf, sizeof buf, _("Ln %d, Col %d (%d sel)"), e->cursor_line(),
                      e->cursor_column(), chars);
    } else {
        std::snprintf(buf, sizeof buf, _("Ln %d, Col %d"), e->cursor_line(), e->cursor_column());
    }
    if (!status_pos_->label() || std::string(status_pos_->label()) != buf)
        status_pos_->copy_label(buf);
    const char *mode = e->insert_mode() ? "INS" : "OVR";
    if (!status_mode_->label() || std::string(status_mode_->label()) != mode)
        status_mode_->copy_label(mode);
    const LanguageDef *l = p->doc->language();
    std::string lang = l ? l->name : _("Plain Text");
    if (!status_lang_->label() || lang != status_lang_->label())
        status_lang_->copy_label(lang.c_str());
    FileText &fi = p->doc->file_info();
    std::string enc = fi.encoding == "UTF-8" ? (fi.bom ? "UTF-8 BOM" : "UTF-8") : "Windows-1252";
    enc += fi.eol == "crlf" ? "  CRLF" : fi.eol == "cr" ? "  CR" : "  LF";
    if (!status_enc_->label() || enc != status_enc_->label())
        status_enc_->copy_label(enc.c_str());
}

void EditorWindow::flash(const std::string &text, bool error) {
    status_msg_->copy_label(("  " + text).c_str());
    status_msg_->labelcolor(error ? FL_RED : FL_FOREGROUND_COLOR);
    status_msg_->redraw();
    Fl::remove_timeout(flash_timeout, this);
    Fl::add_timeout(error ? 8.0 : 5.0, flash_timeout, this);
    if (error && !App::instance().settings().show_statusbar)
        ask_alert("%s", text.c_str());
}

void EditorWindow::flash_timeout(void *data) {
    auto *w = static_cast<EditorWindow *>(data);
    w->status_msg_->copy_label("");
    w->status_msg_->redraw();
}

// Apply preferences and the document language to an editor.
void EditorWindow::configure_editor(Page *p) {
    App &app = App::instance();
    Settings &s = app.settings();
    const ColorScheme &cs = app.scheme();
    EditorWidget *e = p->editor;
    Document *d = p->doc.get();
    const LanguageDef *l = d->language();

    p->group->color(cs.background);
    e->highlight_data(d->style_buffer(), app.style_table(), app.style_table_size(), 'A',
                      nullptr, nullptr);
    e->textfont(app.editor_font());
    e->textsize(s.font_size);
    e->textcolor(cs.styles[0]);
    e->color(cs.background, cs.selection);
    e->cursor_color(cs.cursor);
    e->linenumber_font(app.editor_font());
    e->linenumber_size(std::max(8, s.font_size - 2));
    e->linenumber_fgcolor(cs.line_number_fg);
    e->linenumber_bgcolor(cs.line_number_bg);
    e->set_line_numbers(s.line_numbers);
    e->wrap_mode(s.wrap_lines ? Fl_Text_Display::WRAP_AT_BOUNDS : Fl_Text_Display::WRAP_NONE, 0);
    e->margin_color = cs.margin;
    e->highlight_current_line = s.highlight_line;
    e->current_line_color = cs.current_line;
    e->show_margin = s.show_right_margin;
    e->margin_column = s.right_margin;
    e->bracket_match = s.bracket_match;
    e->smart_home_end = s.smart_home_end;

    // Indentation: document properties, then language, then preferences.
    int tw = d->tab_width.value_or(l && l->tab_width ? *l->tab_width : s.tab_width);
    bool sp = d->use_spaces.value_or(l && l->use_spaces ? *l->use_spaces : s.insert_spaces);
    bool ai = d->auto_indent.value_or(l && l->auto_indent ? *l->auto_indent : s.auto_indent);
    e->indent.tab_width = tw;
    e->indent.use_spaces = sp;
    e->auto_indent = ai;
    e->indent_after = l ? &l->indent_after : nullptr;
    // Tab stops are counted in spaces of the text font.
    if (d->buffer()->tab_distance() != tw)
        d->buffer()->tab_distance(tw);

    d->set_highlight_current_line(s.highlight_line);
    d->highlighter().set_enabled(s.syntax_highlight);
    d->schedule_highlight();
    e->redraw();
}

void EditorWindow::apply_settings() {
    Settings &s = App::instance().settings();
    const ColorScheme &cs = App::instance().scheme();
    // The selected tab takes the editor colour, unless that is too dark
    // for the black tab labels.
    uchar r, g, b;
    Fl::get_color(cs.background, r, g, b);
    tabs_->selection_color(r + g + b > 3 * 128 ? cs.background : FL_BACKGROUND2_COLOR);
    for (auto &p : pages_)
        configure_editor(p.get());
    set_toggle(_("&View/&Toolbar"), s.show_toolbar);
    set_toggle(_("&View/&Status Bar"), s.show_statusbar);
    set_toggle(_("&View/&Output Panel"), s.show_output);
    set_toggle(_("&View/&Line Numbers"), s.line_numbers);
    set_toggle(_("&View/&Highlight Current Line"), s.highlight_line);
    set_toggle(_("&View/&Wrap Lines"), s.wrap_lines);
    set_toggle(_("&View/Syntax H&ighlighting"), s.syntax_highlight);
    set_toggle(_("&View/Show Right &Margin"), s.show_right_margin);
    layout();
    update_title();
    update_status();
    redraw();
}

void EditorWindow::detect_language(Document *doc) {
    if (doc->language_explicit())
        return;
    const LanguageDef *l = doc->path().empty()
                               ? nullptr
                               : App::instance().languages().for_filename(doc->path());
    if (!l && !doc->path().empty()) {
        // "#!/bin/sh" and friends.
        std::string first = buffer_text(doc->buffer(), 0, doc->buffer()->line_end(0));
        auto &langs = App::instance().languages();
        if (first.rfind("#!", 0) == 0) {
            if (first.find("python") != std::string::npos)
                l = langs.by_id("python");
            else if (first.find("perl") != std::string::npos)
                l = langs.by_id("perl");
            else if (first.find("ruby") != std::string::npos)
                l = langs.by_id("ruby");
            else if (first.find("lua") != std::string::npos)
                l = langs.by_id("lua");
            else if (first.find("sh") != std::string::npos)
                l = langs.by_id("bash");
        } else if (first.rfind("<?xml", 0) == 0) {
            l = langs.by_id("xml");
        }
    }
    if (l != doc->language())
        doc->set_language(l, false);
}

// ---------------------------------------------------------------------
// Opening, saving and closing

Document *EditorWindow::new_document() {
    auto doc = std::make_unique<Document>();
    doc->set_untitled_number(App::instance().next_untitled());
    Page *p = add_page(std::move(doc));
    return p->doc.get();
}

bool EditorWindow::open_file(const std::string &path_in, int line, int column) {
    std::string path = absolute_path(path_in);
    if (Page *existing = page_for_path(path)) {
        activate_page(existing);
        if (line > 0)
            existing->editor->go_to(position_of(existing->doc->buffer(), line, std::max(1, column)));
        return true;
    }
    std::error_code ec;
    if (fs::is_directory(path, ec)) {
        ask_alert(_("\"%s\" is a folder."), path.c_str());
        return false;
    }
    // Reuse an empty, untouched "Untitled" document.
    Page *reuse = nullptr;
    if (Page *cur = current_page(); cur && cur->doc->path().empty() && !cur->doc->modified() &&
                                    cur->doc->buffer()->length() == 0)
        reuse = cur;

    auto doc = std::make_unique<Document>();
    bool exists = fs::exists(path, ec);
    if (exists) {
        std::string err;
        if (!doc->load(path, err)) {
            ask_alert(_("Could not open \"%s\":\n%s"), path.c_str(), err.c_str());
            App::instance().remove_recent(path);
            return false;
        }
    } else {
        // A new file: it is created when saved.
        doc->set_new_path(path);
    }
    Document *d = doc.get();
    detect_language(d);
    Page *p = add_page(std::move(doc));
    if (reuse)
        close_page(reuse);
    activate_page(p);
    if (exists) {
        App::instance().add_recent(path);
        if (d->file_info().had_nul)
            flash(_("The file contained NUL bytes; they were replaced by spaces"), true);
        else if (d->file_info().encoding != "UTF-8")
            flash(_("Not UTF-8: read as Windows-1252 and saved the same way"));
    } else {
        flash(_("New file: ") + tilde_path(path));
    }
    if (line > 0)
        p->editor->go_to(position_of(d->buffer(), line, std::max(1, column)));
    return true;
}

bool EditorWindow::maybe_save(Page *p) {
    if (!p->doc->modified())
        return true;
    activate_page(p);
    int r = ask_choice(_("Save the changes to \"%s\" before closing?\n\n"
                      "Your changes will be lost if you don't save them."),
                      _("Cancel"), _("Save"), _("Don't Save"), p->doc->display_name().c_str());
    if (r == 0)
        return false;
    if (r == 1)
        return cmd_save(p);
    return true;
}

bool EditorWindow::close_page(Page *p) {
    if (!p || !maybe_save(p))
        return false;
    int idx = tabs_->find(p->group);
    p->detach();
    tabs_->remove(p->group);
    Fl::delete_widget(p->group);
    std::erase_if(pages_, [p](const std::unique_ptr<Page> &x) { return x.get() == p; });
    // Show the neighbour of the closed tab.
    int n = tabs_->children();
    if (n > 0) {
        tabs_->value(tabs_->child(std::min(idx, n - 1)));
        page_changed();
    } else {
        update_title();
        update_status();
        update_window_menu();
    }
    tabs_->redraw();
    return true;
}

bool EditorWindow::close_all_documents() {
    // Ask about every unsaved document first, then close them all.
    for (auto &p : pages_)
        if (!maybe_save(p.get()))
            return false;
    while (!pages_.empty()) {
        Page *p = pages_.back().get();
        p->doc->set_modified(false);
        close_page(p);
    }
    return true;
}

bool EditorWindow::close_window() {
    App &app = App::instance();
    // The last window remembers its files for the next start.
    if (app.windows().size() == 1)
        save_session(app.last_session_file());
    if (!close_all_documents())
        return false;
    if (build_process_ && build_process_->running())
        build_process_->stop();
    Settings &s = app.settings();
    s.window_maximized = maximize_active();
    hide();
    app.window_closed(this);
    return true;
}

void EditorWindow::cmd_new() { new_document(); }

void EditorWindow::cmd_open() {
    Fl_Native_File_Chooser fc;
    fc.title(_("Open File"));
    fc.type(Fl_Native_File_Chooser::BROWSE_MULTI_FILE);
    std::string dir = document_dir(current_document());
    fc.directory(dir.c_str());
    if (fc.show() != 0)
        return;
    for (int i = 0; i < fc.count(); i++)
        open_file(fc.filename(i));
}

bool EditorWindow::cmd_save(Page *p) {
    if (!p)
        return false;
    Document *d = p->doc.get();
    if (d->path().empty())
        return cmd_save_as(p);
    if (d->changed_on_disk()) {
        int r = ask_choice(_("\"%s\" was changed by another program.\n"
                          "Save anyway and overwrite those changes?"),
                          _("Cancel"), _("Overwrite"), nullptr, d->display_name().c_str());
        if (r != 1)
            return false;
    }
    std::string err;
    int lost = 0;
    if (!d->save("", err, lost)) {
        ask_alert(_("Could not save \"%s\":\n%s"), d->path().c_str(), err.c_str());
        return false;
    }
    App::instance().add_recent(d->path());
    if (lost > 0)
        flash(std::to_string(lost) + _(" character(s) could not be written in ") +
                  d->file_info().encoding + _(" and were saved as '?'"),
              true);
    else
        flash(_("Saved ") + tilde_path(d->path()));
    return true;
}

bool EditorWindow::cmd_save_as(Page *p) {
    if (!p)
        return false;
    Document *d = p->doc.get();
    Fl_Native_File_Chooser fc;
    fc.title(_("Save File As"));
    fc.type(Fl_Native_File_Chooser::BROWSE_SAVE_FILE);
    fc.options(Fl_Native_File_Chooser::SAVEAS_CONFIRM | Fl_Native_File_Chooser::NEW_FOLDER);
    std::string dir = document_dir(d);
    fc.directory(dir.c_str());
    std::string name = d->path().empty() ? d->display_name() : fs::path(d->path()).filename().string();
    fc.preset_file(name.c_str());
    if (fc.show() != 0)
        return false;
    std::string path = fc.filename();
    if (Page *other = page_for_path(path); other && other != p) {
        ask_alert(_("\"%s\" is open in another tab. Close it first."), path.c_str());
        return false;
    }
    std::string err;
    int lost = 0;
    if (!d->save(path, err, lost)) {
        ask_alert(_("Could not save \"%s\":\n%s"), path.c_str(), err.c_str());
        return false;
    }
    App::instance().add_recent(path);
    detect_language(d);
    configure_editor(p);
    update_tab_label(p);
    update_title();
    update_status();
    update_window_menu();
    flash(_("Saved ") + tilde_path(path));
    return true;
}

void EditorWindow::cmd_save_all() {
    int saved = 0;
    for (auto &p : pages_) {
        if (!p->doc->modified())
            continue;
        if (!cmd_save(p.get()))
            return;
        saved++;
    }
    flash(saved ? _("Saved ") + std::to_string(saved) + _(" file(s)") : _("Nothing to save"));
}

void EditorWindow::cmd_revert() {
    Page *p = current_page();
    if (!p)
        return;
    Document *d = p->doc.get();
    std::error_code ec;
    if (d->path().empty() || !fs::exists(d->path(), ec)) {
        ask_alert(_("This document has not been saved yet."));
        return;
    }
    if (d->modified() &&
        ask_choice(_("Revert \"%s\" to the saved version?\nYour changes will be lost."), _("Cancel"),
                  _("Revert"), nullptr, d->display_name().c_str()) != 1)
        return;
    int line = p->editor->cursor_line();
    std::string err;
    if (!d->revert(err)) {
        ask_alert(_("Could not reload \"%s\":\n%s"), d->path().c_str(), err.c_str());
        return;
    }
    p->editor->go_to(position_of(d->buffer(), line, 1));
    flash(_("Reverted ") + d->display_name());
}

void EditorWindow::check_disk_changes() {
    if (checking_disk_)
        return;
    Page *p = current_page();
    if (!p || !p->doc->changed_on_disk())
        return;
    checking_disk_ = true;
    Document *d = p->doc.get();
    int r;
    if (d->modified())
        r = ask_choice(_("\"%s\" was changed by another program, and you have unsaved changes.\n"
                      "Reload it and lose your changes?"),
                      _("Keep Mine"), _("Reload"), nullptr, d->display_name().c_str());
    else
        r = ask_choice(_("\"%s\" was changed by another program.\nReload it?"), _("Keep This Version"),
                      _("Reload"), nullptr, d->display_name().c_str());
    // The page may be gone if the dialog let other events run.
    if (page_for(d)) {
        if (r == 1) {
            int line = p->editor->cursor_line();
            std::string err;
            if (d->revert(err))
                p->editor->go_to(position_of(d->buffer(), line, 1));
            else
                ask_alert(_("Could not reload \"%s\":\n%s"), d->path().c_str(), err.c_str());
        } else {
            d->forget_disk_change();
        }
    }
    checking_disk_ = false;
}

void EditorWindow::disk_check_timeout(void *data) {
    auto *w = static_cast<EditorWindow *>(data);
    // Only when this window is in front, like most editors do.
    if (w->shown() && w->visible() && Fl::focus() && Fl::focus()->window() == w)
        w->check_disk_changes();
    Fl::repeat_timeout(2.0, disk_check_timeout, data);
}

void EditorWindow::cmd_print() {
    Page *p = current_page();
    if (!p)
        return;
    std::string err;
    if (!print_document(*p->doc, App::instance().settings(), err) && !err.empty())
        ask_alert(_("Printing failed:\n%s"), err.c_str());
}

void EditorWindow::cmd_close() {
    if (Page *p = current_page())
        close_page(p);
}

void EditorWindow::cmd_close_all() { close_all_documents(); }

void EditorWindow::cmd_quit() {
    // Close every window; stop if the user cancels one.
    auto windows = App::instance().windows();
    for (EditorWindow *w : windows)
        if (!w->close_window())
            return;
}

// ---------------------------------------------------------------------
// Sessions

bool EditorWindow::save_session(const std::string &file) {
    IniFile ini;
    int n = 0;
    Page *cur = current_page();
    for (int i = 0; i < tabs_->children(); i++) {
        Fl_Widget *g = tabs_->child(i);
        Page *p = nullptr;
        for (auto &pp : pages_)
            if (pp->group == g)
                p = pp.get();
        if (!p || p->doc->path().empty())
            continue;
        std::string grp = "file" + std::to_string(++n);
        ini.set(grp, "path", p->doc->path());
        ini.set_int(grp, "line", p->editor->cursor_line());
        ini.set_int(grp, "column", p->editor->cursor_column());
        if (p->doc->language_explicit() && p->doc->language())
            ini.set(grp, "language", p->doc->language()->id);
        std::string marks;
        for (int b : p->doc->bookmarks())
            marks += (marks.empty() ? "" : ",") + std::to_string(b + 1);
        if (!marks.empty())
            ini.set(grp, "bookmarks", marks);
        if (p == cur)
            ini.set_int("session", "active", n);
    }
    ini.set_int("session", "files", n);
    return ini.save(file);
}

bool EditorWindow::load_session(const std::string &file, bool quiet) {
    IniFile ini;
    if (!ini.load(file)) {
        if (!quiet)
            ask_alert(_("Could not read the session \"%s\"."), file.c_str());
        return false;
    }
    int n = ini.get_int("session", "files", 0);
    int active = ini.get_int("session", "active", 0);
    Page *to_activate = nullptr;
    for (int i = 1; i <= n; i++) {
        std::string grp = "file" + std::to_string(i);
        std::string path = ini.get(grp, "path");
        std::error_code ec;
        if (path.empty() || !fs::exists(path, ec))
            continue;
        if (!open_file(path))
            continue;
        Page *p = current_page();
        if (!p)
            continue;
        std::string lang = ini.get(grp, "language");
        if (!lang.empty())
            if (const LanguageDef *l = App::instance().languages().by_id(lang)) {
                p->doc->set_language(l, true);
                configure_editor(p);
            }
        std::stringstream marks(ini.get(grp, "bookmarks"));
        for (std::string m; std::getline(marks, m, ',');)
            try {
                p->doc->toggle_bookmark(std::stoi(m) - 1);
            } catch (...) {
            }
        p->editor->go_to(position_of(p->doc->buffer(), ini.get_int(grp, "line", 1),
                                     ini.get_int(grp, "column", 1)));
        if (i == active)
            to_activate = p;
    }
    if (to_activate)
        activate_page(to_activate);
    return true;
}

void EditorWindow::cmd_open_session() {
    Fl_Native_File_Chooser fc;
    fc.title(_("Open Session"));
    fc.type(Fl_Native_File_Chooser::BROWSE_FILE);
    std::string dir = App::instance().sessions_dir();
    std::error_code ec;
    fs::create_directories(dir, ec);
    fc.directory(dir.c_str());
    fc.filter(_("Sessions\t*.session\nAll Files\t*"));
    if (fc.show() == 0)
        load_session(fc.filename());
}

void EditorWindow::cmd_save_session() {
    Fl_Native_File_Chooser fc;
    fc.title(_("Save Session As"));
    fc.type(Fl_Native_File_Chooser::BROWSE_SAVE_FILE);
    fc.options(Fl_Native_File_Chooser::SAVEAS_CONFIRM | Fl_Native_File_Chooser::NEW_FOLDER);
    std::string dir = App::instance().sessions_dir();
    std::error_code ec;
    fs::create_directories(dir, ec);
    fc.directory(dir.c_str());
    fc.filter(_("Sessions\t*.session"));
    fc.preset_file("project.session");
    if (fc.show() != 0)
        return;
    std::string f = fc.filename();
    if (fs::path(f).extension() != ".session")
        f += ".session";
    if (save_session(f))
        flash(_("Session saved: ") + tilde_path(f));
    else
        ask_alert(_("Could not save the session \"%s\"."), f.c_str());
}

// ---------------------------------------------------------------------
// Dynamic menus

void EditorWindow::update_recent_menu() {
    int idx = menu_->find_index(_("&File/Open &Recent"));
    if (idx < 0)
        return;
    menu_->clear_submenu(idx);
    actions_[1].clear();
    const auto &recent = App::instance().recent_files();
    int i = 0;
    for (const auto &r : recent) {
        i++;
        std::string label = (i < 10 ? "&" + std::to_string(i) + "  " : std::string()) +
                            menu_escape(tilde_path(r));
        menu_->insert(++idx, label.c_str(), 0, menu_cb, add_action([this, r] { open_file(r); }, 1));
    }
    if (recent.empty()) {
        menu_->insert(idx + 1, _("(none)"), 0, nullptr, nullptr, FL_MENU_INACTIVE);
    } else {
        menu_->insert(++idx, _("Clear List"), 0, menu_cb,
                      add_action([] { App::instance().clear_recent(); }, 1));
        // A divider above "Clear List".
        menu_->mode(idx - 1, menu_->mode(idx - 1) | FL_MENU_DIVIDER);
    }
}

void EditorWindow::update_scripts_menu() {
    int idx = menu_->find_index(_("Sc&ripts"));
    if (idx < 0)
        return;
    menu_->clear_submenu(idx);
    actions_[2].clear();
    int pos = idx;
    for (const auto &sc : list_scripts()) {
        menu_->insert(++pos, menu_escape(sc.title).c_str(), 0, menu_cb,
                      add_action([this, path = sc.path] { cmd_run_script(path); }, 2));
    }
    if (pos > idx)
        menu_->mode(pos, menu_->mode(pos) | FL_MENU_DIVIDER);
    menu_->insert(++pos, _("&Regenerate Menu"), 0, menu_cb, add_action([] {
        for (EditorWindow *w : App::instance().windows())
            w->update_scripts_menu();
    }, 2));
    menu_->insert(++pos, _("&Open Scripts Folder"), 0, menu_cb,
                  add_action([this] { cmd_open_scripts_folder(); }, 2));
}

void EditorWindow::update_window_menu() {
    int idx = menu_->find_index(_("&Window"));
    if (idx < 0)
        return;
    // Remove the old list of files: items after the last fixed entry.
    int fixed = menu_->find_index(_("&Window/Move File &Forward"));
    while (true) {
        const Fl_Menu_Item *it = menu_->menu() + fixed + 1;
        if (!it->label())
            break;
        menu_->remove(fixed + 1);
    }
    int pos = fixed;
    actions_[3].clear();
    for (int i = 0; i < tabs_->children(); i++) {
        Fl_Widget *g = tabs_->child(i);
        Page *p = nullptr;
        for (auto &pp : pages_)
            if (pp->group == g)
                p = pp.get();
        if (!p)
            continue;
        std::string label = (i < 9 ? "&" + std::to_string(i + 1) + "  " : std::string()) +
                            menu_escape(p->doc->display_name());
        int sc = i < 9 ? FL_ALT + '1' + i : 0;
        menu_->insert(++pos, label.c_str(), sc, menu_cb, add_action([this, g] {
            tabs_->value(g);
            page_changed();
        }, 3), FL_MENU_RADIO | (g == tabs_->value() ? FL_MENU_VALUE : 0));
    }
}

// ---------------------------------------------------------------------
// View and misc

void EditorWindow::cmd_toggle_view(bool &setting, const char *path) {
    setting = !setting;
    set_toggle(path, setting);
    App::instance().settings_changed();
}

void EditorWindow::show_output(bool on) {
    Settings &s = App::instance().settings();
    s.show_output = on;
    set_toggle(_("&View/&Output Panel"), on);
    layout();
    redraw();
}

void EditorWindow::cmd_fullscreen() {
    if (!fullscreen_) {
        saved_x_ = x();
        saved_y_ = y();
        saved_w_ = w();
        saved_h_ = h();
        fullscreen_ = true;
        fullscreen();
    } else {
        fullscreen_ = false;
        fullscreen_off(saved_x_, saved_y_, saved_w_, saved_h_);
    }
    set_toggle(_("&View/&Fullscreen"), fullscreen_);
    layout();
}

void EditorWindow::cmd_about() {
    fl_message_title(_("About ede-ide"));
    ask_message(_("ede-ide %s\n\n"
               "Code editor for the Equinox Desktop Environment,\n"
               "inspired by Glimmer by Chris Phelps.\n\n"
               "FLTK %d.%d.%d%s\n\n"
               "This program is free software; you can redistribute it\n"
               "and/or modify it under the terms of the GNU General\n"
               "Public License, version 2 or later."),
               EDE_IDE_SERIES, FL_MAJOR_VERSION, FL_MINOR_VERSION, FL_PATCH_VERSION,
               HAVE_EDELIB ? ", edelib" : "");
}

std::string EditorWindow::document_dir(Document *doc) const {
    if (doc && !doc->path().empty())
        return fs::path(doc->path()).parent_path().string();
    // The folder of another document, or the current directory.
    for (const auto &p : pages_)
        if (!p->doc->path().empty())
            return fs::path(p->doc->path()).parent_path().string();
    std::error_code ec;
    return fs::current_path(ec).string();
}

}  // namespace glimmer
