// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "markdown.h"
#include "Tr.h"
#include "sheet.h"

#include <memory>
#include <cmark.h>

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <spawn.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <vector>

extern char **environ;

namespace ede {
namespace {

const off_t MAX_CSV_BYTES = 1024 * 1024;
const size_t MAX_TABLE_ROWS = 1000, MAX_TABLE_COLS = 50;
const size_t MAX_CHART_ROWS = 100, MAX_SERIES = 8, MAX_CHARTS = 16;
const int GNUPLOT_SECONDS = 10;

std::string escape(const std::string &s) {
  std::string out;
  for (char c : s) {
    if (c == '&') out += "&amp;";
    else if (c == '<') out += "&lt;";
    else if (c == '>') out += "&gt;";
    else if (c == '"') out += "&quot;";
    else out += c;
  }
  return out;
}

int hex(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

std::string url_decode(const std::string &s) {
  std::string out;
  for (size_t i = 0; i < s.size(); i++) {
    if (s[i] == '%' && i + 2 < s.size() && hex(s[i + 1]) >= 0 && hex(s[i + 2]) >= 0) {
      out += (char)(hex(s[i + 1]) * 16 + hex(s[i + 2]));
      i += 2;
    } else {
      out += s[i];
    }
  }
  return out;
}

bool is_csv(const std::string &url) {
  if (url.size() < 5) return false;
  const char *end = url.c_str() + url.size() - 4;
  return strcasecmp(end, ".csv") == 0;
}

// a plain file name: no folders, no URL, no hidden file, no control characters
bool is_plain_name(const std::string &name) {
  if (name.empty() || name[0] == '.') return false;
  for (unsigned char c : name)
    if (c < 32 || c == 127 || c == '/' || c == '\\' || c == ':') return false;
  return true;
}

bool read_csv(const std::string &dir, const std::string &name, std::string &text,
              const char *&why) {
  if (!is_plain_name(name)) { why = _("only files in the folder of the document"); return false; }
  std::string path = (dir.empty() ? "." : dir) + "/" + name;
  int fd = open(path.c_str(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
  if (fd < 0) {
    why = errno == ELOOP ? _("symbolic links are not followed") : _("cannot open the file");
    return false;
  }
  struct stat st;
  if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) why = _("not a regular file");
  else if (st.st_size > MAX_CSV_BYTES) why = _("the file is too large");
  else {
    char buf[8192];
    ssize_t n;
    while ((n = read(fd, buf, sizeof buf)) > 0 && text.size() <= (size_t)MAX_CSV_BYTES)
      text.append(buf, n);
    close(fd);
    if (n < 0) { why = _("cannot read the file"); return false; }
    return true;
  }
  close(fd);
  return false;
}

std::string table_html(const std::string &title, const Table &t) {
  size_t cols = 0;
  for (const auto &row : t) cols = std::max(cols, row.size());
  cols = std::min(cols, MAX_TABLE_COLS);
  std::string out = "<p><b>" + escape(title) + "</b></p>\n<table border=\"1\">\n";
  for (size_t r = 0; r < t.size() && r < MAX_TABLE_ROWS; r++) {
    out += "<tr>";
    for (size_t c = 0; c < cols; c++) {
      std::string cell = c < t[r].size() ? t[r][c] : "";
      double n;
      if (r == 0) out += "<th>" + escape(cell) + "</th>";
      else if (parse_number(cell, n)) out += "<td align=\"right\">" + escape(cell) + "</td>";
      else out += "<td>" + escape(cell) + "</td>";
    }
    out += "</tr>\n";
  }
  out += "</table>\n";
  if (t.size() > MAX_TABLE_ROWS) out += "<p><i>" + escape(_("(table cut)")) + "</i></p>\n";
  return out;
}

// Text for a single quoted gnuplot string: one line, no backquotes (command
// substitution) or backslashes, at most 40 characters.
std::string quote(const std::string &s) {
  std::string out = "'";
  size_t chars = 0;
  for (unsigned char c : s) {
    if ((c & 0xC0) != 0x80 && ++chars > 40) break;
    if (c < 32 || c == 127) out += ' ';
    else if (c == '\'') out += "''";
    else if (c != '`' && c != '\\') out += (char)c;
  }
  return out + "'";
}

// columns that hold numbers (empty cells allowed); the first column is the label
std::vector<size_t> series_of(const Table &t) {
  std::vector<size_t> out;
  if (t.size() < 2) return out;
  for (size_t c = 1; c < t[0].size() && out.size() < MAX_SERIES; c++) {
    bool numbers = false, other = false;
    for (size_t r = 1; r < t.size(); r++) {
      double n;
      if (c >= t[r].size() || t[r][c].empty()) continue;
      if (parse_number(t[r][c], n)) numbers = true;
      else other = true;
    }
    if (numbers && !other) out.push_back(c);
  }
  return out;
}

// no shell: gnuplot gets a script file written here
bool run_gnuplot(const std::string &program, const std::string &script) {
  const char *argv[] = {program.c_str(), "-d", script.c_str(), nullptr};
  posix_spawn_file_actions_t actions;
  posix_spawn_file_actions_init(&actions);
  posix_spawn_file_actions_addopen(&actions, 0, "/dev/null", O_RDONLY, 0);
  posix_spawn_file_actions_addopen(&actions, 1, "/dev/null", O_WRONLY, 0);
  posix_spawn_file_actions_addopen(&actions, 2, "/dev/null", O_WRONLY, 0);
  pid_t pid;
  int err = posix_spawnp(&pid, program.c_str(), &actions, nullptr,
                         const_cast<char *const *>(argv), environ);
  posix_spawn_file_actions_destroy(&actions);
  if (err) return false;
  for (int i = 0; i < GNUPLOT_SECONDS * 100; i++) {
    int status;
    pid_t done = waitpid(pid, &status, WNOHANG);
    if (done == pid) return WIFEXITED(status) && WEXITSTATUS(status) == 0;
    if (done < 0 && errno != EINTR) return false;
    struct timespec ts = {0, 10 * 1000 * 1000};
    nanosleep(&ts, nullptr);
  }
  kill(pid, SIGKILL);
  waitpid(pid, nullptr, 0);
  return false;
}

bool chart_png(const std::string &title, const Table &t, bool bars,
               const MarkdownOptions &o, size_t number, std::string &png) {
  std::vector<size_t> series = series_of(t);
  if (series.empty() || t.size() - 1 > MAX_CHART_ROWS || o.chart_dir.empty()) return false;
  std::string base = o.chart_dir + "/chart-" + std::to_string(number);
  png = base + ".png";
  std::string script = base + ".gp";

  int width = std::max(o.chart_width, 200), height = std::max(o.chart_height, 120);
  std::string s = "set encoding utf8\nset terminal pngcairo size " + std::to_string(width) + "," +
                  std::to_string(height) + " noenhanced\n";
  s += "set output '"; // not quote(): the path must not be cut
  for (char c : png) { if (c == '\'') s += "''"; else s += c; }
  s += "'\n";
  s += "set key outside top center horizontal\n"; // never over the data
  s += "set title " + quote(title) + "\nset datafile missing '?'\n$d << EOD\n";
  std::string tics;
  for (size_t r = 1; r < t.size(); r++) {
    s += std::to_string(r - 1);
    for (size_t c : series) {
      double n;
      s += ' ';
      s += (c < t[r].size() && parse_number(t[r][c], n)) ? format_number(n) : "?";
    }
    s += '\n';
    if (r > 1) tics += ", ";
    tics += quote(t[r][0]) + " " + std::to_string(r - 1);
  }
  s += "EOD\nset xtics (" + tics + ")";
  if (t.size() > 9) s += " rotate by -45";
  s += "\n";
  if (bars) s += "set style data histograms\nset style fill solid 0.8 border -1\n"
                 "set yrange [*<0:0<*]\n";
  else s += "set xrange [-0.5:" + std::to_string(t.size() - 2) + ".5]\n";
  s += "plot ";
  for (size_t i = 0; i < series.size(); i++) {
    if (i) s += ", ";
    s += "$d using ";
    s += bars ? "" : "1:";
    s += std::to_string(i + 2);
    if (!bars) s += " with linespoints";
    s += " title " + quote(t[0][series[i]]);
  }
  s += '\n';

  unlink(png.c_str());
  unlink(script.c_str());
  int fd = open(script.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
  if (fd < 0) return false;
  bool written = write(fd, s.data(), s.size()) == (ssize_t)s.size();
  close(fd);
  struct stat st;
  bool ok = written && run_gnuplot(o.gnuplot, script) && stat(png.c_str(), &st) == 0 &&
            st.st_size > 0;
  unlink(script.c_str());
  return ok;
}

struct CsvLink {
  std::string title, file, mode;
};

std::string text_of(cmark_node *node) {
  std::string out;
  for (cmark_node *c = cmark_node_first_child(node); c; c = cmark_node_next(c)) {
    cmark_node_type type = cmark_node_get_type(c);
    if (type == CMARK_NODE_TEXT || type == CMARK_NODE_CODE) out += cmark_node_get_literal(c);
    else out += text_of(c);
  }
  return out;
}

// true if every line of the paragraph is a link to a CSV file
bool csv_links(cmark_node *paragraph, std::vector<CsvLink> &links) {
  bool want_link = true;
  for (cmark_node *c = cmark_node_first_child(paragraph); c; c = cmark_node_next(c)) {
    cmark_node_type type = cmark_node_get_type(c);
    if (!want_link) {
      if (type != CMARK_NODE_SOFTBREAK && type != CMARK_NODE_LINEBREAK) return false;
    } else {
      if (type != CMARK_NODE_LINK) return false;
      CsvLink link = {text_of(c), url_decode(cmark_node_get_url(c)), cmark_node_get_title(c)};
      if (!is_csv(link.file) || link.file.find("://") != std::string::npos) return false;
      if (!link.mode.empty() && link.mode != "bar" && link.mode != "line") return false;
      links.push_back(link);
    }
    want_link = !want_link;
  }
  return !want_link;
}

bool is_image_in_folder(const std::string &dir, const std::string &name) {
  size_t dot = name.rfind('.');
  if (!is_plain_name(name) || dot == std::string::npos) return false;
  const char *ext = name.c_str() + dot + 1;
  if (strcasecmp(ext, "png") && strcasecmp(ext, "jpg") && strcasecmp(ext, "jpeg") &&
      strcasecmp(ext, "gif"))
    return false;
  struct stat st;
  std::string path = (dir.empty() ? "." : dir) + "/" + name;
  return lstat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

// The preview must not follow links nor load images from elsewhere: links become
// underlined text and other images than those of the folder become their text.
void tame_links(cmark_node *doc, const MarkdownOptions &o) {
  std::vector<cmark_node *> nodes;
  cmark_iter *iter = cmark_iter_new(doc);
  while (cmark_iter_next(iter) != CMARK_EVENT_DONE) {
    cmark_node *node = cmark_iter_get_node(iter);
    cmark_node_type type = cmark_node_get_type(node);
    // on exit, so that what is inside a link is handled before the link
    if (cmark_iter_get_event_type(iter) == CMARK_EVENT_EXIT &&
        (type == CMARK_NODE_LINK || type == CMARK_NODE_IMAGE))
      nodes.push_back(node);
  }
  cmark_iter_free(iter);

  for (cmark_node *node : nodes) {
    bool image = cmark_node_get_type(node) == CMARK_NODE_IMAGE;
    if (image) {
      std::string name = url_decode(cmark_node_get_url(node));
      if (is_image_in_folder(o.document_dir, name)) {
        std::string path = o.document_dir;
        if (path.empty() || path[0] != '/') continue;
        if (path.back() != '/') path += '/';
        path += name;
        // written here: cmark would percent-encode the path, and the viewer does not decode it
        if (path.find('"') != std::string::npos) continue;
        std::string html = "<img src=\"" + path + "\" alt=\"" + escape(text_of(node)) + "\">";
        cmark_node *img = cmark_node_new(CMARK_NODE_CUSTOM_INLINE);
        cmark_node_set_on_enter(img, html.c_str());
        cmark_node_replace(node, img);
        cmark_node_free(node);
        continue;
      }
    }
    cmark_node *inl = cmark_node_new(CMARK_NODE_CUSTOM_INLINE);
    cmark_node_set_on_enter(inl, image ? "[" : "<u>");
    cmark_node_set_on_exit(inl, image ? "]" : "</u>");
    while (cmark_node *child = cmark_node_first_child(node))
      cmark_node_append_child(inl, child);
    cmark_node_replace(node, inl);
    cmark_node_free(node);
  }
}

std::string render(const CsvLink &link, const MarkdownOptions &o, size_t &charts) {
  std::string text;
  const char *why = nullptr;
  std::string title = link.title.empty() ? link.file : link.title;
  if (!read_csv(o.document_dir, link.file, text, why))
    return "<p><i>" + escape(title) + " (" + escape(link.file) + "): " + escape(why) + "</i></p>\n";
  Table t = sheet_evaluate(csv_parse(text));
  if (!link.mode.empty()) {
    std::string png;
    if (charts < MAX_CHARTS && chart_png(title, t, link.mode == "bar", o, ++charts, png))
      return "<p><img src=\"" + escape(png) + "\" alt=\"" + escape(title) +
             "\" width=\"" + std::to_string(std::max(o.chart_width, 200)) + "\" height=\"" +
             std::to_string(std::max(o.chart_height, 120)) + "\"></p>\n";
    return "<p><i>" + escape(_("No chart (is gnuplot installed?)")) + "</i></p>\n" + table_html(title, t);
  }
  return table_html(title, t);
}

} // namespace

std::string markdown_to_html(const std::string &markdown, const MarkdownOptions &options) {
  cmark_node *doc = cmark_parse_document(markdown.data(), markdown.size(), CMARK_OPT_DEFAULT);
  std::vector<cmark_node *> paragraphs;
  cmark_iter *iter = cmark_iter_new(doc);
  while (cmark_iter_next(iter) != CMARK_EVENT_DONE) {
    cmark_node *node = cmark_iter_get_node(iter);
    if (cmark_iter_get_event_type(iter) == CMARK_EVENT_ENTER &&
        cmark_node_get_type(node) == CMARK_NODE_PARAGRAPH)
      paragraphs.push_back(node);
  }
  cmark_iter_free(iter);

  size_t charts = 0;
  for (cmark_node *p : paragraphs) {
    std::vector<CsvLink> links;
    if (!csv_links(p, links)) continue;
    std::string html;
    for (const CsvLink &link : links) html += render(link, options, charts);
    cmark_node *block = cmark_node_new(CMARK_NODE_CUSTOM_BLOCK);
    cmark_node_set_on_enter(block, html.c_str());
    cmark_node_replace(p, block);
    cmark_node_free(p);
  }

  tame_links(doc, options);

  // safe mode: raw HTML of the document is dropped
  const std::unique_ptr<char, void (*)(void *)> out(cmark_render_html(doc, CMARK_OPT_DEFAULT), free);
  std::string html = out.get();
  cmark_node_free(doc);
  return html;
}

} // namespace ede
