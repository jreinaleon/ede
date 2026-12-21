// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Tr.h"
#include "BuildCommand.h"

#include <filesystem>
#include <regex>

namespace fs = std::filesystem;

namespace glimmer {

std::string shell_quote(const std::string &s) {
    std::string out = "'";
    for (char c : s) {
        if (c == '\'')
            out += "'\\''";
        else
            out += c;
    }
    out += "'";
    return out;
}

std::string expand_command(const std::string &cmd, const std::string &path,
                           bool &in_terminal) {
    fs::path p(path);
    std::string full = path;
    std::string dir = p.has_parent_path() ? p.parent_path().string() : ".";
    std::string name = p.filename().string();
    std::string stem = p.stem().string();

    std::string c = cmd;
    in_terminal = false;
    size_t lead = c.find_first_not_of(" \t");
    if (lead != std::string::npos && c.compare(lead, 6, "%term%") == 0) {
        in_terminal = true;
        c = c.substr(lead + 6);
        size_t a = c.find_first_not_of(" \t");
        c = a == std::string::npos ? "" : c.substr(a);
    }

    std::string out;
    for (size_t i = 0; i < c.size(); i++) {
        if (c[i] != '%' || i + 1 >= c.size()) {
            out += c[i];
            continue;
        }
        char n = c[i + 1];
        switch (n) {
        case 'f': case '2': out += name; break;
        case 'p': out += full; break;
        case 'd': case '1': out += dir; break;
        case 'n': case '3': out += stem; break;
        case '%': out += '%'; break;
        default:
            out += '%';
            out += n;
        }
        i++;
    }
    return out;
}

std::string wrap_in_terminal(const std::string &terminal, const std::string &args,
                             const std::string &command) {
    // $status is expanded by the shell, so the two sentences are translated apart
    std::string script = command + "; status=$?; echo; echo \"[" + _("exit status") +
                         " $status] " + _("Press Enter to close.") + "\"; read dummy";
    std::string out = terminal;
    if (!args.empty())
        out += " " + args;
    return out + " sh -c " + shell_quote(script);
}

std::optional<OutputLocation> parse_output_line(const std::string &line) {
    static const std::regex gcc(R"(^([^:\s][^:]*):(\d+):(?:(\d+):)?\s*(.*)$)");
    static const std::regex paren(R"(^([^(\s][^(]*)\((\d+)(?:,(\d+))?\)\s*:\s*(.*)$)");
    static const std::regex python(R"re(^\s*File "([^"]+)", line (\d+))re");
    static const std::regex perl(R"( at (\S+) line (\d+)[.,])");
    static const std::regex included(R"(^(?:In file included|\s+) from (\S+):(\d+)(?::(\d+))?[,:])");

    std::smatch m;
    OutputLocation loc;
    std::string rest;
    if (std::regex_search(line, m, python)) {
        loc.file = m[1];
        loc.line = std::stoi(m[2]);
        loc.is_error = true;
        return loc;
    }
    if (std::regex_search(line, m, included)) {
        loc.file = m[1];
        loc.line = std::stoi(m[2]);
        loc.column = m[3].matched ? std::stoi(m[3]) : 0;
        return loc;
    }
    if (std::regex_match(line, m, gcc)) {
        loc.file = m[1];
        // A "file name" with spaces is most likely ordinary text.
        if (loc.file.find(' ') != std::string::npos)
            return std::nullopt;
        try {
            loc.line = std::stoi(m[2]);
            loc.column = m[3].matched ? std::stoi(m[3]) : 0;
        } catch (...) {
            return std::nullopt;
        }
        rest = m[4];
    } else if (std::regex_match(line, m, paren)) {
        loc.file = m[1];
        if (loc.file.find(' ') != std::string::npos)
            return std::nullopt;
        loc.line = std::stoi(m[2]);
        loc.column = m[3].matched ? std::stoi(m[3]) : 0;
        rest = m[4];
    } else if (std::regex_search(line, m, perl)) {
        loc.file = m[1];
        loc.line = std::stoi(m[2]);
        loc.is_error = true;
        return loc;
    } else {
        return std::nullopt;
    }
    if (loc.line <= 0)
        return std::nullopt;
    auto starts = [&](const char *w) { return rest.find(w) != std::string::npos; };
    if (starts("warning"))
        loc.is_warning = true;
    else if (starts("error") || starts("Error"))
        loc.is_error = true;
    return loc;
}

}  // namespace glimmer
