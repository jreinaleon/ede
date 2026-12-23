// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// The HTML of the preview (ede::markdown_to_html) as files of their own: PDF pages, and one
// HTML file with its pictures inside. No window.
#ifndef EDE_WRITER_EXPORT_H
#define EDE_WRITER_EXPORT_H

#include <string>

namespace writer {

struct Paper {
  double width = 595.3, height = 841.9;  // points: A4
};
// The paper of the locale (LC_PAPER), A4 if it says nothing sensible.
Paper locale_paper();

// Pictures are read from the src of each img: an absolute path, or a name in dir.
// pages receives the number of pages. False and error if the file cannot be written.
bool write_pdf(const std::string &html, const std::string &dir, const std::string &path,
               const std::string &title, const Paper &paper, int &pages, std::string &error);

// A whole HTML document, with the pictures as data: URIs.
std::string standalone_html(const std::string &html, const std::string &dir,
                            const std::string &title);

} // namespace writer

#endif
