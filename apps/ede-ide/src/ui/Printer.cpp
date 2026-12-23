// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Tr.h"
#include "Printer.h"

#include "Document.h"
#include "Settings.h"
#include "Theme.h"

#include <memory>
#include <FL/Fl_Printer.H>
#include <FL/Fl_Text_Buffer.H>
#include <FL/fl_draw.H>
#include <FL/fl_utf8.h>

#include <algorithm>
#include <cstdlib>
#include <ctime>
#include <vector>

namespace glimmer {

namespace {

// One printed line: a slice of a source line.
struct PrintLine {
    int line;   // 1-based source line, 0 for a wrapped continuation
    int start;  // byte offsets in the buffer
    int end;
};

}  // namespace

bool print_document(Document &doc, const Settings &s, std::string &error) {
    error.clear();
    Fl_Text_Buffer *text = doc.buffer();
    Fl_Text_Buffer *style = doc.style_buffer();
    doc.highlighter().run_all();  // the whole file must be styled

    // Paper is white: use the scheme only if it is a light one.
    const ColorScheme *cs = &color_scheme(s.color_scheme);
    uchar r, g, b;
    Fl::get_color(cs->background, r, g, b);
    if (r + g + b < 3 * 128)
        cs = &color_scheme("Classic");

    Fl_Printer printer;
    char *msg = nullptr;
    int rc = printer.begin_job(0, nullptr, nullptr, &msg);
    if (rc != 0) {
        const std::unique_ptr<char[]> owned(msg);
        if (msg) error = msg;
        return false;  // 1 = cancelled by the user
    }

    Fl_Font font = font_by_name(s.print_font);
    int size = s.print_font_size;
    int tab = std::max(1, text->tab_distance());

    // Lay out the lines once to know the number of pages.
    printer.begin_page();
    int pw = 0, ph = 0;
    printer.printable_rect(&pw, &ph);
    fl_font(font, size);
    int lh = fl_height();
    int descent = fl_descent();
    double cw = fl_width("m");
    int total_lines = text->count_lines(0, text->length()) + 1;
    int num_w = s.print_line_numbers
                    ? int(fl_width("0") * (std::to_string(total_lines).size() + 1))
                    : 0;
    int header_h = s.print_header ? 2 * lh : 0;
    int text_x = num_w + int(cw);
    int cols = std::max(10, int((pw - text_x) / cw));
    int per_page = std::max(1, (ph - header_h) / lh);

    std::vector<PrintLine> lines;
    int pos = 0, line_no = 1;
    while (pos <= text->length()) {
        int e = text->line_end(pos);
        // Columns after tab expansion decide where long lines wrap.
        int col = 0, seg = pos, first = 1;
        for (int p = pos; p < e; p = text->next_char(p)) {
            unsigned c = text->char_at(p);
            int adv = c == '\t' ? tab - col % tab : 1;
            if (s.print_wrap && col + adv > cols && col > 0) {
                lines.push_back({first ? line_no : 0, seg, p});
                first = 0;
                seg = p;
                col = 0;
                adv = c == '\t' ? tab : 1;
            }
            col += adv;
        }
        lines.push_back({first ? line_no : 0, seg, e});
        if (e >= text->length())
            break;
        pos = e + 1;
        line_no++;
    }
    int pages = int((lines.size() + per_page - 1) / per_page);

    char date[64];
    std::time_t t = std::time(nullptr);
    std::strftime(date, sizeof date, "%Y-%m-%d %H:%M", std::localtime(&t));
    std::string title = doc.path().empty() ? doc.display_name() : doc.path();

    for (int page = 0; page < pages; page++) {
        if (page > 0)
            printer.begin_page();
        fl_font(font, size);
        int y = 0;
        if (s.print_header) {
            fl_color(FL_BLACK);
            fl_draw(title.c_str(), 0, lh - descent);
            std::string right = std::string(date) + _("    Page ") + std::to_string(page + 1) +
                                _(" of ") + std::to_string(pages);
            fl_draw(right.c_str(), pw - int(fl_width(right.c_str())), lh - descent);
            fl_line(0, lh + lh / 3, pw, lh + lh / 3);
            y = header_h;
        }
        for (int i = page * per_page; i < std::min<int>(int(lines.size()), (page + 1) * per_page); i++) {
            const PrintLine &pl = lines[size_t(i)];
            int base = y + lh - descent;
            if (s.print_line_numbers && pl.line > 0) {
                std::string n = std::to_string(pl.line);
                fl_color(FL_DARK3);
                fl_font(font, size);
                fl_draw(n.c_str(), num_w - int(fl_width(n.c_str())), base);
            }
            // Draw runs of characters with the same style.
            int col = 0;
            int p = pl.start;
            while (p < pl.end) {
                char sc = p < style->length() ? char(style->byte_at(p)) : 'A';
                Style st = style_base(sc);
                std::string run;
                int q = p;
                while (q < pl.end) {
                    char sq = q < style->length() ? char(style->byte_at(q)) : 'A';
                    if (style_base(sq) != st)
                        break;
                    unsigned c = text->char_at(q);
                    int nq = text->next_char(q);
                    if (c == '\t') {
                        int n = tab - col % tab;
                        run.append(size_t(n), ' ');
                        col += n;
                    } else {
                        const std::unique_ptr<char, void (*)(void *)> raw(text->text_range(q, nq), std::free);
                        run += raw.get();
                        col++;
                    }
                    q = nq;
                }
                bool bold = cs->bold_mask & (1u << int(st));
                bool italic = cs->italic_mask & (1u << int(st));
                Fl_Font f = font;
                if (font < 16)
                    f = (font - font % 4) + (bold ? FL_BOLD : 0) + (italic ? FL_ITALIC : 0);
                fl_font(f, size);
                fl_color(cs->styles[int(st)]);
                int x = text_x + int((col - int(fl_utf_nb_char(
                                                    reinterpret_cast<const unsigned char *>(run.c_str()),
                                                    int(run.size())))) *
                                     cw);
                fl_draw(run.c_str(), x, base);
                p = q;
            }
            y += lh;
        }
        printer.end_page();
    }
    printer.end_job();
    return true;
}

}  // namespace glimmer
