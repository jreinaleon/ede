// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "format.h"
#include "markdown.h"

#include <cstdio>
#include <string>

using namespace writer;

static int failures = 0;

static void check(const char *what, const std::string &got, const std::string &want) {
  if (got == want) return;
  std::fprintf(stderr, "FAIL %s: got \"%s\", want \"%s\"\n", what, got.c_str(), want.c_str());
  failures++;
}

int main() {
  check("bold", toggle_emphasis("a b", "**"), "**a b**");
  check("bold off", toggle_emphasis("**a b**", "**"), "a b");
  check("italic", toggle_emphasis("a", "*"), "*a*");
  check("italic off", toggle_emphasis("*a*", "*"), "a");
  check("italic of bold", toggle_emphasis("**a**", "*"), "***a***");
  check("bold of italic", toggle_emphasis("*a*", "**"), "***a***");
  check("italic off both", toggle_emphasis("***a***", "*"), "**a**");
  check("empty", toggle_emphasis("", "**"), "****");
  check("only stars", toggle_emphasis("**", "*"), "****");

  check("heading", toggle_heading("Title", 2), "## Title");
  check("other level", toggle_heading("# Title", 3), "### Title");
  check("heading off", toggle_heading("## Title", 2), "Title");
  check("empty line", toggle_heading("", 1), "# ");
  check("several", toggle_heading("a\n\nb", 1), "# a\n\n# b");
  check("hash tag", toggle_heading("#tag", 1), "# #tag");

  check("list", toggle_list("a\nb"), "- a\n- b");
  check("list off", toggle_list("- a\n- b"), "a\nb");
  check("list mixed", toggle_list("- a\nb"), "- a\n- b");
  check("list start", toggle_list(""), "- ");

  check("numbered", toggle_numbered("a\nb"), "1. a\n2. b");
  check("numbered off", toggle_numbered("1. a\n12. b"), "a\nb");
  check("bullets to numbers", toggle_numbered("- a\n- b"), "1. a\n2. b");
  check("quote", toggle_quote("a\n\nb"), "> a\n>\n> b");
  check("quote off", toggle_quote("> a\n>\n> b"), "a\n\nb");
  check("code", toggle_code("a"), "`a`");
  check("code off", toggle_code("`a`"), "a");
  check("code block", toggle_code("a\nb\n"), "```\na\nb\n```\n");
  check("code block off", toggle_code("```\na\nb\n```"), "a\nb");
  check("web link", web_link("here", "http://a.org/(x y)"), "[here](http://a.org/%28x%20y%29)");
  check("bare link", web_link("", "http://a.org"), "[http://a.org](http://a.org)");

  check("link", file_link("sales.csv", "", false), "[sales](sales.csv)");
  check("chart", file_link("sales.csv", "bar", false), "[sales](sales.csv \"bar\")");
  check("picture", file_link("my photo.png", "", true), "![my photo](<my photo.png>)");

  check("first", as_paragraph("", "X", ""), "X\n");
  check("after text", as_paragraph("ab", "X", "cd"), "\n\nX\n\n");
  check("after line", as_paragraph("ab\n", "X", "\ncd"), "\nX\n");
  check("between blank lines", as_paragraph("a\n\n", "X", "\n\nb"), "X");

  // what is inserted is understood by the preview, whatever the name of the file
  ede::MarkdownOptions options;
  options.document_dir = "/nonexistent";
  for (const char *name : {"sales.csv", "my sales (1).csv", "100%.csv", "a[1].csv", "<b>.csv",
                           "a%20b.csv"}) {
    std::string html = ede::markdown_to_html(file_link(name, "", false), options);
    // a missing file is reported by name: the link was read as a table of that file
    if (html.find("<i>") == std::string::npos || html.find("<u>") != std::string::npos) {
      std::fprintf(stderr, "FAIL link to %s: %s\n", name, html.c_str());
      failures++;
    }
  }
  return failures ? 1 : 0;
}
