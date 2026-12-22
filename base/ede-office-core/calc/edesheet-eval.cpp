// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// edesheet-eval file.csv: prints the file with its formulas evaluated.
#include "Tr.h"
#include "sheet.h"

#include <clocale>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>

int main(int argc, char **argv) {
  std::setlocale(LC_ALL, ""); // language of the messages; numbers never depend on it
  if (argc == 2 && std::strcmp(argv[1], "--version") == 0) {
    std::puts("edesheet-eval " EDE_PROGRAM_VERSION);
    return 0;
  }
  bool help = argc == 2 && std::strcmp(argv[1], "--help") == 0;
  if (argc != 2 || help) {
    (help ? std::cout : std::cerr) << _("Usage: edesheet-eval FILE.csv\n"
                                        "Prints the file with its formulas evaluated") << '\n';
    return help ? 0 : 2;
  }
  std::ifstream in(argv[1], std::ios::binary);
  std::ostringstream text;
  if (in && in.peek() != std::ifstream::traits_type::eof()) text << in.rdbuf();
  if (!in.is_open() || in.bad() || text.bad()) {
    std::cerr << argv[1] << ": " << _("cannot read the file") << '\n';
    return 1;
  }
  std::cout << ede::csv_write(ede::sheet_evaluate(ede::csv_parse(text.str())));
  return std::cout.flush() ? 0 : 1;
}
