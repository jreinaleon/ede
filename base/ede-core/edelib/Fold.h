// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: LGPL-2.0-or-later

/*
 * Text folded for searching: lower case and without accents, for ASCII and the letters of
 * Latin-1 (UTF-8 in and out; anything else is left as it is). Header-only.
 */

#ifndef __EDELIB_FOLD_H__
#define __EDELIB_FOLD_H__

#include <cstddef>
#include <string>

namespace edelib {

inline std::string fold(const std::string &text) {
  // the letters of U+00C0..U+00FF without their accents; a space keeps the character
  static const char latin[] = "aaaaaa ceeeeiiii nooooo ouuuuy  aaaaaa ceeeeiiii nooooo ouuuuy y";
  std::string out;
  out.reserve(text.size());
  for (std::size_t i = 0; i < text.size(); i++) {
    const unsigned char c = static_cast<unsigned char>(text[i]);
    if (c == 0xC3 && i + 1 < text.size()) {
      const int n = static_cast<unsigned char>(text[i + 1]) - 0x80;
      if (n >= 0 && n < 64 && latin[n] != ' ') {
        out += latin[n];
        i++;
        continue;
      }
    }
    out += (c >= 'A' && c <= 'Z') ? static_cast<char>(c + 32) : static_cast<char>(c);
  }
  return out;
}

}

#endif
