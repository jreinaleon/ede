// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "model.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <unistd.h>

using namespace sheetapp;
namespace fs = std::filesystem;

static int failures = 0;

static void check(const std::string &what, const std::string &got, const std::string &want) {
  if (got == want) return;
  std::printf("FAIL %s: got \"%s\", want \"%s\"\n", what.c_str(), got.c_str(), want.c_str());
  failures++;
}
static void check(const std::string &what, bool ok) { check(what, ok ? "true" : "false", "true"); }

static std::string dump(const Model &m, bool values = false) {
  if (!m.used_rows()) return "";
  return ede::csv_write(m.block({0, 0, m.used_rows() - 1, m.used_cols() - 1}, values));
}

static void put_file(const fs::path &p, const std::string &bytes) { std::ofstream(p, std::ios::binary) << bytes; }
static std::string get_file(const fs::path &p) {
  std::ostringstream s;
  s << std::ifstream(p, std::ios::binary).rdbuf();
  return s.str();
}

int main() {
  Model m;
  check("new is clean", !m.modified() && !m.can_undo() && m.used_rows() == 0);
  m.set(0, 0, "2");
  m.set(1, 0, "3");
  m.set(2, 0, "=A1*A2");
  check("value", m.value(2, 0), "6");
  check("typed", m.text(2, 0), "=A1*A2");
  check("modified", m.modified());
  check("same text is no step", m.set(0, 0, "2"));
  m.undo();
  check("undo", m.text(2, 0), "");
  check("redo", m.redo() && m.value(2, 0) == "6");
  check("no more redo", !m.redo());

  m.fill_right({0, 0, 2, 1});
  check("fill right", dump(m), "2,2\n3,3\n=A1*A2,=B1*B2\n");
  m.fill_down({2, 0, 3, 0});
  check("fill down", m.text(3, 0), "=A2*A3");

  m.undo();
  m.insert(true, 1, 1);
  check("insert row", dump(m), "2,2\n,\n3,3\n=A1*A3,=B1*B3\n");
  m.insert(false, 1, 1);
  check("insert column", dump(m), "2,,2\n,,\n3,,3\n=A1*A3,,=C1*C3\n");
  m.remove(false, 0, 2);
  check("delete columns", dump(m), "2\n\"\"\n3\n=A1*A3\n");
  m.remove(true, 0, 1);
  check("delete row", m.text(2, 0), "=#REF!*A2");
  check("its value", m.value(2, 0), "#REF!");
  m.undo();
  m.undo();
  m.undo();
  m.undo();
  check("all back", dump(m), "2,2\n3,3\n=A1*A2,=B1*B2\n");

  m.paste({4, 0, 4, 3}, {{"=A1", "x"}});
  check("paste repeats", dump(m).find("=A1,x,=A1,x") != std::string::npos);
  m.undo();
  m.paste({3, 2, 3, 2}, m.block({2, 0, 2, 0}, false), 1, 2, true);
  check("paste shifts", m.text(3, 2), "=C2*C3");
  m.clear({0, 0, 100000, 700});
  check("clear", m.used_rows() == 0);

  check("too far", !m.set(MAX_ROWS, 0, "x") && !m.set(0, MAX_COLS, "x"));
  m.set(MAX_ROWS - 1, 0, "x");
  check("too many cells", !m.set(0, 10, "y") && m.text(0, 10).empty());
  check("insert past the end", !m.insert(true, 0, 1) && m.used_rows() == MAX_ROWS);

  check("tsv", tsv_write({{"a", "b\tc"}, {"", "d"}}), "a\tb c\n\td");
  check("tsv back", ede::csv_write(tsv_parse("a\tb\r\n\td\n")), "a,b\n,d\n");

  char name[] = "/tmp/ede-sheet-XXXXXX";
  const fs::path dir = mkdtemp(name);
  std::string why;
  // Windows-1252 and CRLF are written back as they came
  const std::string latin = "a\xf1o,2\r\n=B1*2,,,\r\n";
  put_file(dir / "l.csv", latin);
  m.new_sheet();
  check("load", m.load(dir / "l.csv", why) == Error::None);
  check("decoded", m.text(0, 0), "a\xc3\xb1o");
  check("evaluated", m.value(1, 0), "4");
  check("loaded is clean", !m.modified() && !m.can_undo());
  check("save", m.save(dir / "l.csv", why) == Error::None);
  check("same bytes", get_file(dir / "l.csv"), "a\xf1o,2\r\n=B1*2,\r\n");
  m.set(0, 1, "\xe2\x86\x92"); // an arrow is not in Windows-1252
  check("save arrow", m.save(dir / "l.csv", why) == Error::None && m.lost() == 0);
  check("turned to UTF-8", get_file(dir / "l.csv"), "a\xc3\xb1o,\xe2\x86\x92\r\n=B1*2,\r\n");
  check("saved is clean", !m.modified());
  m.undo();
  check("undo after save", m.modified());
  m.redo();
  check("redo to saved", !m.modified());

  put_file(dir / "b.csv", std::string("a\0b", 3));
  check("binary", m.load(dir / "b.csv", why) == Error::Binary);
  check("folder", m.load(dir, why) == Error::NotAFile);
  check("missing", m.load(dir / "no.csv", why) == Error::Read);
  check("kept after failures", m.text(0, 1), "\xe2\x86\x92");
  check("unwritable", m.save(dir / "no" / "x.csv", why) == Error::Write && !why.empty());
  fs::remove_all(dir);

  std::printf("%d failures\n", failures);
  return failures != 0;
}
