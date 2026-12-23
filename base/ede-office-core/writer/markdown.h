// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Markdown to HTML for the preview of Writer (an HTML subset for Fl_Help_View).
//
// A link to a CSV file alone on its line is replaced by its content:
//   [Title](data.csv)         a table
//   [Title](data.csv "bar")   a bar chart   (needs gnuplot, else a table)
//   [Title](data.csv "line")  a line chart
// Only regular files (no links) of the folder of the document are read. Links are
// shown as underlined text and images only from that folder, so that the preview
// never follows a link nor loads anything from elsewhere. With an absolute
// document_dir the images get absolute paths, so the viewer needs no working folder.
#ifndef EDE_MARKDOWN_H
#define EDE_MARKDOWN_H

#include <string>

namespace ede {

struct MarkdownOptions {
  std::string document_dir;        // where the CSV files are
  std::string chart_dir;           // writable, private folder; empty: no charts
  std::string gnuplot = "gnuplot"; // program name, looked up in PATH
  int chart_width = 640, chart_height = 360; // in pixels, at least 200x120
};

std::string markdown_to_html(const std::string &markdown, const MarkdownOptions &options);

} // namespace ede

#endif
