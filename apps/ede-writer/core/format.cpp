// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "format.h"

#include <functional>
#include <vector>

namespace writer {
namespace {

std::vector<std::string> split(const std::string &text) {
  std::vector<std::string> out;
  size_t start = 0;
  for (size_t end; (end = text.find('\n', start)) != std::string::npos; start = end + 1)
    out.push_back(text.substr(start, end - start));
  out.push_back(text.substr(start));
  return out;
}

std::string each_line(const std::string &text,
                      const std::function<std::string(const std::string &)> &change) {
  std::vector<std::string> lines = split(text);
  std::string out;
  for (size_t i = 0; i < lines.size(); i++) {
    if (i) out += '\n';
    // an empty line stays empty, unless it is the only one (the cursor line)
    out += lines[i].empty() && lines.size() > 1 ? lines[i] : change(lines[i]);
  }
  return out;
}

// length of the "## " at the start, and its level
size_t heading_of(const std::string &line, int &level) {
  size_t n = line.find_first_not_of('#');
  if (n == std::string::npos) n = line.size();
  level = 0;
  if (n == 0 || n > 6 || (n < line.size() && line[n] != ' ')) return 0;
  level = (int)n;
  return n < line.size() ? n + 1 : n;
}

bool is_item(const std::string &line) { return line.rfind("- ", 0) == 0; }

} // namespace

std::string toggle_emphasis(const std::string &text, const std::string &mark) {
  // stars at both ends: two of them are bold, an odd one is italic
  size_t lead = text.find_first_not_of('*');
  if (lead != std::string::npos) {
    size_t trail = text.size() - 1 - text.find_last_not_of('*');
    size_t stars = lead < trail ? lead : trail;
    bool present = mark.size() == 2 ? stars >= 2 : stars % 2 == 1;
    if (present) return text.substr(mark.size(), text.size() - 2 * mark.size());
  }
  return mark + text + mark;
}

std::string toggle_heading(const std::string &lines, int level) {
  bool all = true;
  for (const std::string &line : split(lines)) {
    int now;
    heading_of(line, now);
    if (!line.empty() && now != level) all = false;
  }
  if (lines.empty()) all = false;
  return each_line(lines, [&](const std::string &line) {
    int now;
    std::string rest = line.substr(heading_of(line, now));
    return all ? rest : std::string(level, '#') + " " + rest;
  });
}

std::string toggle_list(const std::string &lines) {
  bool all = !lines.empty();
  for (const std::string &line : split(lines))
    if (!line.empty() && !is_item(line)) all = false;
  return each_line(lines, [&](const std::string &line) {
    if (all) return line.substr(2);
    return is_item(line) ? line : "- " + line;
  });
}

std::string toggle_numbered(const std::string &lines) {
  // length of "12. " at the start of a line
  auto number = [](const std::string &line) -> size_t {
    size_t n = line.find_first_not_of("0123456789");
    return n != std::string::npos && n > 0 && line.compare(n, 2, ". ") == 0 ? n + 2 : 0;
  };
  bool all = !lines.empty();
  for (const std::string &line : split(lines))
    if (!line.empty() && !number(line)) all = false;
  int next = 1;
  return each_line(lines, [&](const std::string &line) {
    std::string rest = line.substr(is_item(line) ? 2 : number(line));
    return all ? rest : std::to_string(next++) + ". " + rest;
  });
}

std::string toggle_quote(const std::string &lines) {
  bool all = !lines.empty();
  for (const std::string &line : split(lines))
    if (!line.empty() && line[0] != '>') all = false;
  // an empty line would end the quote, so it gets the mark too
  std::string out;
  std::vector<std::string> parts = split(lines);
  for (size_t i = 0; i < parts.size(); i++) {
    if (i) out += '\n';
    if (all) out += parts[i].substr(parts[i].empty() ? 0 : parts[i].rfind("> ", 0) == 0 ? 2 : 1);
    else out += parts[i].empty() && parts.size() > 1 ? ">" : "> " + parts[i];
  }
  return out;
}

std::string toggle_code(const std::string &text) {
  const bool newline = !text.empty() && text.back() == '\n';
  const std::string body = newline ? text.substr(0, text.size() - 1) : text;
  if (body.find('\n') != std::string::npos) {
    std::string out = body.rfind("```\n", 0) == 0 && body.size() >= 8 &&
                              body.compare(body.size() - 4, 4, "\n```") == 0
                          ? body.substr(4, body.size() - 8)
                          : "```\n" + body + "\n```";
    return newline ? out + "\n" : out;
  }
  if (body.size() >= 2 && body.front() == '`' && body.back() == '`')
    return body.substr(1, body.size() - 2) + (newline ? "\n" : "");
  return "`" + body + "`" + (newline ? "\n" : "");
}

std::string web_link(const std::string &text, const std::string &address) {
  std::string title;
  for (char c : text.empty() ? address : text) {
    if (c == '[' || c == ']' || c == '\\') title += '\\';
    title += c == '\n' ? ' ' : c;
  }
  std::string to;
  for (char c : address) {
    if (c == ' ') to += "%20";
    else if (c == '(') to += "%28";
    else if (c == ')') to += "%29";
    else if (c != '\n') to += c;
  }
  return "[" + title + "](" + to + ")";
}

std::string file_link(const std::string &file, const std::string &mode, bool picture) {
  std::string title;
  for (char c : file.substr(0, file.rfind('.'))) {
    if (c == '[' || c == ']' || c == '\\') title += '\\';
    title += c;
  }
  // the address is percent-decoded when read
  std::string address;
  for (char c : file) {
    if (c == '%') address += "%25";
    else if (c == '<') address += "%3C";
    else if (c == '>') address += "%3E";
    else if (c == '\\') address += "%5C";
    else address += c;
  }
  if (address.find_first_of(" ()") != std::string::npos) address = "<" + address + ">";
  std::string out = (picture ? "![" : "[") + title + "](" + address;
  if (!mode.empty()) out += " \"" + mode + "\"";
  return out + ")";
}

std::string as_paragraph(const std::string &before, const std::string &block,
                         const std::string &after) {
  std::string out;
  if (!before.empty()) {
    if (before.back() != '\n') out += "\n\n";
    else if (before.size() > 1 && before[before.size() - 2] != '\n') out += "\n";
  }
  out += block;
  if (after.empty()) out += "\n";
  else if (after[0] != '\n') out += "\n\n";
  else if (after.size() > 1 && after[1] != '\n') out += "\n";
  return out;
}

} // namespace writer
