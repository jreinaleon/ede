// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "export.h"

#include <FL/Fl_GIF_Image.H>
#include <FL/Fl_JPEG_Image.H>
#include <FL/Fl_PNG_Image.H>

#include <cairo-pdf.h>
#include <langinfo.h>
#include <pango/pangocairo.h>
#include <strings.h>
#include <sys/stat.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>
#include <vector>

namespace writer {
namespace {

constexpr double kMargin = 56.7;                 // 2 cm
constexpr double kBodyPoints = 11;
constexpr size_t kMaxPicture = 20 * 1024 * 1024; // a safeguard, not a setting
constexpr int kMaxColumns = 50;

// ---------------------------------------------------------------- reading the HTML

struct Token {
  bool tag = false, closing = false;
  std::string text;  // the text, or the name of the tag
  std::map<std::string, std::string> attributes;
};

std::string unescape(const std::string &s) {
  static const std::pair<const char *, char> entities[] = {
      {"&amp;", '&'}, {"&lt;", '<'}, {"&gt;", '>'}, {"&quot;", '"'}};
  std::string out;
  for (size_t i = 0; i < s.size(); i++) {
    bool found = false;
    if (s[i] == '&')
      for (const auto &[name, c] : entities)
        if (s.compare(i, std::strlen(name), name) == 0) {
          out += c;
          i += std::strlen(name) - 1;
          found = true;
          break;
        }
    if (!found) out += s[i];
  }
  return out;
}

// Only what cmark and edemark write: lower case tags, attributes in double quotes.
std::vector<Token> tokens(const std::string &html) {
  std::vector<Token> out;
  size_t i = 0;
  while (i < html.size()) {
    if (html[i] != '<') {
      size_t end = html.find('<', i);
      if (end == std::string::npos) end = html.size();
      out.push_back({false, false, unescape(html.substr(i, end - i)), {}});
      i = end;
      continue;
    }
    if (html.compare(i, 4, "<!--") == 0) {
      size_t end = html.find("-->", i);
      i = end == std::string::npos ? html.size() : end + 3;
      continue;
    }
    Token t;
    t.tag = true;
    size_t p = i + 1;
    if (p < html.size() && html[p] == '/') t.closing = true, p++;
    while (p < html.size() && std::isalnum((unsigned char)html[p])) t.text += html[p++];
    while (p < html.size() && html[p] != '>') {
      if (!std::isalpha((unsigned char)html[p])) { p++; continue; }
      std::string name, value;
      while (p < html.size() && (std::isalnum((unsigned char)html[p]) || html[p] == '-'))
        name += html[p++];
      if (html.compare(p, 2, "=\"") == 0) {
        size_t end = html.find('"', p + 2);
        if (end == std::string::npos) end = html.size();
        value = unescape(html.substr(p + 2, end - p - 2));
        p = std::min(end + 1, html.size());
      }
      t.attributes[name] = value;
    }
    i = p < html.size() ? p + 1 : p;
    out.push_back(std::move(t));
  }
  return out;
}

std::string picture_path(const std::string &src, const std::string &dir) {
  if (src.empty() || src[0] == '/') return src;
  // a name written by cmark, percent encoded
  std::string name;
  for (size_t i = 0; i < src.size(); i++) {
    if (src[i] == '%' && i + 2 < src.size() && std::isxdigit((unsigned char)src[i + 1]) &&
        std::isxdigit((unsigned char)src[i + 2])) {
      name += (char)std::strtol(src.substr(i + 1, 2).c_str(), nullptr, 16);
      i += 2;
    } else {
      name += src[i];
    }
  }
  return dir + "/" + name;
}

bool regular_file(const std::string &path, size_t &size) {
  struct stat st;
  if (stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) return false;
  size = (size_t)st.st_size;
  return size <= kMaxPicture;
}

const char *extension_type(const std::string &path) {
  size_t dot = path.rfind('.');
  const char *ext = dot == std::string::npos ? "" : path.c_str() + dot + 1;
  if (!strcasecmp(ext, "png")) return "image/png";
  if (!strcasecmp(ext, "jpg") || !strcasecmp(ext, "jpeg")) return "image/jpeg";
  if (!strcasecmp(ext, "gif")) return "image/gif";
  return nullptr;
}

// ---------------------------------------------------------------- pictures

struct SurfaceDelete {
  void operator()(cairo_surface_t *s) const { cairo_surface_destroy(s); }
};
using Surface = std::unique_ptr<cairo_surface_t, SurfaceDelete>;

Surface load_picture(const std::string &path) {
  size_t size;
  const char *type = extension_type(path);
  if (!type || !regular_file(path, size)) return nullptr;
  std::unique_ptr<Fl_RGB_Image> image;
  std::unique_ptr<Fl_GIF_Image> gif;
  if (!strcmp(type, "image/png")) image = std::make_unique<Fl_PNG_Image>(path.c_str());
  else if (!strcmp(type, "image/jpeg")) image = std::make_unique<Fl_JPEG_Image>(path.c_str());
  else {
    gif = std::make_unique<Fl_GIF_Image>(path.c_str());
    if (gif->fail()) return nullptr;
    image = std::make_unique<Fl_RGB_Image>(gif.get());
  }
  const int w = image->data_w(), h = image->data_h(), d = image->d();
  if (image->fail() || w <= 0 || h <= 0 || d < 1 || d > 4 || !image->array) return nullptr;
  Surface surface(cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h));
  if (cairo_surface_status(surface.get()) != CAIRO_STATUS_SUCCESS) return nullptr;
  const int line = image->ld() ? image->ld() : w * d;
  unsigned char *to = cairo_image_surface_get_data(surface.get());
  const int stride = cairo_image_surface_get_stride(surface.get());
  for (int y = 0; y < h; y++) {
    const unsigned char *from = image->array + (size_t)y * line;
    uint32_t *out = reinterpret_cast<uint32_t *>(to + (size_t)y * stride);
    for (int x = 0; x < w; x++, from += d) {
      const unsigned a = d == 2 ? from[1] : d == 4 ? from[3] : 255;
      const unsigned r = from[0], g = d < 3 ? from[0] : from[1], b = d < 3 ? from[0] : from[2];
      // cairo wants the colours multiplied by the alpha
      out[x] = a << 24 | (r * a / 255) << 16 | (g * a / 255) << 8 | (b * a / 255);
    }
  }
  cairo_surface_mark_dirty(surface.get());
  return surface;
}

// ---------------------------------------------------------------- the pages

struct LayoutDelete {
  void operator()(PangoLayout *l) const { g_object_unref(l); }
};
using Layout = std::unique_ptr<PangoLayout, LayoutDelete>;

class Pages {
public:
  Pages(cairo_t *cr, const Paper &paper) : cr_(cr), paper_(paper), y_(kMargin) {}

  int count() const { return pages_; }
  double text_width() const { return paper_.width - 2 * kMargin; }
  double bottom() const { return paper_.height - kMargin; }
  double room() const { return bottom() - y_; }
  double full_height() const { return paper_.height - 2 * kMargin; }
  double y() const { return y_; }
  cairo_t *cairo() const { return cr_; }
  bool at_top() const { return y_ <= kMargin; }

  void new_page() {
    cairo_show_page(cr_);
    pages_++;
    y_ = kMargin;
  }
  void advance(double h) { y_ += h; }
  void space(double h) {
    if (!at_top()) y_ = std::min(y_ + h, bottom());
  }

  Layout layout(const std::string &markup, double width, double points, bool mono) {
    Layout l(pango_cairo_create_layout(cr_));
    PangoFontDescription *font = pango_font_description_new();
    pango_font_description_set_family(font, mono ? "monospace" : "sans");
    // absolute: the surface is in points, whatever the resolution of the screen
    pango_font_description_set_absolute_size(font, points * PANGO_SCALE);
    pango_layout_set_font_description(l.get(), font);
    pango_font_description_free(font);
    pango_layout_set_width(l.get(), (int)(std::max(width, 10.0) * PANGO_SCALE));
    pango_layout_set_wrap(l.get(), PANGO_WRAP_WORD_CHAR);
    pango_layout_set_markup(l.get(), markup.c_str(), -1);
    return l;
  }

  // Line by line, so that a long paragraph goes on on the next page.
  void draw_lines(PangoLayout *l, double x) {
    PangoLayoutIter *it = pango_layout_get_iter(l);
    do {
      PangoRectangle r;
      pango_layout_iter_get_line_extents(it, nullptr, &r);
      const double h = (double)r.height / PANGO_SCALE;
      if (h > room() && !at_top()) new_page();
      const int baseline = pango_layout_iter_get_baseline(it);
      cairo_move_to(cr_, x + (double)r.x / PANGO_SCALE,
                    y_ + (double)(baseline - r.y) / PANGO_SCALE);
      pango_cairo_show_layout_line(cr_, pango_layout_iter_get_line_readonly(it));
      y_ += h;
    } while (pango_layout_iter_next_line(it));
    pango_layout_iter_free(it);
  }

private:
  cairo_t *cr_;
  Paper paper_;
  double y_;
  int pages_ = 1;
};

struct Cell {
  std::string markup;
  bool header = false, right = false;
};
typedef std::vector<std::vector<Cell>> Rows;

void draw_table(Pages &pages, const Rows &rows, double x, double width) {
  size_t columns = 0;
  for (const auto &row : rows) columns = std::max(columns, row.size());
  columns = std::min<size_t>(columns, kMaxColumns);
  if (!columns) return;
  const double pad = 4;
  std::vector<double> widths(columns, 2 * pad);
  for (const auto &row : rows)
    for (size_t c = 0; c < row.size() && c < columns; c++) {
      Layout l = pages.layout(row[c].markup, width, kBodyPoints - 1, false);
      pango_layout_set_width(l.get(), -1);
      int w;
      pango_layout_get_size(l.get(), &w, nullptr);
      widths[c] = std::max(widths[c], (double)w / PANGO_SCALE + 2 * pad + 1);
    }
  double total = 0;
  for (double w : widths) total += w;
  if (total > width)
    for (double &w : widths) w *= width / total;

  const Rows::value_type *header = nullptr;
  if (!rows[0].empty() && rows[0][0].header) header = &rows[0];
  auto draw_row = [&](const std::vector<Cell> &row, auto &&again) -> void {
    std::vector<Layout> layouts;
    double height = kBodyPoints + 2 * pad;
    for (size_t c = 0; c < columns; c++) {
      const Cell cell = c < row.size() ? row[c] : Cell();
      std::string markup = cell.header ? "<b>" + cell.markup + "</b>" : cell.markup;
      Layout l = pages.layout(markup, widths[c] - 2 * pad, kBodyPoints - 1, false);
      if (cell.right) pango_layout_set_alignment(l.get(), PANGO_ALIGN_RIGHT);
      int h;
      pango_layout_get_size(l.get(), nullptr, &h);
      height = std::max(height, (double)h / PANGO_SCALE + 2 * pad);
      layouts.push_back(std::move(l));
    }
    height = std::min(height, pages.full_height());
    if (height > pages.room() && !pages.at_top()) {
      pages.new_page();
      if (header && &row != header) again(*header, again);
    }
    cairo_t *cr = pages.cairo();
    double at = x;
    for (size_t c = 0; c < columns; c++) {
      cairo_save(cr);
      cairo_rectangle(cr, at, pages.y(), widths[c], height);
      cairo_set_line_width(cr, 0.5);
      cairo_stroke_preserve(cr);
      cairo_clip(cr);
      cairo_move_to(cr, at + pad, pages.y() + pad);
      pango_cairo_show_layout(cr, layouts[c].get());
      cairo_restore(cr);
      at += widths[c];
    }
    pages.advance(height);
  };
  for (const auto &row : rows) draw_row(row, draw_row);
}

void draw_picture(Pages &pages, const std::string &path, const std::string &alt, double x,
                  double width) {
  Surface s = load_picture(path);
  if (!s) {
    Layout l = pages.layout("<i>[" + std::string(g_markup_escape_text(alt.c_str(), -1)) + "]</i>",
                            width, kBodyPoints, false);
    pages.draw_lines(l.get(), x);
    return;
  }
  const int w = cairo_image_surface_get_width(s.get()), h = cairo_image_surface_get_height(s.get());
  // a pixel of the screen is 3/4 of a point; never wider or taller than the page
  double scale = std::min({0.75, width / w, pages.full_height() / h});
  if (h * scale > pages.room() && !pages.at_top()) pages.new_page();
  cairo_t *cr = pages.cairo();
  cairo_save(cr);
  cairo_translate(cr, x, pages.y());
  cairo_scale(cr, scale, scale);
  cairo_set_source_surface(cr, s.get(), 0, 0);
  cairo_paint(cr);
  cairo_restore(cr);
  pages.advance(h * scale);
}

std::string escaped(const std::string &s) {
  const std::unique_ptr<char, void (*)(gpointer)> e(g_markup_escape_text(s.c_str(), (gssize)s.size()), g_free);
  return e.get();
}

// Gathers the text of each block and draws it when the block ends.
class Renderer {
public:
  Renderer(Pages &pages, const std::string &dir) : pages_(pages), dir_(dir) {}

  void render(const std::string &html) {
    for (const Token &t : tokens(html)) t.tag ? tag(t) : text(t.text);
    flush();
  }

private:
  struct List {
    bool numbered;
    int next;
  };
  Pages &pages_;
  std::string dir_, markup_, marker_;
  std::vector<List> lists_;
  std::vector<std::string> open_;  // inline tags, open in markup_
  int quote_ = 0, heading_ = 0;
  bool pre_ = false, in_table_ = false, in_cell_ = false;
  Rows rows_;

  double indent() const { return 18.0 * (quote_ + (double)lists_.size()); }

  void text(const std::string &s) {
    if (in_table_ && !in_cell_) return;
    std::string out = s;
    // outside pre a line break of the source is a space
    if (!pre_) {
      std::replace(out.begin(), out.end(), '\n', ' ');
      if (markup_.empty() && out.find_first_not_of(' ') == std::string::npos) return;
    }
    if (in_cell_) rows_.back().back().markup += escaped(out);
    else markup_ += escaped(out);
  }

  void flush() {
    while (!markup_.empty() && (markup_.back() == ' ' || markup_.back() == '\n'))
      markup_.pop_back();
    if (markup_.empty() && marker_.empty()) return;
    for (auto it = open_.rbegin(); it != open_.rend(); ++it) markup_ += "</" + *it + ">";
    static const double sizes[] = {kBodyPoints, 20, 16, 13.5, 12, 11, 11};
    const double points = pre_ ? kBodyPoints - 1.5 : sizes[heading_];
    const double x = kMargin + indent(), width = pages_.text_width() - indent();
    Layout l = pages_.layout(heading_ ? "<b>" + markup_ + "</b>" : markup_, width, points, pre_);
    if (heading_) {
      pages_.space(points * 0.6);
      int h;
      pango_layout_get_size(l.get(), nullptr, &h);
      // a heading does not stay alone at the foot of a page
      if ((double)h / PANGO_SCALE + 3 * kBodyPoints > pages_.room() && !pages_.at_top())
        pages_.new_page();
    }
    if (!marker_.empty()) {
      Layout m = pages_.layout(marker_, 40, kBodyPoints, false);
      pango_layout_set_alignment(m.get(), PANGO_ALIGN_RIGHT);
      if (pages_.room() < 2 * kBodyPoints && !pages_.at_top()) pages_.new_page();
      cairo_move_to(pages_.cairo(), x - 45, pages_.y());
      pango_cairo_show_layout(pages_.cairo(), m.get());
      marker_.clear();
    }
    pages_.draw_lines(l.get(), x);
    pages_.space(lists_.empty() ? 7 : 3);
    markup_.clear();
    for (const std::string &name : open_) markup_ += "<" + name + ">";
  }

  void inline_tag(const char *name, bool closing) {
    std::string &out = in_cell_ ? rows_.back().back().markup : markup_;
    if (!closing) {
      out += std::string("<") + name + ">";
      open_.push_back(name);
    } else if (!open_.empty() && open_.back() == name) {
      out += std::string("</") + name + ">";
      open_.pop_back();
    }
  }

  void tag(const Token &t) {
    const std::string &n = t.text;
    auto attribute = [&](const char *a) {
      auto it = t.attributes.find(a);
      return it == t.attributes.end() ? std::string() : it->second;
    };
    if (n == "em" || n == "i") inline_tag("i", t.closing);
    else if (n == "strong" || n == "b") inline_tag("b", t.closing);
    else if (n == "u") inline_tag("u", t.closing);
    else if (n == "code") {
      if (!pre_) inline_tag("tt", t.closing);
    } else if (n.size() == 2 && n[0] == 'h' && n[1] >= '1' && n[1] <= '6') {
      flush();
      heading_ = t.closing ? 0 : n[1] - '0';
    } else if (n == "p") {
      if (t.closing) flush();
    } else if (n == "br") {
      markup_ += "\n";
    } else if (n == "pre") {
      flush();
      pre_ = !t.closing;
    } else if (n == "blockquote") {
      flush();
      quote_ = std::max(0, quote_ + (t.closing ? -1 : 1));
    } else if (n == "ul" || n == "ol") {
      flush();
      if (!t.closing) {
        const std::string start = attribute("start");
        lists_.push_back({n == "ol", start.empty() ? 1 : std::atoi(start.c_str())});
      } else if (!lists_.empty()) {
        lists_.pop_back();
        if (lists_.empty()) pages_.space(4);
      }
    } else if (n == "li") {
      flush();
      if (!t.closing && !lists_.empty())
        marker_ = lists_.back().numbered ? std::to_string(lists_.back().next++) + "." : "•";
    } else if (n == "hr") {
      flush();
      pages_.space(6);
      cairo_t *cr = pages_.cairo();
      cairo_set_line_width(cr, 0.5);
      cairo_move_to(cr, kMargin, pages_.y());
      cairo_line_to(cr, kMargin + pages_.text_width(), pages_.y());
      cairo_stroke(cr);
      pages_.space(10);
    } else if (n == "table") {
      flush();
      if (!t.closing) {
        in_table_ = true;
        rows_.clear();
      } else {
        draw_table(pages_, rows_, kMargin + indent(), pages_.text_width() - indent());
        pages_.space(10);
        in_table_ = in_cell_ = false;
      }
    } else if (n == "tr") {
      if (in_table_ && !t.closing) rows_.emplace_back();
    } else if (n == "td" || n == "th") {
      if (in_table_ && !rows_.empty()) {
        in_cell_ = !t.closing;
        if (!t.closing) rows_.back().push_back({"", n == "th", attribute("align") == "right"});
      }
    } else if (n == "img") {
      flush();
      draw_picture(pages_, picture_path(attribute("src"), dir_), attribute("alt"),
                   kMargin + indent(), pages_.text_width() - indent());
      pages_.space(8);
    }
  }
};

std::string base64(const std::string &in) {
  static const char set[] =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string out;
  out.reserve((in.size() + 2) / 3 * 4);
  for (size_t i = 0; i < in.size(); i += 3) {
    const size_t left = in.size() - i;
    unsigned v = (unsigned char)in[i] << 16;
    if (left > 1) v |= (unsigned char)in[i + 1] << 8;
    if (left > 2) v |= (unsigned char)in[i + 2];
    out += set[v >> 18 & 63];
    out += set[v >> 12 & 63];
    out += left > 1 ? set[v >> 6 & 63] : '=';
    out += left > 2 ? set[v & 63] : '=';
  }
  return out;
}

} // namespace

Paper locale_paper() {
  Paper p;
#ifdef _NL_PAPER_WIDTH
  // glibc returns the number itself in place of a string
  union {
    char *string;
    unsigned int number;
  } w, h;
  w.string = nl_langinfo(_NL_PAPER_WIDTH);
  h.string = nl_langinfo(_NL_PAPER_HEIGHT);
  if (w.number >= 100 && w.number <= 1000 && h.number >= 100 && h.number <= 1500) {
    p.width = w.number * 72 / 25.4;
    p.height = h.number * 72 / 25.4;
  }
#endif
  return p;
}

bool write_pdf(const std::string &html, const std::string &dir, const std::string &path,
               const std::string &title, const Paper &paper, int &pages, std::string &error) {
  cairo_surface_t *surface = cairo_pdf_surface_create(path.c_str(), paper.width, paper.height);
  cairo_status_t status = cairo_surface_status(surface);
  if (status == CAIRO_STATUS_SUCCESS) {
    cairo_pdf_surface_set_metadata(surface, CAIRO_PDF_METADATA_TITLE, title.c_str());
    cairo_t *cr = cairo_create(surface);
    Pages out(cr, paper);
    Renderer(out, dir).render(html);
    cairo_show_page(cr);
    pages = out.count();
    status = cairo_status(cr);
    cairo_destroy(cr);
    cairo_surface_finish(surface);
    if (status == CAIRO_STATUS_SUCCESS) status = cairo_surface_status(surface);
  }
  cairo_surface_destroy(surface);
  if (status != CAIRO_STATUS_SUCCESS) {
    error = cairo_status_to_string(status);
    return false;
  }
  return true;
}

std::string standalone_html(const std::string &html, const std::string &dir,
                            const std::string &title) {
  std::string body;
  size_t done = 0;
  for (size_t at = html.find("<img src=\""); at != std::string::npos;
       at = html.find("<img src=\"", at + 1)) {
    const size_t from = at + 10, end = html.find('"', from);
    if (end == std::string::npos) break;
    const std::string path = picture_path(unescape(html.substr(from, end - from)), dir);
    const char *type = extension_type(path);
    size_t size;
    body += html.substr(done, from - done);
    done = end;
    std::ifstream in;
    if (type && regular_file(path, size)) in.open(path, std::ios::binary);
    if (in) {
      std::ostringstream bytes;
      bytes << in.rdbuf();
      body += std::string("data:") + type + ";base64," + base64(bytes.str());
    }  // else empty: the path of this computer is of no use to anybody else
  }
  body += html.substr(done);

  return "<!DOCTYPE html>\n<html>\n<head>\n<meta charset=\"utf-8\">\n"
         "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n<title>" +
         escaped(title) +
         "</title>\n<style>\nbody { max-width: 45em; margin: 2em auto; padding: 0 1em; "
         "font-family: sans-serif; }\nimg { max-width: 100%; height: auto; }\n"
         "table { border-collapse: collapse; }\ntd, th { border: 1px solid #888; "
         "padding: 2px 8px; }\npre { overflow-x: auto; }\n</style>\n</head>\n<body>\n" +
         body + "</body>\n</html>\n";
}

} // namespace writer
