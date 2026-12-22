// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// EditorWindow: Edit and Search menus.

#include "Tr.h"
#include "App.h"
#include "Ask.h"
#include "Dialogs.h"
#include "EditorWindow.h"
#include "FindBar.h"
#include "WindowPage.h"

#include <FL/Fl.H>
#include <FL/Fl_Input_.H>
#include <FL/Fl_Text_Buffer.H>
#include <FL/fl_ask.H>

#include <algorithm>

namespace glimmer {

void EditorWindow::cmd_editor_key(int (*fn)(int, Fl_Text_Editor *)) {
    EditorWidget *e = current_editor();
    if (!e)
        return;
    // Undo and paste work on the focused text field of the find bar too.
    if (Fl::focus() && Fl::focus() != e && Fl::focus()->window() == this &&
        Fl::focus()->as_group() == nullptr && findbar_->visible() &&
        Fl::focus()->parent() == findbar_) {
        auto *in = static_cast<Fl_Input_ *>(Fl::focus());
        if (fn == Fl_Text_Editor::kf_copy)
            in->copy(1);
        else if (fn == Fl_Text_Editor::kf_cut) {
            in->copy(1);
            in->cut();
        }
        else if (fn == Fl_Text_Editor::kf_paste)
            Fl::paste(*in, 1);
        else if (fn == Fl_Text_Editor::kf_select_all)
            in->insert_position(0, in->size());
        else if (fn == Fl_Text_Editor::kf_undo)
            in->undo();
        return;
    }
    fn(0, e);
    e->show_insert_position();
    e->update_cursor_state(true);
}

void EditorWindow::cmd_clear_selection() {
    if (EditorWidget *e = current_editor()) {
        e->buffer()->remove_selection();
        e->update_cursor_state(true);
    }
}

void EditorWindow::cmd_toggle_bookmark() {
    Page *p = current_page();
    if (!p)
        return;
    int line = p->editor->cursor_line() - 1;
    p->doc->toggle_bookmark(line);
    flash(p->doc->bookmarks().count(line) ? _("Bookmark set") : _("Bookmark removed"));
}

void EditorWindow::cmd_clear_bookmarks() {
    if (Page *p = current_page())
        p->doc->clear_bookmarks();
}

void EditorWindow::cmd_goto_bookmark(bool next) {
    Page *p = current_page();
    if (!p)
        return;
    const auto &marks = p->doc->bookmarks();
    if (marks.empty()) {
        flash(_("No bookmarks (Ctrl+B sets one)"));
        return;
    }
    int line = p->editor->cursor_line() - 1;
    int target;
    if (next) {
        auto it = marks.upper_bound(line);
        target = it == marks.end() ? *marks.begin() : *it;
    } else {
        auto it = marks.lower_bound(line);
        target = it == marks.begin() ? *marks.rbegin() : *std::prev(it);
    }
    p->editor->go_to(position_of(p->doc->buffer(), target + 1, 1));
}

void EditorWindow::cmd_clear_line(int which) {
    EditorWidget *e = current_editor();
    if (!e)
        return;
    Fl_Text_Buffer *b = e->buffer();
    int pos = e->insert_position();
    int np = which == 0 ? delete_line(b, pos)
             : which == 1 ? delete_to_line_start(b, pos)
                          : delete_to_line_end(b, pos);
    e->insert_position(np);
    e->show_insert_position();
    e->update_cursor_state(true);
}

void EditorWindow::cmd_properties() {
    Page *p = current_page();
    if (!p)
        return;
    if (show_properties_dialog(*p->doc, p->editor->indent, p->editor->auto_indent)) {
        configure_editor(p);
        update_status();
        update_tab_label(p);
    }
}

void EditorWindow::cmd_zoom(int delta) {
    Settings &s = App::instance().settings();
    if (delta == 0)
        s.font_size = 14;
    else
        s.font_size = std::clamp(s.font_size + delta, 6, 72);
    App::instance().settings_changed();
    flash(_("Font size ") + std::to_string(s.font_size));
}

// ---------------------------------------------------------------------
// Search

void EditorWindow::cmd_find(bool replace) {
    if (!current_editor())
        return;
    bool was_visible = findbar_->visible();
    search_.open(replace);
    if (!was_visible || findbar_->h() != findbar_->wanted_height()) {
        layout();
        redraw();
    }
}

void EditorWindow::close_findbar() {
    if (!findbar_->visible())
        return;
    findbar_->hide();
    layout();
    redraw();
    if (EditorWidget *e = current_editor())
        e->take_focus();
}

void EditorWindow::cmd_find_again(bool forward) {
    if (findbar_->pattern().empty()) {
        cmd_find(false);
        return;
    }
    search_.find(forward, false);
}

void EditorWindow::cmd_goto_line() {
    EditorWidget *e = current_editor();
    if (!e)
        return;
    int lines = e->buffer()->count_lines(0, e->buffer()->length()) + 1;
    std::string prompt = _("Go to line (1-") + std::to_string(lines) +
                         _("; also line:column, +N or -N):");
    const char *r = ask_input("%s", nullptr, prompt.c_str());
    if (!r)
        return;
    auto t = parse_goto(r, e->cursor_line());
    if (!t) {
        flash(std::string(_("Not a line number: ")) + r, true);
        return;
    }
    e->go_to(position_of(e->buffer(), t->line, t->column));
    e->take_focus();
}

}  // namespace glimmer
