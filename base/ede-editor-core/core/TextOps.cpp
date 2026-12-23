// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "TextOps.h"

#include "Highlighter.h"

#include <memory>
#include <FL/Fl_Text_Buffer.H>

#include <cctype>
#include <cstdlib>
#include <vector>

namespace glimmer {

std::string buffer_text(Fl_Text_Buffer *buf, int start, int end) {
    if (end <= start)
        return {};
    const std::unique_ptr<char, void (*)(void *)> t(buf->text_range(start, end), std::free);
    std::string s = t ? t.get() : "";
    return s;
}

int line_start(Fl_Text_Buffer *buf, int pos) { return buf->line_start(pos); }

int line_end_with_newline(Fl_Text_Buffer *buf, int pos) {
    int e = buf->line_end(pos);
    return e < buf->length() ? e + 1 : e;
}

void line_span(Fl_Text_Buffer *buf, int start, int end, int &first, int &last_end) {
    if (end < start)
        std::swap(start, end);
    first = buf->line_start(start);
    // A range ending at the start of a line does not include that line.
    int e = end;
    if (end > start && buf->line_start(end) == end)
        e = end - 1;
    last_end = line_end_with_newline(buf, e);
}

namespace {

// Split into lines keeping the newline on each.
std::vector<std::string> split_lines(const std::string &s) {
    std::vector<std::string> out;
    size_t a = 0;
    while (a < s.size()) {
        size_t n = s.find('\n', a);
        if (n == std::string::npos) {
            out.push_back(s.substr(a));
            break;
        }
        out.push_back(s.substr(a, n - a + 1));
        a = n + 1;
    }
    return out;
}

bool is_blank(const std::string &line) {
    for (char c : line)
        if (c != ' ' && c != '\t' && c != '\n' && c != '\r')
            return false;
    return true;
}

size_t indent_len(const std::string &line) {
    size_t i = 0;
    while (i < line.size() && (line[i] == ' ' || line[i] == '\t'))
        i++;
    return i;
}

void replace_range(Fl_Text_Buffer *buf, int start, int end, const std::string &text) {
    if (buffer_text(buf, start, end) == text)
        return;
    buf->replace(start, end, text.c_str());
}

bool is_word_char(unsigned char c) {
    return std::isalnum(c) || c == '_' || c >= 0x80;
}

}  // namespace

int delete_line(Fl_Text_Buffer *buf, int pos) {
    int a = buf->line_start(pos);
    int b = line_end_with_newline(buf, pos);
    if (b == buf->length() && a > 0 && b == buf->line_end(pos)) {
        // Last line without newline: remove the preceding newline instead.
        a--;
    }
    buf->remove(a, b);
    return std::min(a == 0 ? 0 : buf->line_start(std::min(a, buf->length())), buf->length());
}

int delete_to_line_start(Fl_Text_Buffer *buf, int pos) {
    int a = buf->line_start(pos);
    if (a < pos)
        buf->remove(a, pos);
    return a;
}

int delete_to_line_end(Fl_Text_Buffer *buf, int pos) {
    int e = buf->line_end(pos);
    if (e > pos)
        buf->remove(pos, e);
    else if (e < buf->length())
        buf->remove(pos, pos + 1);  // at the end: join with the next line
    return pos;
}

void word_at(Fl_Text_Buffer *buf, int pos, int &start, int &end) {
    int len = buf->length();
    start = end = pos;
    auto at = [&](int p) { return (unsigned char)buf->byte_at(p); };
    // Prefer the word to the left when the cursor is just after it.
    if ((pos >= len || !is_word_char(at(pos))) && pos > 0 && is_word_char(at(pos - 1)))
        start = end = pos - 1;
    if (start >= len || !is_word_char(at(start))) {
        start = end = pos;
        return;
    }
    while (start > 0 && is_word_char(at(start - 1)))
        start--;
    while (end < len && is_word_char(at(end)))
        end++;
}

void indent_lines(Fl_Text_Buffer *buf, int &start, int &end, const IndentSettings &s) {
    int a, b;
    line_span(buf, start, end, a, b);
    std::string text = buffer_text(buf, a, b);
    std::string out;
    std::string unit = s.unit();
    auto lines = split_lines(text);
    if (lines.empty())
        lines.push_back("");
    for (auto &l : lines) {
        if (!is_blank(l))
            out += unit;
        out += l;
    }
    replace_range(buf, a, b, out);
    start = a;
    end = a + int(out.size());
}

void unindent_lines(Fl_Text_Buffer *buf, int &start, int &end, const IndentSettings &s) {
    int a, b;
    line_span(buf, start, end, a, b);
    std::string text = buffer_text(buf, a, b);
    std::string out;
    for (auto &l : split_lines(text)) {
        size_t i = 0;
        if (!l.empty() && l[0] == '\t') {
            i = 1;
        } else {
            while (i < l.size() && int(i) < s.tab_width && l[i] == ' ')
                i++;
            if (i < l.size() && int(i) < s.tab_width && l[i] == '\t')
                i++;  // spaces followed by a tab count as one level
        }
        out += l.substr(i);
    }
    replace_range(buf, a, b, out);
    start = a;
    end = a + int(out.size());
}

bool toggle_comment(Fl_Text_Buffer *buf, int &start, int &end,
                    const std::string &line_comment,
                    const std::string &block_start, const std::string &block_end) {
    if (line_comment.empty() && (block_start.empty() || block_end.empty()))
        return false;
    int a, b;
    line_span(buf, start, end, a, b);
    std::string text = buffer_text(buf, a, b);
    auto lines = split_lines(text);
    if (lines.empty())
        lines.push_back("");
    std::string out;

    if (!line_comment.empty()) {
        // Comment markers go at the smallest indentation of the block so
        // the commented code stays aligned.
        size_t min_indent = std::string::npos;
        bool all_commented = true;
        for (const auto &l : lines) {
            if (is_blank(l))
                continue;
            size_t ind = indent_len(l);
            min_indent = std::min(min_indent, ind);
            if (l.compare(ind, line_comment.size(), line_comment) != 0)
                all_commented = false;
        }
        if (min_indent == std::string::npos) {
            // Only blank lines: comment the (single) line anyway.
            min_indent = indent_len(lines[0]);
            all_commented = false;
        }
        for (const auto &l : lines) {
            if (is_blank(l) && lines.size() > 1) {
                out += l;
                continue;
            }
            if (all_commented) {
                size_t ind = indent_len(l);
                size_t n = line_comment.size();
                // Remove one space after the marker if we added it.
                if (ind + n < l.size() && l[ind + n] == ' ')
                    n++;
                out += l.substr(0, ind) + l.substr(ind + n);
            } else {
                size_t ind = std::min(min_indent, indent_len(l));
                std::string rest = l.substr(ind);
                bool only_nl = rest.empty() || rest == "\n";
                out += l.substr(0, ind) + line_comment + (only_nl ? "" : " ") + rest;
            }
        }
    } else {
        // Block comment around the whole range (without the last newline).
        std::string body = text;
        std::string tail;
        if (!body.empty() && body.back() == '\n') {
            body.pop_back();
            tail = "\n";
        }
        size_t ind = indent_len(body);
        std::string inner = body.substr(ind);
        std::string bs = block_start + " ", be = " " + block_end;
        if (inner.compare(0, block_start.size(), block_start) == 0 &&
            inner.size() >= block_start.size() + block_end.size() &&
            inner.compare(inner.size() - block_end.size(), block_end.size(), block_end) == 0) {
            std::string mid = inner.substr(block_start.size(),
                                           inner.size() - block_start.size() - block_end.size());
            if (!mid.empty() && mid.front() == ' ')
                mid.erase(0, 1);
            if (!mid.empty() && mid.back() == ' ')
                mid.pop_back();
            out = body.substr(0, ind) + mid + tail;
        } else {
            out = body.substr(0, ind) + bs + inner + be + tail;
        }
    }
    replace_range(buf, a, b, out);
    start = a;
    end = a + int(out.size());
    return true;
}

int matching_bracket(Fl_Text_Buffer *buf, Fl_Text_Buffer *style, int pos,
                     int *bracket_pos, int limit) {
    static const char open[] = "([{";
    static const char close[] = ")]}";
    int len = buf->length();
    auto bracket_kind = [&](int p, bool &is_open) -> int {
        if (p < 0 || p >= len)
            return -1;
        char c = char(buf->byte_at(p));
        for (int i = 0; i < 3; i++) {
            if (c == open[i]) { is_open = true; return i; }
            if (c == close[i]) { is_open = false; return i; }
        }
        return -1;
    };
    bool is_open = false;
    int at = pos;
    int kind = bracket_kind(at, is_open);
    if (kind < 0) {
        at = pos - 1;
        kind = bracket_kind(at, is_open);
    }
    if (kind < 0)
        return -1;
    if (bracket_pos)
        *bracket_pos = at;

    auto base_at = [&](int p) -> int {
        if (!style || p >= style->length())
            return 0;
        return int(style_base(char(style->byte_at(p))));
    };
    int my_style = base_at(at);
    int depth = 0;
    int step = is_open ? 1 : -1;
    int stop = is_open ? (limit < len - at ? at + limit : len) : (at - limit > 0 ? at - limit : -1);
    for (int p = at; p >= 0 && p < len && p != stop; p += step) {
        char c = char(buf->byte_at(p));
        if (c != open[kind] && c != close[kind])
            continue;
        if (style && base_at(p) != my_style)
            continue;
        if ((c == open[kind]) == is_open)
            depth++;
        else
            depth--;
        if (depth == 0)
            return p;
    }
    return -1;
}

std::string newline_indent(const std::string &before_cursor, const IndentSettings &s,
                           const std::optional<Regex> &indent_after) {
    std::string out = "\n";
    size_t i = indent_len(before_cursor);
    out += before_cursor.substr(0, i);
    if (indent_after && !before_cursor.empty() && indent_after->search(before_cursor))
        out += s.unit();
    return out;
}

int smart_home(Fl_Text_Buffer *buf, int pos) {
    int a = buf->line_start(pos);
    int e = buf->line_end(pos);
    int first = a;
    while (first < e) {
        char c = char(buf->byte_at(first));
        if (c != ' ' && c != '\t')
            break;
        first++;
    }
    return pos == first ? a : first;
}

std::optional<GotoTarget> parse_goto(const std::string &input, int current_line) {
    std::string s;
    for (char c : input)
        if (c != ' ' && c != '\t')
            s += c;
    if (s.empty())
        return std::nullopt;
    int sign = 0;
    size_t i = 0;
    if (s[0] == '+' || s[0] == '-') {
        sign = s[0] == '+' ? 1 : -1;
        i = 1;
    }
    auto read_num = [&](int &v) -> bool {
        size_t st = i;
        long n = 0;
        while (i < s.size() && std::isdigit((unsigned char)s[i])) {
            n = n * 10 + (s[i] - '0');
            if (n > 100000000)
                return false;
            i++;
        }
        v = int(n);
        return i > st;
    };
    GotoTarget t;
    int n = 0;
    if (!read_num(n))
        return std::nullopt;
    t.line = sign == 0 ? n : current_line + sign * n;
    if (i < s.size()) {
        if (s[i] != ':' && s[i] != ',')
            return std::nullopt;
        i++;
        int c = 0;
        if (!read_num(c))
            return std::nullopt;
        t.column = std::max(1, c);
    }
    if (i != s.size())
        return std::nullopt;
    if (t.line < 1)
        t.line = 1;
    return t;
}

int position_of(Fl_Text_Buffer *buf, int line, int column) {
    if (line < 1)
        line = 1;
    int pos = buf->skip_lines(0, line - 1);
    int e = buf->line_end(pos);
    int col = 1;
    while (pos < e && col < column) {
        pos = buf->next_char(pos);
        col++;
    }
    return pos;
}

std::string convert_eol(const std::string &text, const std::string &eol) {
    std::string nl = eol == "crlf" ? "\r\n" : eol == "cr" ? "\r" : "\n";
    std::string out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size(); i++) {
        char c = text[i];
        if (c == '\r') {
            if (i + 1 < text.size() && text[i + 1] == '\n')
                i++;
            out += nl;
        } else if (c == '\n') {
            out += nl;
        } else {
            out += c;
        }
    }
    return out;
}

std::string detect_eol(const std::string &text) {
    bool cr = false;
    for (size_t i = 0; i < text.size(); i++) {
        if (text[i] == '\r') {
            if (i + 1 < text.size() && text[i + 1] == '\n')
                return "crlf";
            cr = true;
        } else if (text[i] == '\n') {
            return "lf";
        }
    }
    return cr ? "cr" : "lf";
}

namespace {

int convert_leading(Fl_Text_Buffer *buf, int start, int end, int tab_width, bool to_spaces) {
    if (tab_width < 1)
        tab_width = 1;
    int a, b;
    if (start == end) {
        a = 0;
        b = buf->length();
    } else {
        line_span(buf, start, end, a, b);
    }
    std::string text = buffer_text(buf, a, b);
    std::string out;
    int changed = 0;
    for (auto &l : split_lines(text)) {
        size_t ind = indent_len(l);
        int width = 0;
        for (size_t i = 0; i < ind; i++)
            width = l[i] == '\t' ? (width / tab_width + 1) * tab_width : width + 1;
        std::string lead = to_spaces ? std::string(width, ' ')
                                     : std::string(width / tab_width, '\t') +
                                           std::string(width % tab_width, ' ');
        if (lead != l.substr(0, ind))
            changed++;
        out += lead + l.substr(ind);
    }
    replace_range(buf, a, b, out);
    return changed;
}

}  // namespace

int tabs_to_spaces(Fl_Text_Buffer *buf, int start, int end, int tab_width) {
    return convert_leading(buf, start, end, tab_width, true);
}

int spaces_to_tabs(Fl_Text_Buffer *buf, int start, int end, int tab_width) {
    return convert_leading(buf, start, end, tab_width, false);
}

}  // namespace glimmer
