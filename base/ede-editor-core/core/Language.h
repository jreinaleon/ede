// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Language definitions read from Glimmer .lang files.
#pragma once

#include <memory>
#include <optional>
#include "Regex.h"

#include <string>
#include <vector>

namespace glimmer {

// Text styles used by the highlighter. The values index the style table.
enum class Style : unsigned char {
    Default = 0,
    Comment,
    String,
    Character,
    Keyword,
    DataType,
    Function,
    Preprocessor,
    Macro,
    Decimal,
    Hex,
    Octal,
    Operator,
    Punctuation,
    Variable,
    Symbol,
    Count
};

constexpr int kStyleCount = int(Style::Count);

// Map a .lang style name ("keyword", "data_type", ...) to a Style.
Style style_from_name(const std::string &name);
// Name used in preferences and color schemes.
const char *style_name(Style s);

struct SyntaxItem {
    std::string name;
    Regex start;
    Regex end;
    Style style = Style::Default;
};

struct PatternItem {
    std::string name;
    Regex regex;
    Style style = Style::Default;
    // Fast path for word lists ("\\b\\(if\\|else\\)\\b"): the words, sorted,
    // searched without the regex engine. Empty for other patterns.
    std::vector<std::string> words;
};

// The words of a Glimmer word-list pattern, or an empty list.
std::vector<std::string> word_list_of(const std::string &glimmer_regex);

struct EmbeddedItem {
    std::string name;
    Regex outside;
    Regex inside;
    Style style = Style::Default;
};

struct LanguageDef {
    std::string name;  // display name, from <language>
    std::string id;    // file name without ".lang", e.g. "cpp"
    std::string path;

    std::vector<std::string> extensions;  // also full file names ("Makefile")
    std::vector<std::string> mime_types;

    // Build commands; empty when not set. See BuildCommand.h.
    std::string compile;
    std::string debug;
    std::string execute;

    // Unset means "use the preferences".
    std::optional<bool> auto_indent;
    std::optional<bool> use_spaces;
    std::optional<int> tab_width;

    // Comment syntax (ede-ide extension of the format).
    std::string line_comment;         // e.g. "//"
    std::string block_comment_start;  // e.g. "/*"
    std::string block_comment_end;    // e.g. "*/"

    // Extra indentation after a line matching this (e.g. "\{\s*$").
    std::optional<Regex> indent_after;
    std::string indent_after_source;

    std::vector<SyntaxItem> syntax_items;
    std::vector<PatternItem> pattern_items;
    std::vector<EmbeddedItem> embedded_items;

    // Errors found while loading (bad regular expressions are skipped).
    std::vector<std::string> warnings;
};

// Load one .lang file. Returns nullptr on a fatal error (unreadable file,
// malformed XML, no <glimmer-definition>).
std::unique_ptr<LanguageDef> load_language(const std::string &path,
                                           std::string *error = nullptr);

// Compile a Glimmer regular expression; throws RegexError.
Regex compile_glimmer_regex(const std::string &re);

class LanguageManager {
public:
    // Load every *.lang file of the directories; a file in a later
    // directory replaces one with the same name from an earlier one.
    void load_directories(const std::vector<std::string> &dirs);

    const std::vector<std::unique_ptr<LanguageDef>> &languages() const { return langs_; }

    // Language for a file name (extension or whole name), or nullptr.
    const LanguageDef *for_filename(const std::string &path) const;
    const LanguageDef *by_name(const std::string &name) const;
    const LanguageDef *by_id(const std::string &id) const;

    // Messages about files that failed to load.
    const std::vector<std::string> &errors() const { return errors_; }

private:
    std::vector<std::unique_ptr<LanguageDef>> langs_;
    std::vector<std::string> errors_;
};

}  // namespace glimmer
