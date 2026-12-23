// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Highlighter.h"

#include <memory>
#include <FL/Fl_Text_Buffer.H>

#include <algorithm>
#include <cctype>
#include <string_view>
#include <cstdlib>
#include <cstring>
#include <string>

namespace glimmer {

namespace {

int count_newlines(const char *s, int len) {
    int n = 0;
    for (int i = 0; i < len; i++)
        if (s[i] == '\n')
            n++;
    return n;
}

std::string buffer_range(Fl_Text_Buffer *buf, int start, int end) {
    const std::unique_ptr<char, void (*)(void *)> t(buf->text_range(start, end), std::free);
    std::string s = t ? t.get() : "";
    return s;
}

struct Match {
    int start = -1;
    int end = -1;
};

// First match of re in line at or after pos.
Match search(const Regex &re, const std::string &line, int pos) {
    Match m;
    if (!re.search(line, pos, m.start, m.end))
        m.start = m.end = -1;
    return m;
}

bool is_word(char c) {
    return std::isalnum((unsigned char)c) || c == '_';
}

// First word of the sorted list at or after pos, as "\b(...)\b" would find.
Match search_words(const std::vector<std::string> &words, const std::string &line, int pos) {
    Match m;
    int n = int(line.size());
    int i = pos;
    // A match must start at a word start.
    if (i > 0 && i < n && is_word(line[i - 1]) && is_word(line[i]))
        while (i < n && is_word(line[i]))
            i++;
    while (i < n) {
        while (i < n && !is_word(line[i]))
            i++;
        int st = i;
        while (i < n && is_word(line[i]))
            i++;
        if (i > st &&
            std::binary_search(words.begin(), words.end(), std::string_view(line).substr(st, i - st),
                               [](auto a, auto b) { return std::string_view(a) < std::string_view(b); })) {
            m.start = st;
            m.end = i;
            return m;
        }
    }
    return m;
}

}  // namespace

Highlighter::Highlighter(Fl_Text_Buffer *text, Fl_Text_Buffer *style)
    : text_(text), style_(style) {
    style_->canUndo(0);
    reset_states();
    dirty_from_ = 0;
    must_reach_ = int(line_state_.size()) - 1;
}

Highlighter::~Highlighter() = default;

void Highlighter::reset_states() {
    int lines = text_->count_lines(0, text_->length()) + 1;
    line_state_.assign(lines, -1);
    // Keep the style buffer the same length as the text.
    int tl = text_->length(), sl = style_->length();
    if (sl != tl) {
        std::string fill(tl, style_char(Style::Default, Overlay::None));
        style_->text(fill.c_str());
    }
}

void Highlighter::set_language(const LanguageDef *lang) {
    lang_ = lang;
    rehighlight();
}

void Highlighter::set_enabled(bool on) {
    if (on == enabled_)
        return;
    enabled_ = on;
    rehighlight();
}

void Highlighter::rehighlight() {
    std::fill(line_state_.begin(), line_state_.end(), -1);
    mark_dirty(0, int(line_state_.size()) - 1);
}

void Highlighter::mark_dirty(int first, int last) {
    if (dirty_from_ < 0 || first < dirty_from_)
        dirty_from_ = first;
    must_reach_ = std::max(must_reach_, last);
}

void Highlighter::text_modified(int pos, int inserted, int deleted,
                                const char *deleted_text) {
    if (inserted == 0 && deleted == 0)
        return;  // selection change or restyle only
    // Keep the style buffer in step with the text.
    if (deleted > 0)
        style_->remove(pos, pos + deleted);
    if (inserted > 0) {
        std::string fill(inserted, style_char(Style::Default, overlay_for(-1)));
        style_->insert(pos, fill.c_str());
    }

    int line = text_->count_lines(0, pos);
    int removed_lines = deleted_text ? count_newlines(deleted_text, deleted) : 0;
    int added_lines = 0;
    if (inserted > 0) {
        std::string ins = buffer_range(text_, pos, pos + inserted);
        added_lines = count_newlines(ins.data(), int(ins.size()));
    }

    // Line indices after the edit point shift.
    if (removed_lines > 0) {
        int a = std::min(line + 1, int(line_state_.size()));
        int b = std::min(line + 1 + removed_lines, int(line_state_.size()));
        line_state_.erase(line_state_.begin() + a, line_state_.begin() + b);
        if (dirty_from_ > line)
            dirty_from_ = std::max(line, dirty_from_ - removed_lines);
        if (must_reach_ > line)
            must_reach_ = std::max(line, must_reach_ - removed_lines);
    }
    if (added_lines > 0) {
        int a = std::min(line + 1, int(line_state_.size()));
        // New lines start in an unknown state; -2 never equals a real one.
        line_state_.insert(line_state_.begin() + a, added_lines, -2);
        if (dirty_from_ > line)
            dirty_from_ += added_lines;
        if (must_reach_ > line)
            must_reach_ += added_lines;
    }
    if (line_state_.empty())
        line_state_.push_back(-1);

    mark_dirty(line, line + added_lines);
    if (bracket_[0] >= 0 || bracket_[1] >= 0) {
        // Positions are stale after an edit; the owner sets them again.
        bracket_[0] = bracket_[1] = -1;
    }
}

Overlay Highlighter::overlay_for(int line) const {
    if (line < 0 || !line_overlay)
        return Overlay::None;
    return line_overlay(line);
}

int Highlighter::highlight_line(const std::string &line, int state,
                                std::string &styles) const {
    const int len = int(line.size());
    styles.assign(len, char(Style::Default));
    if (!active())
        return -1;
    if (state >= int(lang_->syntax_items.size()))
        state = -1;

    const auto &syn = lang_->syntax_items;
    const auto &pat = lang_->pattern_items;
    const auto &emb = lang_->embedded_items;
    const int n_syn = int(syn.size()), n_pat = int(pat.size());
    const int n_all = n_syn + n_pat + int(emb.size());

    // Cached next match per candidate; recomputed when pos passes it.
    std::vector<Match> cache(n_all);
    std::vector<char> valid(n_all, 0);

    auto fill = [&](int a, int b, Style s) {
        for (int i = std::max(0, a); i < std::min(b, len); i++)
            styles[i] = char(s);
    };

    int pos = 0;
    int last_pos = -1, stuck = 0;
    while (pos < len) {
        // Empty start and end matches could loop forever at one place.
        if (pos == last_pos) {
            if (++stuck > 2) {
                pos++;
                stuck = 0;
                continue;
            }
        } else {
            last_pos = pos;
            stuck = 0;
        }
        if (state >= 0) {
            const SyntaxItem &item = syn[state];
            Match m = search(item.end, line, pos);
            if (m.start < 0) {
                fill(pos, len, item.style);
                return state;
            }
            fill(pos, m.end, item.style);
            state = -1;
            pos = m.end;
            std::fill(valid.begin(), valid.end(), 0);
            continue;
        }

        // Find the earliest candidate at or after pos.
        int best = -1;
        Match best_m;
        for (int i = 0; i < n_all; i++) {
            if (!valid[i] || cache[i].start < pos) {
                if (i >= n_syn && i < n_syn + n_pat && !pat[i - n_syn].words.empty()) {
                    cache[i] = search_words(pat[i - n_syn].words, line, pos);
                } else {
                    const Regex &re = i < n_syn   ? syn[i].start
                                           : i < n_syn + n_pat ? pat[i - n_syn].regex
                                                               : emb[i - n_syn - n_pat].outside;
                    cache[i] = search(re, line, pos);
                }
                valid[i] = 1;
            }
            const Match &m = cache[i];
            if (m.start < 0)
                continue;
            // Earliest start wins; on a tie the earlier candidate (syntax
            // items before patterns) wins, as in Glimmer.
            if (best < 0 || m.start < best_m.start) {
                best = i;
                best_m = m;
            }
        }
        if (best < 0)
            return -1;  // rest of the line is default

        if (best < n_syn) {
            fill(best_m.start, best_m.end, syn[best].style);
            state = best;
            pos = best_m.end;  // the end regex is searched from here
            std::fill(valid.begin(), valid.end(), 0);
            if (pos >= len) {
                // The item starts at the very end; its end may be on
                // this line only if it can match an empty string.
                Match e = search(syn[best].end, line, pos);
                if (e.start >= 0)
                    state = -1;
                return state;
            }
        } else if (best < n_syn + n_pat) {
            const PatternItem &p = pat[best - n_syn];
            if (best_m.end == best_m.start) {
                pos = best_m.start + 1;  // empty match: skip a character
                continue;
            }
            fill(best_m.start, best_m.end, p.style);
            pos = best_m.end;
        } else {
            const EmbeddedItem &e = emb[best - n_syn - n_pat];
            if (best_m.end == best_m.start) {
                pos = best_m.start + 1;
                continue;
            }
            std::string inner = line.substr(best_m.start, best_m.end - best_m.start);
            int ip = 0;
            while (ip < int(inner.size())) {
                Match im = search(e.inside, inner, ip);
                if (im.start < 0)
                    break;
                if (im.end == im.start) {
                    ip = im.start + 1;
                    continue;
                }
                fill(best_m.start + im.start, best_m.start + im.end, e.style);
                ip = im.end;
            }
            pos = best_m.end;
        }
    }
    return state;
}

void Highlighter::write_styles(int start, const std::string &base, int line) {
    Overlay ov = overlay_for(line);
    std::string out(base.size(), 'A');
    for (size_t i = 0; i < base.size(); i++) {
        int p = start + int(i);
        Overlay o = (p == bracket_[0] || p == bracket_[1]) ? Overlay::Bracket : ov;
        out[i] = style_char(Style((unsigned char)base[i]), o);
    }
    if (out.empty())
        return;
    std::string cur = buffer_range(style_, start, start + int(out.size()));
    if (cur != out) {
        style_->replace(start, start + int(out.size()), out.c_str());
        if (on_restyle)
            on_restyle(start, start + int(out.size()));
    }
}

bool Highlighter::run(int max_lines) {
    if (dirty_from_ < 0)
        return false;
    if (style_->length() != text_->length())
        reset_states();

    int nlines = int(line_state_.size());
    int line = std::min(dirty_from_, nlines - 1);
    int pos = text_->skip_lines(0, line);
    int state = line_state_[line] == -2 ? -1 : line_state_[line];
    if (!active())
        state = -1;
    line_state_[line] = state;

    std::string styles;
    int done = 0;
    for (;;) {
        int end = text_->line_end(pos);
        bool has_nl = end < text_->length();
        int next_start = has_nl ? end + 1 : end;
        std::string text = buffer_range(text_, pos, next_start);
        int next_state = highlight_line(text, state, styles);
        write_styles(pos, styles, line);
        done++;

        if (!has_nl || line + 1 >= nlines) {
            dirty_from_ = -1;
            must_reach_ = -1;
            break;
        }
        line++;
        pos = next_start;
        bool unchanged = line_state_[line] == next_state;
        line_state_[line] = next_state;
        state = next_state;
        if (unchanged && line > must_reach_) {
            dirty_from_ = -1;
            must_reach_ = -1;
            break;
        }
        if (done >= max_lines) {
            // Whatever restarts the work earlier must get at least here,
            // since this line's state may still be propagating.
            dirty_from_ = line;
            must_reach_ = std::max(must_reach_, line);
            break;
        }
    }
    if (on_progress)
        on_progress();
    return dirty_from_ >= 0;
}

void Highlighter::run_all() {
    while (run(1 << 30)) {
    }
}

void Highlighter::refresh_overlay(int line) {
    if (line < 0)
        return;
    int start = text_->skip_lines(0, line);
    int end = text_->line_end(start);
    if (end < text_->length())
        end++;  // include the newline so the background reaches the edge
    if (end <= start || style_->length() < end)
        return;
    std::string cur = buffer_range(style_, start, end);
    std::string base(cur.size(), 0);
    for (size_t i = 0; i < cur.size(); i++)
        base[i] = char(style_base(cur[i]));
    write_styles(start, base, line);
}

void Highlighter::set_bracket_positions(int a, int b) {
    int old[2] = {bracket_[0], bracket_[1]};
    bracket_[0] = a;
    bracket_[1] = b;
    for (int p : {old[0], old[1], a, b}) {
        if (p < 0 || p >= style_->length())
            continue;
        refresh_overlay(text_->count_lines(0, p));
    }
}

}  // namespace glimmer
