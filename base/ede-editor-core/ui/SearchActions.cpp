// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Tr.h"
#include "SearchActions.h"

#include "EditorWidget.h"
#include "FindBar.h"
#include "TextOps.h"

#include <FL/Fl_Text_Buffer.H>
#include <FL/fl_ask.H>

#include <algorithm>
#include <string>

namespace glimmer {

void SearchActions::open(bool replace) {
    EditorWidget *e = editor ? editor() : nullptr;
    if (!e)
        return;
    std::string initial;
    int s = 0, en = 0;
    // A selection within one line is the text to look for.
    if (e->buffer()->selection_position(&s, &en) && en > s &&
        e->buffer()->count_lines(s, en) == 0)
        initial = buffer_text(e->buffer(), s, en);
    else if (!bar->visible() && initial.empty()) {
        int a, b;
        word_at(e->buffer(), e->insert_position(), a, b);
        if (b > a)
            initial = buffer_text(e->buffer(), a, b);
    }
    bar->open(replace, initial);
    origin_ = s < en ? s : e->insert_position();
}

bool SearchActions::prepare(bool quiet) {
    SearchOptions o = bar->options();
    if (on_options)
        on_options(o);
    if (!searcher_.set_pattern(bar->pattern(), o)) {
        if (!quiet || !bar->pattern().empty())
            bar->message(bar->pattern().empty() ? "" : searcher_.error(), true);
        return false;
    }
    return true;
}

void SearchActions::find(bool forward, bool incremental) {
    EditorWidget *e = editor ? editor() : nullptr;
    if (!e)
        return;
    if (bar->pattern().empty()) {
        bar->message("");
        return;
    }
    if (!prepare(incremental))
        return;
    Fl_Text_Buffer *b = e->buffer();
    std::string text = buffer_text(b, 0, b->length());
    int from;
    int s, en;
    bool sel = b->selection_position(&s, &en);
    if (incremental) {
        // While typing, search again from where the search started.
        if (origin_ < 0)
            origin_ = sel ? s : e->insert_position();
        from = std::min(origin_, b->length());
    } else if (forward) {
        from = sel ? en : e->insert_position();
        origin_ = -1;
    } else {
        from = sel ? s : e->insert_position();
        origin_ = -1;
    }
    SearchMatch m = searcher_.find(text, from, forward, true);
    if (!m) {
        bar->message(_("Not found"), true);
        fl_beep(FL_BEEP_ERROR);
        return;
    }
    bool wrapped = forward ? m.start < from : m.end > from;
    bar->message(wrapped ? _("Wrapped around") : "");
    e->buffer()->select(m.start, m.end);
    e->insert_position(m.end);
    // Centre the match when it is off screen.
    e->go_to(m.end);
    e->buffer()->select(m.start, m.end);
    e->update_cursor_state(true);
}

void SearchActions::replace() {
    EditorWidget *e = editor ? editor() : nullptr;
    if (!e || !prepare(false))
        return;
    Fl_Text_Buffer *b = e->buffer();
    int s, en;
    std::string text = buffer_text(b, 0, b->length());
    // Replace the selection if it is a match, then find the next one.
    if (b->selection_position(&s, &en)) {
        SearchMatch m = searcher_.find(text, s, true, false);
        if (m && m.start == s && m.end == en) {
            std::string rep = searcher_.replacement(text, m, bar->replacement());
            b->replace(s, en, rep.c_str());
            e->insert_position(s + int(rep.size()));
        }
    }
    find(true, false);
}

void SearchActions::replace_all() {
    EditorWidget *e = editor ? editor() : nullptr;
    if (!e || !prepare(false))
        return;
    Fl_Text_Buffer *b = e->buffer();
    std::string text = buffer_text(b, 0, b->length());
    int start = 0, end = int(text.size());
    int s, en;
    bool in_sel = bar->in_selection() && b->selection_position(&s, &en) && en > s;
    if (in_sel) {
        start = s;
        end = en;
    }
    int count = 0;
    std::string out = searcher_.replace_all(text, start, end, bar->replacement(), count);
    if (count == 0) {
        bar->message(_("Not found"), true);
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
    bar->message(std::to_string(count) + (count == 1 ? _(" replacement") : _(" replacements")));
}

}  // namespace glimmer
