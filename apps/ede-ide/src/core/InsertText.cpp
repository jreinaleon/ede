// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "InsertText.h"

#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <pwd.h>
#include <unistd.h>

namespace glimmer {

namespace {

std::string format_now(const char *fmt) {
    std::time_t t = std::time(nullptr);
    std::tm tm {};
    localtime_r(&t, &tm);
    char buf[128];
    size_t n = std::strftime(buf, sizeof buf, fmt, &tm);
    return std::string(buf, n);
}

const char *const kGpl[] = {
    "This program is free software; you can redistribute it and/or modify",
    "it under the terms of the GNU General Public License as published by",
    "the Free Software Foundation; either version 2 of the License, or",
    "(at your option) any later version.",
    "",
    "This program is distributed in the hope that it will be useful,",
    "but WITHOUT ANY WARRANTY; without even the implied warranty of",
    "MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the",
    "GNU General Public License for more details.",
    "",
    "You should have received a copy of the GNU General Public License",
    "along with this program; if not, see <https://www.gnu.org/licenses/>.",
    nullptr,
};

const char *const kLgpl[] = {
    "This library is free software; you can redistribute it and/or",
    "modify it under the terms of the GNU Lesser General Public",
    "License as published by the Free Software Foundation; either",
    "version 2.1 of the License, or (at your option) any later version.",
    "",
    "This library is distributed in the hope that it will be useful,",
    "but WITHOUT ANY WARRANTY; without even the implied warranty of",
    "MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU",
    "Lesser General Public License for more details.",
    "",
    "You should have received a copy of the GNU Lesser General Public",
    "License along with this library; if not, see",
    "<https://www.gnu.org/licenses/>.",
    nullptr,
};

}  // namespace

std::string text_date_time() { return format_now("%a %b %d %X %Z %Y"); }

std::string text_changelog_entry(const std::string &name, const std::string &email) {
    std::string who = name.empty() ? user_real_name() : name;
    std::string out = format_now("%Y-%m-%d") + "  " + who;
    if (!email.empty())
        out += "  <" + email + ">";
    out += "\n\n\t* ";
    return out;
}

std::string text_license_notice(License lic, CommentStyle style,
                                const std::string &line_comment,
                                const std::string &block_start) {
    if (style == CommentStyle::Auto) {
        if (block_start == "/*")
            style = CommentStyle::C;
        else if (line_comment == "//")
            style = CommentStyle::Cpp;
        else if (line_comment == "#")
            style = CommentStyle::Hash;
        else
            style = CommentStyle::C;
    }
    const char *const *lines = lic == License::LGPL ? kLgpl : kGpl;
    const char *prefix = style == CommentStyle::Cpp    ? "//"
                         : style == CommentStyle::Hash ? "#"
                                                       : " *";
    std::string out;
    if (style == CommentStyle::C)
        out += "/*\n";
    for (int i = 0; lines[i]; i++) {
        out += prefix;
        if (*lines[i]) {
            out += ' ';
            out += lines[i];
        }
        out += '\n';
    }
    if (style == CommentStyle::C)
        out += " */\n";
    return out;
}

std::string text_color(unsigned char r, unsigned char g, unsigned char b) {
    char buf[8];
    std::snprintf(buf, sizeof buf, "#%02x%02x%02x", r, g, b);
    return buf;
}

std::string user_login_name() {
    if (const passwd *pw = getpwuid(getuid()))
        if (pw->pw_name && *pw->pw_name)
            return pw->pw_name;
    if (const char *u = std::getenv("USER"))
        return u;
    return "user";
}

std::string user_real_name() {
    if (const passwd *pw = getpwuid(getuid())) {
        if (pw->pw_gecos && *pw->pw_gecos) {
            std::string g = pw->pw_gecos;
            size_t comma = g.find(',');
            if (comma != std::string::npos)
                g.resize(comma);
            if (!g.empty())
                return g;
        }
    }
    return user_login_name();
}

}  // namespace glimmer
