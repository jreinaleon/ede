// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "export.h"
#include "markdown.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace fs = std::filesystem;

static int failures = 0;

static void check(const char *what, bool ok) {
  if (ok) return;
  std::fprintf(stderr, "FAIL %s\n", what);
  failures++;
}

static std::string slurp(const std::string &path) {
  std::ifstream in(path, std::ios::binary);
  std::ostringstream s;
  s << in.rdbuf();
  return s.str();
}

int main() {
  char pattern[] = "/tmp/ede-writer-test-XXXXXX";
  if (!mkdtemp(pattern)) return 1;
  const std::string dir = pattern;
  // a red GIF of one pixel
  const unsigned char gif[] = {'G', 'I', 'F', '8', '9', 'a', 1, 0, 1, 0, 0x80, 0, 0, 255, 0, 0,
                               0, 0, 0, 0x2c, 0, 0, 0, 0, 1, 0, 1, 0, 0, 2, 2, 0x44, 1, 0, 0x3b};
  std::ofstream(dir + "/my dot.gif", std::ios::binary)
      .write(reinterpret_cast<const char *>(gif), sizeof gif);
  std::ofstream(dir + "/data.csv") << "a,b\nx,1\ny,2\n";

  ede::MarkdownOptions options;
  options.document_dir = dir;
  const std::string markdown =
      "# Title & <more>\n\nSome **bold *both*** text with `code` and [a link](http://a.org).\n\n"
      "- one\n  1. inner\n- two\n\n> quote\n\n```\npre  <x>\n```\n\n---\n\n"
      "![dot](<my dot.gif>)\n\n![gone](none.png)\n\n[Data](data.csv)\n";
  const std::string html = ede::markdown_to_html(markdown, options);

  int pages = 0;
  std::string error;
  writer::Paper paper;
  const std::string pdf = dir + "/out.pdf";
  check("pdf", writer::write_pdf(html, dir, pdf, "t", paper, pages, error));
  check("one page", pages == 1);
  check("is a pdf", slurp(pdf).rfind("%PDF", 0) == 0);

  // a long document goes on on more pages, also inside one paragraph and one table
  std::string long_text, rows = "n,m\n";
  for (int i = 0; i < 2000; i++) long_text += "word" + std::to_string(i) + "\n";
  for (int i = 0; i < 200; i++) rows += std::to_string(i) + ",x\n";
  std::ofstream(dir + "/long.csv") << rows;
  check("long pdf",
        writer::write_pdf(ede::markdown_to_html(long_text + "\n[T](long.csv)\n", options), dir,
                          pdf, "t", paper, pages, error));
  check("several pages", pages > 3);

  check("empty document", writer::write_pdf("", dir, pdf, "t", paper, pages, error) && pages == 1);
  check("broken html", writer::write_pdf("<p><em>a<table><td>b</p></li></ul><img", dir, pdf, "t",
                                         paper, pages, error));
  check("no such folder",
        !writer::write_pdf(html, dir, dir + "/none/out.pdf", "t", paper, pages, error) &&
            !error.empty());

  const std::string page = writer::standalone_html(html, dir, "A <title>");
  check("html title", page.find("<title>A &lt;title&gt;</title>") != std::string::npos);
  check("picture inside", page.find("src=\"data:image/gif;base64,R0lGODlh") != std::string::npos);
  check("no path of this computer", page.find(dir) == std::string::npos);

  fs::remove_all(dir);
  return failures ? 1 : 0;
}
