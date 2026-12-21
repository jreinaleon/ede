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
    EditorWidget *e = current_editor();
    if (!e)
        return;
    std::string initial;
    int s, en;
    // A selection within one line is the text to look for.
    if (e->buffer()->selection_position(&s, &en) && en > s &&
        e->buffer()->count_lines(s, en) == 0)
        initial = buffer_text(e->buffer(), s, en);
    else if (!findbar_->visible() && initial.empty()) {
        int a, b;
        word_at(e->buffer(), e->insert_position(), a, b);
        if (b > a)
            initial = buffer_text(e->buffer(), a, b);
    }
    bool was_visible = findbar_->visible();
    findbar_->open(replace, initial);
    search_origin_ = s < en ? s : e->insert_position();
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

bool EditorWindow::prepare_searcher(bool quiet) {
    SearchOptions o = findbar_->options();
    Settings &s = App::instance().settings();
    s.search_match_case = o.match_case;
    s.search_whole_word = o.whole_word;
    s.search_regex = o.regex;
    if (!searcher_.set_pattern(findbar_->pattern(), o)) {
        if (!quiet || !findbar_->pattern().empty())
            findbar_->message(findbar_->pattern().empty() ? "" : searcher_.error(), true);
        return false;
    }
    return true;
}

void EditorWindow::do_find(bool forward, bool incremental) {
    EditorWidget *e = current_editor();
    if (!e)
        return;
    if (findbar_->pattern().empty()) {
        findbar_->message("");
        return;
    }
    if (!prepare_searcher(incremental))
        return;
    Fl_Text_Buffer *b = e->buffer();
    std::string text = buffer_text(b, 0, b->length());
    int from;
    int s, en;
    bool sel = b->selection_position(&s, &en);
    if (incremental) {
        // While typing, search again from where the search started.
        if (search_origin_ < 0)
            search_origin_ = sel ? s : e->insert_position();
        from = std::min(search_origin_, b->length());
    } else if (forward) {
        from = sel ? en : e->insert_position();
        search_origin_ = -1;
    } else {
        from = sel ? s : e->insert_position();
        search_origin_ = -1;
    }
    SearchMatch m = searcher_.find(text, from, forward, true);
    if (!m) {
        findbar_->message(_("Not found"), true);
        fl_beep(FL_BEEP_ERROR);
        return;
    }
    bool wrapped = forward ? m.start < from : m.end > from;
    findbar_->message(wrapped ? _("Wrapped around") : "");
    e->buffer()->select(m.start, m.end);
    e->insert_position(m.end);
    // Centre the match when it is off screen.
    e->go_to(m.end);
    e->buffer()->select(m.start, m.end);
    e->update_cursor_state(true);
}

void EditorWindow::cmd_find_again(bool forward) {
    if (findbar_->pattern().empty()) {
        cmd_find(false);
        return;
    }
    do_find(forward, false);
}

void EditorWindow::do_replace() {
    EditorWidget *e = current_editor();
    if (!e || !prepare_searcher(false))
        return;
    Fl_Text_Buffer *b = e->buffer();
    int s, en;
    std::string text = buffer_text(b, 0, b->length());
    // Replace the selection if it is a match, then find the next one.
    if (b->selection_position(&s, &en)) {
        SearchMatch m = searcher_.find(text, s, true, false);
        if (m && m.start == s && m.end == en) {
            std::string rep = searcher_.replacement(text, m, findbar_->replacement());
            b->replace(s, en, rep.c_str());
            e->insert_position(s + int(rep.size()));
        }
    }
    do_find(true, false);
}

void EditorWindow::do_replace_all() {
    EditorWidget *e = current_editor();
    if (!e || !prepare_searcher(false))
        return;
    Fl_Text_Buffer *b = e->buffer();
    std::string text = buffer_text(b, 0, b->length());
    int start = 0, end = int(text.size());
    int s, en;
    bool in_sel = findbar_->in_selection() && b->selection_position(&s, &en) && en > s;
    if (in_sel) {
        start = s;
        end = en;
    }
    int count = 0;
    std::string out = searcher_.replace_all(text, start, end, findbar_->replacement(), count);
    if (count == 0) {
        findbar_->message(_("Not found"), true);
        return;
    }
    // One replace of the changed span keeps it a single undo step and
    // leaves the rest of the buffer (and its styles) alone.
    int tail = int(text.size()) - end;
    int new_end = int(out.size()) - tail;
    int pos = e->insert_position();
    b->replace(start, end, out.substr(start, new_end - start).c_str());
    if (in_sel)
        b->select(start, new_end);
    e->insert_position(std::min(pos, b->length()));
    e->show_insert_position();
    e->update_cursor_state(true);
    findbar_->message(std::to_string(count) + (count == 1 ? _(" replacement") : _(" replacements")));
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
