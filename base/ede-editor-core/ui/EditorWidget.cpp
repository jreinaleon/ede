// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "EditorWidget.h"

#include "Document.h"

#include <FL/Fl.H>
#include <FL/Fl_Text_Buffer.H>
#include <FL/fl_ask.H>
#include <FL/fl_draw.H>
#include <FL/fl_utf8.h>

#include <cstdlib>
#include <cstring>
#include <filesystem>

namespace glimmer {

namespace {

// Brackets further than this from the cursor are not searched for.
constexpr int kBracketSearchLimit = 200000;

// Decode "file:///a%20b" style URIs; plain paths pass through.
std::string uri_to_path(const std::string &s) {
    std::string in = s;
    if (in.rfind("file://", 0) == 0) {
        in = in.substr(7);
        // "file://host/path": drop the host part.
        if (!in.empty() && in[0] != '/') {
            size_t slash = in.find('/');
            in = slash == std::string::npos ? "" : in.substr(slash);
        }
    } else if (in.empty() || in[0] != '/') {
        return {};
    }
    std::string out;
    for (size_t i = 0; i < in.size(); i++) {
        if (in[i] == '%' && i + 2 < in.size() && std::isxdigit((unsigned char)in[i + 1]) &&
            std::isxdigit((unsigned char)in[i + 2])) {
            out += char(std::stoi(in.substr(i + 1, 2), nullptr, 16));
            i += 2;
        } else {
            out += in[i];
        }
    }
    return out;
}

}  // namespace

EditorWidget::EditorWidget(int x, int y, int w, int h, Document *doc)
    : Fl_Text_Editor(x, y, w, h), doc_(doc) {
    buffer(doc->buffer());
    // Ctrl+/ is "toggle comment" here, not FLTK's Emacs-style undo.
    remove_key_binding('/', FL_CTRL);
    remove_key_binding('?', FL_CTRL);
    cursor_style(Fl_Text_Display::SIMPLE_CURSOR);
    linenumber_align(FL_ALIGN_RIGHT);
    box(FL_FLAT_BOX);
    scrollbar_align(FL_ALIGN_BOTTOM | FL_ALIGN_RIGHT);
}

EditorWidget::~EditorWidget() {
    // The document owns the buffers; detach before they go away.
    highlight_data(nullptr, nullptr, 0, 0, nullptr, nullptr);
    buffer(nullptr);
}

int EditorWidget::cursor_line() const {
    return buffer()->count_lines(0, insert_position()) + 1;
}

int EditorWidget::cursor_column() const {
    Fl_Text_Buffer *b = buffer();
    int pos = insert_position();
    return b->count_displayed_characters(b->line_start(pos), pos) + 1;
}

void EditorWidget::go_to(int pos, bool select_line) {
    Fl_Text_Buffer *b = buffer();
    pos = std::max(0, std::min(pos, b->length()));
    if (select_line) {
        int a = b->line_start(pos);
        int e = b->line_end(pos);
        b->select(a, e);
    } else {
        b->unselect();
    }
    insert_position(pos);
    // Centre the line if it is not visible already.
    int line = b->count_lines(0, pos) + 1;
    int top = get_absolute_top_line_number();
    int visible = mNVisibleLines > 0 ? mNVisibleLines : 1;
    if (line < top || line >= top + visible - 1)
        scroll(std::max(1, line - visible / 2), 0);
    show_insert_position();
    update_cursor_state(true);
}

void EditorWidget::select_range(int start, int end) {
    buffer()->select(start, end);
    insert_position(end);
    show_insert_position();
    update_cursor_state(true);
}

void EditorWidget::set_line_numbers(bool on) {
    line_numbers_ = on;
    update_gutter();
}

void EditorWidget::update_gutter() {
    if (!line_numbers_) {
        if (linenumber_width() != 0)
            linenumber_width(0);
        return;
    }
    int lines = mNBufferLines + 1;
    int digits = 2;
    for (int n = lines; n >= 100; n /= 10)
        digits++;
    fl_font(linenumber_font(), linenumber_size());
    int w = int(fl_width("9") * digits) + 10;
    if (w != linenumber_width())
        linenumber_width(w);
}

void EditorWidget::resize(int x, int y, int w, int h) {
    Fl_Text_Editor::resize(x, y, w, h);
}

void EditorWidget::draw() {
    Fl_Text_Editor::draw();
    Fl_Text_Buffer *b = buffer();
    if (highlight_current_line && b) {
        int pos = insert_position();
        int X = 0, Y = 0;
        if (b->line_start(pos) == b->line_end(pos) && !b->selected() &&
            position_to_xy(pos, &X, &Y)) {
            fl_push_clip(text_area.x, text_area.y, text_area.w, text_area.h);
            fl_color(current_line_color);
            fl_rectf(text_area.x, Y, text_area.w, mMaxsize);
            if (mCursorOn && Fl::focus() == this)
                draw_cursor(X, Y);
            fl_pop_clip();
        }
    }
    if (!show_margin || margin_column <= 0)
        return;
    fl_font(textfont(), textsize());
    double cw = fl_width("m");
    int x = text_area.x - mHorizOffset + int(cw * margin_column + 0.5);
    if (x < text_area.x || x >= text_area.x + text_area.w)
        return;
    fl_push_clip(text_area.x, text_area.y, text_area.w, text_area.h);
    fl_color(margin_color);
    fl_line(x, text_area.y, x, text_area.y + text_area.h - 1);
    fl_pop_clip();
}

void EditorWidget::notify() {
    if (on_cursor_change)
        on_cursor_change();
}

void EditorWidget::update_cursor_state(bool force) {
    Fl_Text_Buffer *b = buffer();
    if (!b)
        return;
    int pos = insert_position();
    int len = b->length();
    bool ins = insert_mode();
    if (!force && pos == last_pos_ && len == last_length_ && ins == last_insert_mode_)
        return;
    last_pos_ = pos;
    last_length_ = len;
    last_insert_mode_ = ins;

    int line = b->count_lines(0, pos);
    doc_->set_current_line(line);

    int a = -1, m = -1;
    if (bracket_match) {
        int at = -1;
        // Limit the search so huge files stay fast.
        m = matching_bracket(b, doc_->style_buffer(), pos, &at, kBracketSearchLimit);
        if (m >= 0)
            a = at;
    }
    doc_->highlighter().set_bracket_positions(a, m);

    // mNBufferLines is kept up to date by Fl_Text_Display.
    if (line_numbers_ && mNBufferLines != last_lines_) {
        last_lines_ = mNBufferLines;
        update_gutter();
    }
    notify();
}

bool EditorWidget::handle_key() {
    int key = Fl::event_key();
    int state = Fl::event_state() & (FL_SHIFT | FL_CTRL | FL_ALT | FL_META);
    Fl_Text_Buffer *b = buffer();

    // Ctrl/Alt with a character: leave it to the menu shortcuts.
    if ((state & (FL_CTRL | FL_ALT | FL_META)) &&
        ((key >= 32 && key < 127) || key == FL_Tab || key == FL_Enter))
        return false;

    if (key == FL_Tab && !(state & (FL_CTRL | FL_ALT | FL_META))) {
        int s, e;
        bool multi = b->selection_position(&s, &e) && b->count_lines(s, e) > 0;
        if (state & FL_SHIFT) {
            indent_selection(true);
            return true;
        }
        if (multi) {
            indent_selection(false);
            return true;
        }
        std::string unit = indent.unit();
        if (indent.use_spaces) {
            // Spaces up to the next tab stop.
            int col = cursor_column() - 1;
            int n = indent.tab_width - (col % indent.tab_width);
            unit = std::string(n, ' ');
        }
        if (b->selected())
            b->remove_selection();
        insert(unit.c_str());
        show_insert_position();
        return true;
    }
    if (key == FL_Iso_Key || key == FL_Tab)
        return false;

    if ((key == FL_Enter || key == FL_KP_Enter) && !(state & (FL_CTRL | FL_ALT | FL_META)) &&
        auto_indent) {
        if (b->selected())
            b->remove_selection();
        int pos = insert_position();
        std::string before = buffer_text(b, b->line_start(pos), pos);
        std::string nl = newline_indent(before, indent,
                                        indent_after ? *indent_after : std::optional<Regex>{});
        // Trailing blanks of the line before are dropped, like most editors.
        int trim = pos;
        while (trim > b->line_start(pos) &&
               (b->byte_at(trim - 1) == ' ' || b->byte_at(trim - 1) == '\t'))
            trim--;
        if (trim < pos && b->line_start(pos) < trim) {
            b->replace(trim, pos, nl.c_str());
            insert_position(trim + int(nl.size()));
        } else {
            insert(nl.c_str());
        }
        show_insert_position();
        return true;
    }

    // A closing brace typed on a blank line goes back one level.
    if (auto_indent && indent_after && *indent_after &&
        Fl::event_text() && std::strcmp(Fl::event_text(), "}") == 0 &&
        !(state & (FL_CTRL | FL_ALT | FL_META)) && !b->selected() && insert_mode()) {
        int pos = insert_position();
        int ls = b->line_start(pos);
        std::string before = buffer_text(b, ls, pos);
        if (!before.empty() && before.find_first_not_of(" \t") == std::string::npos) {
            std::string unit = indent.unit();
            std::string nb = before;
            if (nb.size() >= unit.size() && nb.compare(nb.size() - unit.size(), unit.size(), unit) == 0)
                nb.resize(nb.size() - unit.size());
            else if (!nb.empty() && nb.back() == '\t')
                nb.pop_back();
            else
                nb.resize(nb.size() > size_t(indent.tab_width) ? nb.size() - size_t(indent.tab_width) : 0);
            nb += "}";
            b->replace(ls, pos, nb.c_str());
            insert_position(ls + int(nb.size()));
            show_insert_position();
            return true;
        }
    }

    if ((key == FL_Home) && smart_home_end && !(state & (FL_CTRL | FL_ALT | FL_META))) {
        int pos = insert_position();
        int target = smart_home(b, pos);
        if (state & FL_SHIFT) {
            int anchor = pos;
            int s, e;
            if (b->selection_position(&s, &e))
                anchor = (pos == s) ? e : s;
            b->select(std::min(anchor, target), std::max(anchor, target));
        } else {
            b->unselect();
        }
        insert_position(target);
        show_insert_position();
        return true;
    }
    return false;
}

int EditorWidget::handle(int event) {
    switch (event) {
    case FL_KEYBOARD:
        if (Fl::focus() == this) {
            int key = Fl::event_key();
            int state = Fl::event_state() & (FL_CTRL | FL_ALT | FL_META);
            // Fl_Text_Editor takes function keys as text to compose: they are for the menus.
            if (key > FL_F && key <= FL_F_Last)
                return 0;
            if (handle_key()) {
                update_cursor_state();
                return 1;
            }
            if (state && ((key >= 32 && key < 127) || key == FL_Tab || key == FL_Enter))
                return 0;
            // Ctrl+Page Up/Down switch files; Alt+Up/Down go to bookmarks.
            if ((state & FL_CTRL) && (key == FL_Page_Up || key == FL_Page_Down))
                return 0;
            if ((state & FL_ALT) && (key == FL_Up || key == FL_Down))
                return 0;
        }
        break;
    case FL_DND_RELEASE:
        dnd_ = true;
        break;
    case FL_PASTE:
        if (dnd_) {
            dnd_ = false;
            std::string data = Fl::event_text() ? Fl::event_text() : "";
            std::vector<std::string> files;
            bool all_files = !data.empty();
            size_t a = 0;
            while (a < data.size()) {
                size_t e = data.find_first_of("\r\n", a);
                std::string line = data.substr(a, e == std::string::npos ? std::string::npos : e - a);
                a = e == std::string::npos ? data.size() : e + 1;
                if (line.empty())
                    continue;
                std::string p = uri_to_path(line);
                std::error_code ec;
                if (p.empty() || !std::filesystem::is_regular_file(p, ec)) {
                    all_files = false;
                    break;
                }
                files.push_back(p);
            }
            if (all_files && !files.empty() && on_files_dropped) {
                // Opening may show dialogs: do it after the DND finished.
                auto *copy = new std::pair<EditorWidget *, std::vector<std::string>>(this, files);
                Fl::add_timeout(0.0, [](void *d) {
                    auto *p = static_cast<std::pair<EditorWidget *, std::vector<std::string>> *>(d);
                    if (p->first->on_files_dropped)
                        p->first->on_files_dropped(p->second);
                    delete p;
                }, copy);
                return 1;
            }
        }
        break;
    default:
        break;
    }
    int ret = Fl_Text_Editor::handle(event);
    switch (event) {
    case FL_KEYBOARD:
    case FL_PUSH:
    case FL_DRAG:
    case FL_RELEASE:
    case FL_PASTE:
    case FL_FOCUS:
    case FL_MOUSEWHEEL:
        update_cursor_state();
        break;
    default:
        break;
    }
    return ret;
}

void EditorWidget::indent_selection(bool unindent) {
    Fl_Text_Buffer *b = buffer();
    int s, e;
    if (!b->selection_position(&s, &e))
        s = e = insert_position();
    if (unindent)
        unindent_lines(b, s, e, indent);
    else
        indent_lines(b, s, e, indent);
    // Keep whole lines selected so the operation can be repeated.
    b->select(s, e);
    insert_position(e);
    update_cursor_state(true);
}

void EditorWidget::toggle_comment_selection() {
    Fl_Text_Buffer *b = buffer();
    const LanguageDef *lang = doc_->language();
    std::string lc = lang ? lang->line_comment : "#";
    std::string bs = lang ? lang->block_comment_start : "";
    std::string be = lang ? lang->block_comment_end : "";
    int s, e;
    bool had_sel = b->selection_position(&s, &e);
    if (!had_sel)
        s = e = insert_position();
    int pos = insert_position();
    int line_off = pos - b->line_start(pos);
    if (!toggle_comment(b, s, e, lc, bs, be)) {
        fl_beep();
        return;
    }
    if (had_sel) {
        b->select(s, e);
        insert_position(e);
    } else {
        // Keep the cursor on the same line.
        int ls = b->line_start(std::min(s, b->length()));
        int le = b->line_end(ls);
        insert_position(std::min(ls + line_off, le));
    }
    update_cursor_state(true);
}

void EditorWidget::select_line() {
    Fl_Text_Buffer *b = buffer();
    int pos = insert_position();
    int a = b->line_start(pos);
    int e = line_end_with_newline(b, pos);
    select_range(a, e);
}

void EditorWidget::select_word() {
    int a, e;
    word_at(buffer(), insert_position(), a, e);
    if (a < e)
        select_range(a, e);
}

bool EditorWidget::jump_to_bracket(bool select) {
    Fl_Text_Buffer *b = buffer();
    int at = -1;
    int m = matching_bracket(b, doc_->style_buffer(), insert_position(), &at);
    if (m < 0) {
        fl_beep();
        return false;
    }
    if (select) {
        int a = std::min(at, m), e = std::max(at, m) + 1;
        select_range(a, e);
    } else {
        // Like Glimmer: the cursor goes just after the matching bracket
        // when it was after the first one, otherwise onto it.
        int pos = insert_position();
        go_to(pos == at + 1 ? m + 1 : m);
    }
    return true;
}

}  // namespace glimmer
