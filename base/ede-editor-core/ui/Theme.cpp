// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Theme.h"

#include <FL/Fl.H>

#include <algorithm>
#include <cstring>

namespace glimmer {

namespace {

constexpr Fl_Color rgb(unsigned v) {
    // Pure black would be 0, which FLTK reads as color index 0.
    if (v == 0)
        return FL_BLACK;
    return Fl_Color(((v >> 16) & 0xFF) << 24 | ((v >> 8) & 0xFF) << 16 | (v & 0xFF) << 8);
}

constexpr unsigned bit(Style s) { return 1u << int(s); }

// Order of styles: Default, Comment, String, Character, Keyword, DataType,
// Function, Preprocessor, Macro, Decimal, Hex, Octal, Operator,
// Punctuation, Variable, Symbol.
const std::vector<ColorScheme> &schemes() {
    static const std::vector<ColorScheme> list = {
        {"Classic",  // close to the colors of Glimmer 1.x
         rgb(0xFFFFFF), rgb(0xB5D5FF), rgb(0xEEF3FA), rgb(0xFFF3B0), rgb(0xB4EEB4),
         rgb(0x808080), rgb(0xF0F0F0), rgb(0xE0E0E0), rgb(0x000000),
         {rgb(0x000000), rgb(0x0000C0), rgb(0x8B008B), rgb(0x8B008B), rgb(0xA52A2A),
          rgb(0x2E8B57), rgb(0x00008B), rgb(0xA020F0), rgb(0x6A5ACD), rgb(0xD2691E),
          rgb(0xD2691E), rgb(0xD2691E), rgb(0x000000), rgb(0x000000), rgb(0x008B8B),
          rgb(0xB8860B)},
         bit(Style::Keyword) | bit(Style::DataType), bit(Style::Comment)},
        {"Tango",
         rgb(0xFFFFFF), rgb(0xC4D9F1), rgb(0xF2F2EE), rgb(0xFCE94F), rgb(0x8AE234),
         rgb(0x888A85), rgb(0xEEEEEC), rgb(0xD3D7CF), rgb(0x2E3436),
         {rgb(0x2E3436), rgb(0x8F5902), rgb(0xC4A000), rgb(0xC4A000), rgb(0x204A87),
          rgb(0x4E9A06), rgb(0x3465A4), rgb(0x75507B), rgb(0x75507B), rgb(0xCE5C00),
          rgb(0xCE5C00), rgb(0xCE5C00), rgb(0x2E3436), rgb(0x555753), rgb(0x5C3566),
          rgb(0xA40000)},
         bit(Style::Keyword) | bit(Style::DataType), bit(Style::Comment)},
        {"Solarized Light",
         rgb(0xFDF6E3), rgb(0xEEE8D5), rgb(0xF5EFDC), rgb(0xE9DFB8), rgb(0xB5D6A7),
         rgb(0x93A1A1), rgb(0xEEE8D5), rgb(0xE6DFCB), rgb(0x586E75),
         {rgb(0x586E75), rgb(0x93A1A1), rgb(0x2AA198), rgb(0x2AA198), rgb(0x859900),
          rgb(0xB58900), rgb(0x268BD2), rgb(0xCB4B16), rgb(0xCB4B16), rgb(0xD33682),
          rgb(0xD33682), rgb(0xD33682), rgb(0x586E75), rgb(0x657B83), rgb(0x6C71C4),
          rgb(0xDC322F)},
         bit(Style::Keyword), bit(Style::Comment)},
        {"Solarized Dark",
         rgb(0x002B36), rgb(0x0E4A5A), rgb(0x073642), rgb(0x3B3A1B), rgb(0x27563D),
         rgb(0x586E75), rgb(0x073642), rgb(0x0B3C49), rgb(0x93A1A1),
         {rgb(0x93A1A1), rgb(0x586E75), rgb(0x2AA198), rgb(0x2AA198), rgb(0x859900),
          rgb(0xB58900), rgb(0x268BD2), rgb(0xCB4B16), rgb(0xCB4B16), rgb(0xD33682),
          rgb(0xD33682), rgb(0xD33682), rgb(0x93A1A1), rgb(0x839496), rgb(0x6C71C4),
          rgb(0xDC322F)},
         bit(Style::Keyword), bit(Style::Comment)},
        {"Dark",
         rgb(0x1E1E1E), rgb(0x264F78), rgb(0x2A2A2A), rgb(0x4A4220), rgb(0x3A5F3A),
         rgb(0x858585), rgb(0x252526), rgb(0x333333), rgb(0xD4D4D4),
         {rgb(0xD4D4D4), rgb(0x6A9955), rgb(0xCE9178), rgb(0xCE9178), rgb(0x569CD6),
          rgb(0x4EC9B0), rgb(0xDCDCAA), rgb(0xC586C0), rgb(0x4FC1FF), rgb(0xB5CEA8),
          rgb(0xB5CEA8), rgb(0xB5CEA8), rgb(0xD4D4D4), rgb(0xBBBBBB), rgb(0x9CDCFE),
          rgb(0xD7BA7D)},
         0, bit(Style::Comment)},
    };
    return list;
}

Fl_Font with_attributes(Fl_Font f, bool bold, bool italic) {
    // FLTK's built-in families come in groups of four: regular, bold,
    // italic, bold italic. Other fonts have no such variants.
    if (f > FL_ZAPF_DINGBATS)
        return f;
    if (f >= FL_SYMBOL)
        return f;
    Fl_Font base = f - (f % 4);
    return base + (bold ? FL_BOLD : 0) + (italic ? FL_ITALIC : 0);
}

bool g_fonts_loaded = false;

void load_fonts() {
    if (!g_fonts_loaded) {
        Fl::set_fonts("-*");
        g_fonts_loaded = true;
    }
}

}  // namespace

const std::vector<ColorScheme> &color_schemes() { return schemes(); }

const ColorScheme &color_scheme(const std::string &name) {
    for (const auto &s : schemes())
        if (s.name == name)
            return s;
    return schemes().front();
}

Fl_Font font_by_name(const std::string &name) {
    if (name.empty() || name == "Monospace")
        return FL_COURIER;
    if (name == "Sans")
        return FL_HELVETICA;
    if (name == "Serif")
        return FL_TIMES;
    // Built-in fonts are known without loading the system list.
    for (Fl_Font f = 0; f < 16; f++)
        if (const char *n = Fl::get_font_name(f); n && name == n)
            return f;
    load_fonts();
    int n = Fl::set_fonts(nullptr);
    for (Fl_Font f = 16; f < n; f++)
        if (const char *fn = Fl::get_font_name(f); fn && name == fn)
            return f;
    return FL_COURIER;
}

std::vector<std::string> font_names() {
    load_fonts();
    int n = Fl::set_fonts(nullptr);
    std::vector<std::string> mono, other;
    for (Fl_Font f = 16; f < n; f++) {
        int attr = 0;
        const char *fn = Fl::get_font_name(f, &attr);
        if (!fn || attr != 0)
            continue;  // only the regular face of each family
        std::string s = fn;
        std::string low = s;
        for (auto &c : low)
            c = char(std::tolower((unsigned char)c));
        bool is_mono = low.find("mono") != std::string::npos ||
                       low.find("courier") != std::string::npos ||
                       low.find("fixed") != std::string::npos ||
                       low.find("console") != std::string::npos ||
                       low.find("code") != std::string::npos ||
                       low.find("hack") != std::string::npos;
        (is_mono ? mono : other).push_back(s);
    }
    std::sort(mono.begin(), mono.end());
    std::sort(other.begin(), other.end());
    mono.erase(std::unique(mono.begin(), mono.end()), mono.end());
    other.erase(std::unique(other.begin(), other.end()), other.end());
    std::vector<std::string> out = {"Monospace"};
    out.insert(out.end(), mono.begin(), mono.end());
    out.insert(out.end(), other.begin(), other.end());
    return out;
}

std::vector<Fl_Text_Display::Style_Table_Entry> make_style_table(
    const ColorScheme &cs, Fl_Font font, int size) {
    std::vector<Fl_Text_Display::Style_Table_Entry> t(kStyleCount * kOverlayCount);
    for (int ov = 0; ov < kOverlayCount; ov++) {
        for (int s = 0; s < kStyleCount; s++) {
            auto &e = t[ov * kStyleCount + s];
            bool bold = cs.bold_mask & (1u << s);
            bool italic = cs.italic_mask & (1u << s);
            e.color = cs.styles[s];
            e.font = with_attributes(font, bold, italic);
            e.size = size;
            e.attr = 0;
            e.bgcolor = cs.background;
            switch (Overlay(ov)) {
            case Overlay::None:
                break;
            case Overlay::CurrentLine:
                e.attr = Fl_Text_Display::ATTR_BGCOLOR_EXT;
                e.bgcolor = cs.current_line;
                break;
            case Overlay::Bookmark:
                e.attr = Fl_Text_Display::ATTR_BGCOLOR_EXT;
                e.bgcolor = cs.bookmark;
                break;
            case Overlay::Bracket:
                e.attr = Fl_Text_Display::ATTR_BGCOLOR;
                e.bgcolor = cs.bracket;
                break;
            default:
                break;
            }
        }
    }
    return t;
}

}  // namespace glimmer
