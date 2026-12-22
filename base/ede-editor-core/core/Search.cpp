// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Tr.h"
#include "Search.h"

namespace glimmer {

std::string regex_escape(const std::string &s) {
    std::string out;
    for (char c : s) {
        switch (c) {
        case '^': case '$': case '\\': case '.': case '*': case '+': case '?':
        case '(': case ')': case '[': case ']': case '{': case '}': case '|':
        case '/':
            out += '\\';
            [[fallthrough]];
        default:
            out += c;
        }
    }
    return out;
}

bool Searcher::set_pattern(const std::string &pattern, const SearchOptions &opt) {
    valid_ = false;
    is_regex_ = opt.regex;
    error_.clear();
    if (pattern.empty()) {
        error_ = _("Empty search text");
        return false;
    }
    std::string p = opt.regex ? pattern : regex_escape(pattern);
    if (opt.whole_word)
        p = "\\b(?:" + p + ")\\b";
    auto flags = std::regex::ECMAScript | std::regex::multiline;
    if (!opt.match_case)
        flags |= std::regex::icase;
    try {
        re_ = std::regex(p, flags);
        valid_ = true;
    } catch (const std::regex_error &e) {
        error_ = std::string(_("Invalid regular expression: ")) + e.what();
    }
    return valid_;
}

SearchMatch Searcher::find_forward(const std::string &text, int from, int limit) const {
    SearchMatch m;
    if (!valid_ || from > int(text.size()))
        return m;
    auto begin = text.cbegin() + from;
    auto end = text.cbegin() + std::min<int>(limit, int(text.size()));
    std::smatch sm;
    auto flags = from > 0 ? std::regex_constants::match_prev_avail
                          : std::regex_constants::match_default;
    while (begin <= end) {
        try {
            if (!std::regex_search(begin, text.cend(), sm, re_, flags))
                return m;
        } catch (const std::regex_error &) {
            return m;
        }
        int s = int(sm.position(0) + (begin - text.cbegin()));
        int e = s + int(sm.length(0));
        if (s > limit)
            return m;
        if (e > s) {
            m.start = s;
            m.end = e;
            return m;
        }
        // Empty match: try again one character later.
        if (s >= int(text.size()))
            return m;
        begin = text.cbegin() + s + 1;
        flags = std::regex_constants::match_prev_avail;
    }
    return m;
}

SearchMatch Searcher::find(const std::string &text, int from, bool forward, bool wrap) const {
    if (!valid_)
        return {};
    int n = int(text.size());
    from = std::max(0, std::min(from, n));
    if (forward) {
        SearchMatch m = find_forward(text, from, n);
        if (!m && wrap)
            m = find_forward(text, 0, from);
        return m;
    }
    // Backward: the last match ending at or before from.
    auto last_before = [&](int limit_end) {
        SearchMatch best;
        int p = 0;
        for (;;) {
            SearchMatch m = find_forward(text, p, n);
            if (!m || m.end > limit_end)
                break;
            best = m;
            p = m.start + 1;
        }
        return best;
    };
    SearchMatch m = last_before(from);
    if (!m && wrap) {
        // Last match in the whole text.
        m = last_before(n);
        if (m && m.end <= from)
            m = {};
    }
    return m;
}

std::string Searcher::replacement(const std::string &text, const SearchMatch &m,
                                  const std::string &replace_with) const {
    // Only regular expressions expand $1, $& and so on.
    if (!valid_ || !m || !is_regex_)
        return replace_with;
    std::smatch sm;
    auto begin = text.cbegin() + m.start;
    auto flags = m.start > 0 ? std::regex_constants::match_prev_avail
                             : std::regex_constants::match_default;
    try {
        if (std::regex_search(begin, text.cend(), sm, re_,
                              flags | std::regex_constants::match_continuous))
            return sm.format(replace_with);
    } catch (const std::regex_error &) {
    }
    return replace_with;
}

std::string Searcher::replace_all(const std::string &text, int start, int end,
                                  const std::string &replace_with, int &count) const {
    count = 0;
    if (!valid_)
        return text;
    std::string out = text.substr(0, start);
    int p = start;
    while (p <= end) {
        SearchMatch m = find_forward(text, p, end);
        if (!m || m.end > end)
            break;
        out.append(text, p, m.start - p);
        out += replacement(text, m, replace_with);
        p = m.end;
        count++;
    }
    out.append(text, p, std::string::npos);
    return out;
}

}  // namespace glimmer
