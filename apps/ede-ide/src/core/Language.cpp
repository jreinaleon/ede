// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Tr.h"
#include "Language.h"

#include "RegexConvert.h"
#include "Xml.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <map>

namespace fs = std::filesystem;

namespace glimmer {

namespace {

struct StyleName {
    const char *name;
    Style style;
};

constexpr StyleName kStyleNames[] = {
    {"default", Style::Default},
    {"comment", Style::Comment},
    {"string", Style::String},
    {"character", Style::Character},
    {"char_string", Style::Character},
    {"char", Style::Character},
    {"keyword", Style::Keyword},
    {"data_type", Style::DataType},
    {"function", Style::Function},
    {"preprocessor", Style::Preprocessor},
    {"macro", Style::Macro},
    {"decimal", Style::Decimal},
    {"hexadecimal", Style::Hex},
    {"hexidecimal", Style::Hex},  // spelling used by the original files
    {"octal", Style::Octal},
    {"operator", Style::Operator},
    {"punctuation", Style::Punctuation},
    {"variable", Style::Variable},
    {"symbol", Style::Symbol},
};

std::string trim(const std::string &s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos)
        return {};
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

std::optional<bool> parse_bool(const std::string &s) {
    std::string t = trim(s);
    if (t.empty())
        return std::nullopt;
    if (t == "1" || t == "true" || t == "yes")
        return true;
    if (t == "0" || t == "false" || t == "no")
        return false;
    return std::nullopt;
}

std::optional<int> parse_int(const std::string &s) {
    std::string t = trim(s);
    if (t.empty())
        return std::nullopt;
    try {
        int v = std::stoi(t);
        if (v > 0 && v <= 32)
            return v;
    } catch (...) {
    }
    return std::nullopt;
}

// Commands of the original files are wrapped in "glimmerout" (an output
// helper of Glimmer 1.x) and redirect stderr; neither is needed here.
std::string clean_command(const std::string &cmd) {
    std::string c = trim(cmd);
    if (c == "null")
        return {};
    const std::string prefix = "glimmerout ";
    if (c.compare(0, prefix.size(), prefix) == 0)
        c = c.substr(prefix.size());
    const std::string redir = " 2>&1";
    if (c.size() >= redir.size() &&
        c.compare(c.size() - redir.size(), redir.size(), redir) == 0)
        c = c.substr(0, c.size() - redir.size());
    return trim(c);
}

Style node_style(const XmlNode *n) {
    std::string s = n->child_text("style");
    if (s.empty())
        s = n->child_text("class");
    return style_from_name(trim(s));
}

}  // namespace

Style style_from_name(const std::string &name) {
    for (const auto &sn : kStyleNames)
        if (name == sn.name)
            return sn.style;
    return Style::Default;
}

const char *style_name(Style s) {
    for (const auto &sn : kStyleNames)
        if (sn.style == s)
            return sn.name;
    return "default";
}

std::vector<std::string> word_list_of(const std::string &re) {
    const std::string head = "\\b\\(", tail = "\\)\\b";
    std::vector<std::string> words;
    if (re.size() <= head.size() + tail.size() || re.compare(0, head.size(), head) != 0 ||
        re.compare(re.size() - tail.size(), tail.size(), tail) != 0)
        return {};
    std::string body = re.substr(head.size(), re.size() - head.size() - tail.size());
    size_t a = 0;
    for (;;) {
        size_t b = body.find("\\|", a);
        std::string w = body.substr(a, b == std::string::npos ? std::string::npos : b - a);
        if (w.empty())
            return {};
        for (char c : w)
            if (!(std::isalnum((unsigned char)c) || c == '_'))
                return {};
        words.push_back(w);
        if (b == std::string::npos)
            break;
        a = b + 2;
    }
    std::sort(words.begin(), words.end());
    return words;
}

Regex compile_glimmer_regex(const std::string &re) { return Regex(glimmer_regex_to_ecma(re)); }

std::unique_ptr<LanguageDef> load_language(const std::string &path, std::string *error) {
    std::string xml_error;
    auto root = xml_parse_file(path, &xml_error);
    if (!root) {
        if (error)
            *error = path + ": " + xml_error;
        return nullptr;
    }
    // <glimmer-language-spec> is an older name of the same format.
    if (root->name != "glimmer-definition" && root->name != "glimmer-language-spec") {
        if (error)
            *error = path + _(": not a <glimmer-definition>");
        return nullptr;
    }

    auto lang = std::make_unique<LanguageDef>();
    lang->path = path;
    lang->id = fs::path(path).stem().string();

    if (const XmlNode *st = root->child("settings")) {
        lang->name = trim(st->child_text("language"));
        lang->compile = clean_command(st->child_text("compiler"));
        lang->debug = clean_command(st->child_text("debugger"));
        lang->execute = clean_command(st->child_text("execution"));
        lang->auto_indent = parse_bool(st->child_text("auto-indent"));
        lang->use_spaces = parse_bool(st->child_text("use-spaces"));
        lang->tab_width = parse_int(st->child_text("tab-stop"));
        lang->line_comment = trim(st->child_text("line-comment"));
        lang->block_comment_start = trim(st->child_text("block-comment-start"));
        lang->block_comment_end = trim(st->child_text("block-comment-end"));
        std::string ia = trim(st->child_text("indent-after"));
        if (!ia.empty()) {
            try {
                lang->indent_after = compile_glimmer_regex(ia);
                lang->indent_after_source = ia;
            } catch (const RegexError &e) {
                lang->warnings.push_back("indent-after: " + std::string(e.what()));
            }
        }
    }
    if (lang->name.empty())
        lang->name = lang->id;

    if (const XmlNode *mt = root->child("mime-types")) {
        for (const XmlNode *e : mt->children_named("extension")) {
            std::string ext = trim(e->text);
            if (!ext.empty())
                lang->extensions.push_back(ext);
        }
        for (const XmlNode *m : mt->children_named("mime-type")) {
            std::string t = trim(m->text);
            if (!t.empty())
                lang->mime_types.push_back(t);
        }
    }

    // Regular expressions keep their spaces: only a trailing newline from
    // pretty printing would matter and the files do not have one.
    if (const XmlNode *si = root->child("syntax-items")) {
        for (const XmlNode *n : si->children_named("syntax-item")) {
            SyntaxItem item;
            item.name = trim(n->child_text("name"));
            item.style = node_style(n);
            try {
                item.start = compile_glimmer_regex(n->child_text("start-regex"));
                item.end = compile_glimmer_regex(n->child_text("end-regex"));
                lang->syntax_items.push_back(std::move(item));
            } catch (const RegexError &e) {
                lang->warnings.push_back("syntax-item " + item.name + ": " + e.what());
            }
        }
    }
    if (const XmlNode *pi = root->child("pattern-items")) {
        for (const XmlNode *n : pi->children_named("pattern-item")) {
            PatternItem item;
            item.name = trim(n->child_text("name"));
            item.style = node_style(n);
            try {
                std::string re = n->child_text("regex");
                item.regex = compile_glimmer_regex(re);
                item.words = word_list_of(re);
                lang->pattern_items.push_back(std::move(item));
            } catch (const RegexError &e) {
                lang->warnings.push_back("pattern-item " + item.name + ": " + e.what());
            }
        }
    }
    if (const XmlNode *ei = root->child("embedded-items")) {
        for (const XmlNode *n : ei->children_named("embedded-item")) {
            EmbeddedItem item;
            item.name = trim(n->child_text("name"));
            item.style = node_style(n);
            try {
                item.outside = compile_glimmer_regex(n->child_text("outside-regex"));
                item.inside = compile_glimmer_regex(n->child_text("inside-regex"));
                lang->embedded_items.push_back(std::move(item));
            } catch (const RegexError &e) {
                lang->warnings.push_back("embedded-item " + item.name + ": " + e.what());
            }
        }
    }
    return lang;
}

void LanguageManager::load_directories(const std::vector<std::string> &dirs) {
    std::map<std::string, std::string> by_file;  // file name -> path
    for (const auto &d : dirs) {
        std::error_code ec;
        if (!fs::is_directory(d, ec))
            continue;
        for (const auto &entry : fs::directory_iterator(d, ec)) {
            if (entry.path().extension() == ".lang")
                by_file[entry.path().filename().string()] = entry.path().string();
        }
    }
    langs_.clear();
    errors_.clear();
    for (const auto &[file, path] : by_file) {
        std::string err;
        auto lang = load_language(path, &err);
        if (!lang) {
            errors_.push_back(err);
            continue;
        }
        for (const auto &w : lang->warnings)
            errors_.push_back(path + ": " + w);
        langs_.push_back(std::move(lang));
    }
    std::sort(langs_.begin(), langs_.end(), [](const auto &a, const auto &b) {
        return a->name < b->name;
    });
}

const LanguageDef *LanguageManager::for_filename(const std::string &path) const {
    std::string base = fs::path(path).filename().string();
    std::string ext;
    size_t dot = base.rfind('.');
    if (dot != std::string::npos && dot + 1 < base.size())
        ext = base.substr(dot + 1);

    auto lower = [](std::string s) {
        for (auto &c : s)
            c = char(std::tolower((unsigned char)c));
        return s;
    };

    // Exact matches first (".C" is C++ and ".c" is C), then ignoring case.
    for (int pass = 0; pass < 2; pass++) {
        for (const auto &l : langs_) {
            for (const auto &e : l->extensions) {
                bool hit = pass == 0
                               ? (e == base || (!ext.empty() && e == ext))
                               : (lower(e) == lower(base) ||
                                  (!ext.empty() && lower(e) == lower(ext)));
                if (hit)
                    return l.get();
            }
        }
    }
    return nullptr;
}

const LanguageDef *LanguageManager::by_name(const std::string &name) const {
    for (const auto &l : langs_)
        if (l->name == name)
            return l.get();
    return nullptr;
}

const LanguageDef *LanguageManager::by_id(const std::string &id) const {
    for (const auto &l : langs_)
        if (l->id == id)
            return l.get();
    return nullptr;
}

}  // namespace glimmer
