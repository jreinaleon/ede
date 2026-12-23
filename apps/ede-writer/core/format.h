// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// What the Format and Insert menus do to the Markdown text. No window.
#ifndef EDE_WRITER_FORMAT_H
#define EDE_WRITER_FORMAT_H

#include <string>

namespace writer {

// Puts mark ("**" or "*") around the text, or takes it away if it is there.
std::string toggle_emphasis(const std::string &text, const std::string &mark);
// Makes each line with text a heading of that level (1 to 6); a heading of that level
// already is made plain text again.
std::string toggle_heading(const std::string &lines, int level);
// A "- " list, or plain lines if all of them are list items.
std::string toggle_list(const std::string &lines);
// "[title](file)", with "!" before for a picture. mode is "bar", "line" or empty.
std::string file_link(const std::string &file, const std::string &mode, bool picture);
// The block with the line breaks it needs to be a paragraph between before and after,
// which are the text around the cursor (their ends are enough).
std::string as_paragraph(const std::string &before, const std::string &block,
                         const std::string &after);

} // namespace writer

#endif
