// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Color schemes and fonts of the editor.
#pragma once

#include "Highlighter.h"

#include <FL/Enumerations.H>
#include <FL/Fl_Text_Display.H>

#include <string>
#include <vector>

namespace glimmer {

struct ColorScheme {
    std::string name;
    Fl_Color background;
    Fl_Color selection;
    Fl_Color current_line;
    Fl_Color bookmark;
    Fl_Color bracket;
    Fl_Color line_number_fg;
    Fl_Color line_number_bg;
    Fl_Color margin;
    Fl_Color cursor;
    Fl_Color styles[kStyleCount];  // text color of each Style
    unsigned bold_mask;            // bit per Style drawn in bold
    unsigned italic_mask;          // bit per Style drawn in italics
};

const std::vector<ColorScheme> &color_schemes();
const ColorScheme &color_scheme(const std::string &name);

// Font by name: "Monospace" (FL_COURIER) or any name of Fl::get_font_name.
Fl_Font font_by_name(const std::string &name);
// Names of the fonts known to FLTK, fixed-width first ("Monospace" at the
// top). Loads the system fonts the first time.
std::vector<std::string> font_names();

// Style table for Fl_Text_Display: kStyleCount * kOverlayCount entries.
std::vector<Fl_Text_Display::Style_Table_Entry> make_style_table(
    const ColorScheme &cs, Fl_Font font, int size);

}  // namespace glimmer
