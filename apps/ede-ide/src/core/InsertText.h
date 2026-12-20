// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Text generators of the Insert menu.
#pragma once

#include <string>

namespace glimmer {

// "Mon Dec 07 16:49:00 CET 2026", like Glimmer.
std::string text_date_time();
// "2026-12-07  Name  <email>\n\n\t* "
std::string text_changelog_entry(const std::string &name, const std::string &email);

enum class License { GPL, LGPL };
enum class CommentStyle { Auto, C, Cpp, Hash };

// License notice in the given comment style. For Auto, line_comment and
// block markers of the document language decide ("/*" block comments win,
// then the line comment marker, then C style).
std::string text_license_notice(License lic, CommentStyle style,
                                const std::string &line_comment = {},
                                const std::string &block_start = {});

// "#rrggbb"
std::string text_color(unsigned char r, unsigned char g, unsigned char b);

// Real name of the user from the passwd entry, or the login name.
std::string user_real_name();
std::string user_login_name();

}  // namespace glimmer
