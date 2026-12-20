// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "RegexConvert.h"

#include <cctype>

namespace glimmer {

namespace {

bool is_ecma_special(char c) {
    switch (c) {
    case '^': case '$': case '\\': case '.': case '*': case '+': case '?':
    case '(': case ')': case '[': case ']': case '{': case '}': case '|':
    case '/':
        return true;
    default:
        return false;
    }
}

// Copy a bracket expression starting at re[i] == '['; returns the index
// after the closing ']'.
size_t convert_bracket(const std::string &re, size_t i, std::string &out) {
    out += '[';
    i++;
    if (i < re.size() && re[i] == '^') {
        out += '^';
        i++;
    }
    // A ']' right after '[' or '[^' is a literal member.
    if (i < re.size() && re[i] == ']') {
        out += "\\]";
        i++;
    }
    while (i < re.size() && re[i] != ']') {
        char c = re[i];
        if (c == '[' && i + 1 < re.size() && re[i + 1] == ':') {
            // POSIX class such as [:alpha:]; std::regex understands it.
            size_t e = re.find(":]", i + 2);
            if (e != std::string::npos) {
                out.append(re, i, e + 2 - i);
                i = e + 2;
                continue;
            }
        }
        if (c == '\\') {
            // Emacs treats a backslash in brackets literally, but the .lang
            // files use it both ways: "[ \t]" means a tab, "[\\d]" a digit
            // and "[.+\]" a backslash. Follow the intent of the files.
            char n = i + 1 < re.size() ? re[i + 1] : '\0';
            char n2 = i + 2 < re.size() ? re[i + 2] : '\0';
            if (n == ']' || n == '\0') {
                out += "\\\\";
                i++;
                continue;
            }
            if (n == '\\' && (n2 == 'd' || n2 == 'w' || n2 == 's' || n2 == 'D' ||
                              n2 == 'W' || n2 == 'S')) {
                out += '\\';
                out += n2;
                i += 3;
                continue;
            }
            switch (n) {
            case '\\': out += "\\\\"; break;
            case 't': case 'n': case 'r': case 'f': case 'v':
            case 'd': case 'w': case 's': case 'D': case 'W': case 'S':
                out += '\\';
                out += n;
                break;
            case '-': case '^': case '[':
                out += '\\';
                out += n;
                break;
            default:
                out += n;  // "\." and the like: the character itself
            }
            i += 2;
            continue;
        } else if (c == '[') {
            out += "\\[";
        } else {
            out += c;
        }
        i++;
    }
    if (i < re.size())
        i++;  // ']'
    out += ']';
    return i;
}

}  // namespace

std::string glimmer_regex_to_ecma(const std::string &re) {
    std::string out;
    out.reserve(re.size() + 8);
    size_t i = 0;
    while (i < re.size()) {
        char c = re[i];
        if (c == '[') {
            i = convert_bracket(re, i, out);
            continue;
        }
        if (c == '\\' && i + 1 < re.size()) {
            char n = re[i + 1];
            i += 2;
            switch (n) {
            case '(': out += '('; break;
            case ')': out += ')'; break;
            case '|': out += '|'; break;
            case '{': out += '{'; break;
            case '}': out += '}'; break;
            case '<': case '>': out += "\\b"; break;
            case '`': out += '^'; break;
            case '\'': out += '$'; break;
            case 'b': case 'B': case 'w': case 'W': case 'n': case 't':
            case 'r': case 'f': case 'v': case 'd': case 'D': case 's':
            case 'S':
                out += '\\';
                out += n;
                break;
            default:
                if (std::isalnum((unsigned char)n)) {
                    // Unknown letter escape: take the letter literally.
                    out += n;
                } else if (is_ecma_special(n)) {
                    out += '\\';
                    out += n;
                } else {
                    // "\ " and similar: a literal character.
                    out += n;
                }
            }
            continue;
        }
        switch (c) {
        case '(': out += "\\("; break;
        case ')': out += "\\)"; break;
        case '|': out += "\\|"; break;
        case '{': out += "\\{"; break;
        case '}': out += "\\}"; break;
        case '/': out += "\\/"; break;
        case '+': case '*': case '?':
            // A repetition operator with nothing to repeat is literal in
            // Emacs syntax (e.g. "++" as an operator list item).
            if (out.empty() || out.back() == '(' || out.back() == '|' || out.back() == '^' ||
                (out.size() >= 2 && out[out.size() - 2] != '\\' &&
                 (out.back() == '*' || out.back() == '+' || out.back() == '?') &&
                 c != '?')) {
                out += '\\';
                out += c;
            } else {
                out += c;
            }
            break;
        default:
            out += c;
        }
        i++;
    }
    return out;
}

}  // namespace glimmer
