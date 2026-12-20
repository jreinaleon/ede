// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Text search and replace on a string or Fl_Text_Buffer.
#pragma once

#include <optional>
#include <regex>
#include <string>

class Fl_Text_Buffer;

namespace glimmer {

struct SearchOptions {
    bool match_case = false;
    bool whole_word = false;
    bool regex = false;  // ECMAScript syntax (std::regex)
};

struct SearchMatch {
    int start = -1;
    int end = -1;
    explicit operator bool() const { return start >= 0; }
};

class Searcher {
public:
    // Returns false and sets error() if the pattern is invalid.
    bool set_pattern(const std::string &pattern, const SearchOptions &opt);
    const std::string &error() const { return error_; }
    bool valid() const { return valid_; }

    // First match starting at or after from (forward) or ending at or
    // before from (backward). With wrap, continue at the other end.
    SearchMatch find(const std::string &text, int from, bool forward, bool wrap) const;

    // Replacement text for the match at m (expands $1... for regexes).
    std::string replacement(const std::string &text, const SearchMatch &m,
                            const std::string &replace_with) const;

    // Replace every match inside [start, end) of text; returns the new
    // text and the number of replacements.
    std::string replace_all(const std::string &text, int start, int end,
                            const std::string &replace_with, int &count) const;

private:
    std::regex re_;
    bool valid_ = false;
    bool is_regex_ = false;
    std::string error_;
    // Empty matches are skipped by the searches.
    SearchMatch find_forward(const std::string &text, int from, int limit) const;
};

// Escape a literal string for use in an ECMAScript regex.
std::string regex_escape(const std::string &s);

}  // namespace glimmer
