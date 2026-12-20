// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Conversion of Glimmer (GNU Emacs-style) regular expressions to the
// ECMAScript grammar used by std::regex.
//
// In the Glimmer syntax "\(", "\)", "\|", "\{" and "\}" are operators while
// "(", ")", "|", "{" and "}" are literal characters, the opposite of
// ECMAScript. "\<" and "\>" (word start and end) become "\b". Inside a
// bracket expression a backslash is a literal character.
#pragma once

#include <string>

namespace glimmer {

std::string glimmer_regex_to_ecma(const std::string &re);

}  // namespace glimmer
