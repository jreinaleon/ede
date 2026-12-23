// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "markdown.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

using namespace ede;

static int failures = 0;
static void check(const char *what, bool ok) {
  if (!ok) { std::printf("FAIL %s\n", what); failures++; }
}
static bool has(const std::string &s, const std::string &part) {
  return s.find(part) != std::string::npos;
}
static void put(const std::string &path, const std::string &text) {
  std::ofstream(path, std::ios::binary) << text;
}

int main() {
  char pattern[] = "/tmp/edemark-test-XXXXXX";
  if (!mkdtemp(pattern)) return 1;
  std::string dir = pattern, docs = dir + "/docs", charts = dir + "/charts";
  mkdir(docs.c_str(), 0700);
  mkdir(charts.c_str(), 0700);
  put(dir + "/secret.csv", "key\nSECRET\n");
  put(docs + "/sales.csv", "Month,Sales,Note\nJan,10,<a>\nFeb,=B2*2,b\n");
  put(docs + "/my data.csv", "a\n1\n");
  // hostile texts for the chart script
  put(docs + "/evil.csv", "x,`touch " + dir + "/pwned1`\n"
      "'; system('touch " + dir + "/pwned2'); ',1\n"
      "\"a\nsystem('touch " + dir + "/pwned3')\",2\n`touch " + dir + "/pwned4`,3\n");
  if (symlink((dir + "/secret.csv").c_str(), (docs + "/link.csv").c_str()) != 0) return 1;
  if (mkfifo((docs + "/fifo.csv").c_str(), 0600) != 0) return 1;

  MarkdownOptions o;
  o.document_dir = docs;
  o.chart_dir = charts;

  std::string h = markdown_to_html("# Title\n\nSome *text*.\n", o);
  check("plain markdown", has(h, "<h1>Title</h1>") && has(h, "<em>text</em>"));

  h = markdown_to_html("[Sales](sales.csv)\n", o);
  check("table", has(h, "<table") && has(h, "<th>Month</th>") && has(h, ">20</td>"));
  check("cells are escaped", has(h, "&lt;a&gt;") && !has(h, "<a>"));
  h = markdown_to_html("[A](my%20data.csv)\n[B](<my data.csv>)\n", o);
  check("two lines, two tables, spaces", h.find("<table") != h.rfind("<table"));
  h = markdown_to_html("See [Sales](sales.csv) here.\n", o);
  check("a link in a sentence stays text", has(h, "<u>Sales</u>") && !has(h, "<table"));
  h = markdown_to_html("[Sales](sales.csv \"other\")\n", o);
  check("another title stays a link", has(h, "<u>Sales</u>") && !has(h, "<table"));
  h = markdown_to_html("- [Sales](sales.csv)\n", o);
  check("in a list", has(h, "<li>") && has(h, "<table"));

  for (const char *bad : {"../secret.csv", "%2e%2e%2fsecret.csv", "/etc/x.csv",
                          "link.csv", "fifo.csv", "nothing.csv"}) {
    h = markdown_to_html(std::string("[x](") + bad + ")\n", o);
    check(bad, !has(h, "SECRET") && !has(h, "<table") && has(h, "<i>"));
  }

  put(docs + "/dot.png", "not really");
  h = markdown_to_html("![here](dot.png) ![away](../secret.png) ![text](sales.csv) "
                       "![web](http://example.org/a.png)\n", o);
  check("only images of the folder", has(h, "src=\"" + docs + "/dot.png\"") && h.find("<img") == h.rfind("<img") &&
        has(h, "[away]") && has(h, "[web]"));
  h = markdown_to_html("[![alt](x.txt)](http://example.org)\n", o);
  check("image inside a link", has(h, "<u>[alt]</u>") && !has(h, "href"));

  h = markdown_to_html("<script>x</script>\n\n[a](javascript:alert)\n", o);
  check("safe mode", !has(h, "<script>") && !has(h, "javascript:"));

  bool gnuplot = std::system("command -v gnuplot >/dev/null") == 0;
  for (const char *mode : {"bar", "line"}) {
    h = markdown_to_html(std::string("[S](sales.csv \"") + mode + "\")\n", o);
    check(mode, gnuplot ? has(h, "<img src=") : has(h, "<table"));
    h = markdown_to_html(std::string("[`touch ") + dir + "/pwned5`](evil.csv \"" + mode + "\")\n", o);
    check("hostile chart", gnuplot ? has(h, "<img src=") : has(h, "<table"));
  }
  for (int i = 1; i <= 5; i++)
    check("nothing was executed",
          access((dir + "/pwned" + std::to_string(i)).c_str(), F_OK) != 0);

  o.gnuplot = "no-such-program";
  h = markdown_to_html("[S](sales.csv \"bar\")\n", o);
  check("without gnuplot a table", has(h, "No chart") && has(h, "<table"));

  if (std::system(("rm -rf '" + dir + "'").c_str()) != 0) return 1;
  std::printf("%d failures%s\n", failures, gnuplot ? "" : " (gnuplot not installed)");
  return failures != 0;
}
