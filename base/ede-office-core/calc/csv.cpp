// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "csv.h"

#include <cmath>
#include <locale>
#include <sstream>

namespace ede {

Table csv_parse(const std::string &text) {
  Table table;
  std::vector<std::string> row;
  std::string field;
  bool quoted = false, any = false;
  size_t i = text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;
  for (; i < text.size(); i++) {
    char c = text[i];
    if (quoted) {
      if (c != '"') field += c;
      else if (i + 1 < text.size() && text[i + 1] == '"') { field += '"'; i++; }
      else quoted = false;
    } else if (c == '"' && field.empty()) {
      quoted = any = true;
    } else if (c == ',') {
      row.push_back(field);
      field.clear();
      any = true;
    } else if (c == '\n') {
      row.push_back(field);
      table.push_back(row);
      row.clear();
      field.clear();
      any = false;
    } else if (c == '\r' && i + 1 < text.size() && text[i + 1] == '\n') {
      continue;
    } else {
      field += c;
      any = true;
    }
  }
  if (any || !field.empty()) {
    row.push_back(field);
    table.push_back(row);
  }
  return table;
}

std::string csv_write(const Table &table) {
  std::string out;
  for (const auto &row : table) {
    for (size_t i = 0; i < row.size(); i++) {
      if (i) out += ',';
      const std::string &f = row[i];
      // a row with one empty field must not become an empty line
      bool quote = f.find_first_of(",\"\r\n") != std::string::npos || (row.size() == 1 && f.empty());
      if (!quote) { out += f; continue; }
      out += '"';
      for (char c : f) {
        if (c == '"') out += '"';
        out += c;
      }
      out += '"';
    }
    out += '\n';
  }
  return out;
}

bool parse_number(const std::string &text, double &value) {
  size_t a = text.find_first_not_of(" \t");
  if (a == std::string::npos) return false;
  size_t b = text.find_last_not_of(" \t");
  std::string s = text.substr(a, b - a + 1);
  if (s.find_first_not_of("0123456789+-.eE") != std::string::npos) return false;
  std::istringstream in(s);
  in.imbue(std::locale::classic());
  double v;
  if (!(in >> v) || in.peek() != std::char_traits<char>::eof() || !std::isfinite(v)) return false;
  value = v;
  return true;
}

std::string format_number(double value) {
  if (value == 0) value = 0; // no "-0"
  std::ostringstream out;
  out.imbue(std::locale::classic());
  out.precision(15);
  out << value;
  return out.str();
}

} // namespace ede
