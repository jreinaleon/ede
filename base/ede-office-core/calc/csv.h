// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// CSV as used by EDE: comma separated, decimal point, double quotes.
#ifndef EDE_CSV_H
#define EDE_CSV_H

#include <string>
#include <vector>

namespace ede {

typedef std::vector<std::vector<std::string>> Table;

// Accepts LF and CRLF, quoted fields with commas, line breaks and "" quotes, and
// skips a UTF-8 BOM. Never fails: an unterminated quote ends at the end of text.
Table csv_parse(const std::string &text);
std::string csv_write(const Table &table);

// True if the whole string is a finite decimal number ("-1.5", "2e3"); spaces
// around it are allowed. No thousands separators, no hexadecimal, no locale.
bool parse_number(const std::string &text, double &value);
std::string format_number(double value);

} // namespace ede

#endif
