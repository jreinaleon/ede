// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "sheet.h"

#include <cstdio>
#include <locale>
#include <stdexcept>
#include <string>

using namespace ede;

static int failures = 0;

static void check(const std::string &what, const std::string &got, const std::string &want) {
  if (got == want) return;
  std::printf("FAIL %s: got \"%s\", want \"%s\"\n", what.c_str(), got.c_str(), want.c_str());
  failures++;
}

// the value of a formula placed in D1, next to the data 10, 4, text
static std::string value(const std::string &formula) {
  Table t = {{"10", "4", "abc", formula}, {"", "2.5", "=A1*B1", "=C2+1"}};
  return sheet_evaluate(t)[0][3];
}

int main() {
  // CSV
  Table t = csv_parse("\xEF\xBB\xBF" "a,\"b,c\",\"d \"\"e\"\"\"\r\n\"two\nlines\",,\n");
  check("rows", std::to_string(t.size()), "2");
  check("comma in quotes", t[0][1], "b,c");
  check("quotes", t[0][2], "d \"e\"");
  check("line break", t[1][0], "two\nlines");
  check("empty fields", std::to_string(t[1].size()), "3");
  check("round trip", csv_write(csv_parse(csv_write(t))), csv_write(t));
  check("no final newline", csv_parse("a,b").at(0).at(1), "b");
  check("one empty field", std::to_string(csv_parse(csv_write({{""}})).size()), "1");
  check("empty text", std::to_string(csv_parse("").size()), "0");

  // numbers
  double n;
  for (const char *good : {"1", "-1.5", " 2e3 ", ".5"})
    check(std::string("number ") + good, parse_number(good, n) ? "yes" : "no", "yes");
  for (const char *bad : {"", "1,5", "0x10", "nan", "inf", "1.2.3", "3 4", "1e999", "-"})
    check(std::string("not a number ") + bad, parse_number(bad, n) ? "yes" : "no", "no");

  // formulas
  check("precedence", value("=2+3*4-1"), "13");
  check("parentheses", value("=(2+3)*4"), "20");
  check("unary", value("=-(-3)+ -2"), "1");
  check("references", value("=A1/B1"), "2.5");
  check("lower case", value("=a1+b1"), "14");
  check("sum of a range", value("=SUM(A1:B2)"), "16.5");
  check("reversed range", value("=SUM(B2:A1)"), "16.5");
  check("text is skipped", value("=SUMA(A1:C1;1)"), "15");
  check("average", value("=AVG(A1,B1)"), "7");
  check("media", value("=MEDIA(A1:B1)"), "7");
  check("nested", value("=SUM(A1,SUM(1,2)*2)"), "16");
  check("formula referencing a formula", value("=D2"), "41");
  check("empty is zero", value("=A2+1"), "1");
  check("outside the sheet", value("=Z99"), "0");
  check("text reference", value("=C1"), "abc");
  check("text in arithmetic", value("=C1+1"), ERR_VALUE);
  check("range outside a function", value("=A1:B1"), ERR_SYNTAX);
  check("division by zero", value("=1/A2"), ERR_DIV);
  check("average of nothing", value("=AVG(C1)"), ERR_DIV);
  check("self", value("=D1"), ERR_CYCLE);
  check("self in a range", value("=SUM(A1:D1)"), ERR_CYCLE);
  check("unknown function", value("=MAX(A1)"), ERR_NAME);
  check("overflow", value("=1e308*10"), ERR_NUM);
  for (const char *bad : {"=", "=1+", "=(1", "=1)", "=SUM()", "=SUM(A1", "=1,5", "=$1", "=$SUM(A1)", "=2^3"})
    check(std::string("syntax ") + bad, value(bad), ERR_SYNTAX);
  check("deep parentheses", value("=" + std::string(500, '(') + "1" + std::string(500, ')')), ERR_SYNTAX);
  check("deep minus", value("=" + std::string(4000, '-') + "1"), ERR_SYNTAX);
  check("too long", value("=1" + std::string(5000, ' ')), ERR_SYNTAX);

  Table loop = sheet_evaluate({{"=B1", "=C1", "=A1+1", "=A1", "7"}});
  for (int i = 0; i < 4; i++) check("cycle " + std::to_string(i), loop[0][i], ERR_CYCLE);
  check("outside the cycle", loop[0][4], "7");

  // a text value goes through a chain of references
  check("text chain", sheet_evaluate({{"hi", "=A1", "=B1"}})[0][2], "hi");

  // a long running total, bottom up so that the whole chain is pending at once
  const int rows = 100000;
  Table total(rows);
  for (int r = 0; r < rows; r++)
    total[r] = {r + 1 < rows ? "=A" + std::to_string(r + 2) + "+1" : "1"};
  check("long chain", sheet_evaluate(total)[0][0], std::to_string(rows));

  // '$' and rewritten formulas
  check("fixed refs", value("=$A$1+$B1+A$1"), "24");
  check("fixed range", value("=SUM($A$1:B$2)"), "16.5");
  check("lost ref", value("=#REF!+1"), ERR_REF);
  check("lost in sum", value("=SUM(A1,#REF!)"), ERR_REF);
  check("column names", column_name(0) + column_name(25) + column_name(26) + column_name(701), "AZAAZZ");
  check("shift", formula_shift("=A1+$B2+C$3+$D$4", 2, 1), "=B3+$B4+D$3+$D$4");
  check("shift range", formula_shift("=SUM( a1 : B2 )*2", 1, 0), "=SUM( A2:B3 )*2");
  check("shift off", formula_shift("=A1+B2", -1, 0), "=#REF!+B1");
  check("shift range off", formula_shift("=SUM(A1:B2)", 0, -1), "=SUM(#REF!)");
  check("not a ref", formula_shift("=1e5+.5E3+SUM(A1)", 1, 0), "=1e5+.5E3+SUM(A2)");
  check("not a formula", formula_shift("A1", 1, 1), "A1");
  check("insert rows", formula_adjust("=A1+A2+$A$3", true, 1, 2), "=A1+A4+$A$5");
  check("insert cols", formula_adjust("=SUM(A1:C1)", false, 1, 1), "=SUM(A1:D1)");
  check("delete row", formula_adjust("=A1+A2+A3", true, 1, -1), "=A1+#REF!+A2");
  check("delete inside range", formula_adjust("=SUM(A1:A5)", true, 1, -2), "=SUM(A1:A3)");
  check("delete end of range", formula_adjust("=SUM(A1:A5)", true, 3, -4), "=SUM(A1:A3)");
  check("delete start of range", formula_adjust("=SUM(A3:A5)", true, 0, -3), "=SUM(A1:A2)");
  check("delete reversed range", formula_adjust("=SUM(A5:A1)", true, 0, -1), "=SUM(A4:A1)");
  check("delete whole range", formula_adjust("=SUM(B1:C1)", false, 1, -2), "=SUM(#REF!)");

  // the decimal point does not depend on the locale
  try {
    std::locale::global(std::locale("es_ES.UTF-8"));
    check("locale", value("=B2*2"), "5");
  } catch (const std::runtime_error &) {
    std::printf("note: locale es_ES.UTF-8 not installed, not checked\n");
  }

  std::printf("%d failures\n", failures);
  return failures != 0;
}
