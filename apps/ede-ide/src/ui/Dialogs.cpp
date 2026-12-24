// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Tr.h"
#include "ede-ide-config.h"
#include "Dialogs.h"

#include "App.h"
#include "EditorWindow.h"
#include "Document.h"
#include "Paths.h"
#include "Theme.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Return_Button.H>
#include <FL/Fl_Spinner.H>
#include <FL/Fl_Tabs.H>
#include <FL/Fl_Text_Buffer.H>

#include <memory>
#include <string>
#include <vector>

namespace glimmer {

namespace {

std::string menu_escape(const std::string &s) {
    std::string out;
    for (char c : s) {
        if (c == '/' || c == '\\' || c == '&' || c == '_')
            out += '\\';
        out += c;
    }
    return out;
}

// Run a modal window until it is hidden; returns true if OK was pressed.
bool run_modal(Fl_Double_Window *w, bool &ok) {
    // Centre over the editor window rather than where the WM likes.
    if (Fl_Window *parent = App::instance().active_window(); parent && parent->shown())
        w->position(parent->x() + (parent->w() - w->w()) / 2,
                    parent->y() + (parent->h() - w->h()) / 3);
    w->set_modal();
    w->show();
    while (w->shown())
        Fl::wait();
    return ok;
}

struct DialogButtons {
    bool ok = false;
    void add(Fl_Double_Window *w, int x, int y, const char *ok_label = nullptr) {
        auto *cancel = new Fl_Button(x, y, 90, 28, _("Cancel"));
        cancel->callback([](Fl_Widget *b, void *) { b->window()->hide(); });
        auto *okb = new Fl_Return_Button(x + 100, y, 90, 28, ok_label ? ok_label : _("OK"));
        okb->callback([](Fl_Widget *b, void *d) {
            *static_cast<bool *>(d) = true;
            b->window()->hide();
        }, &ok);
        w->callback([](Fl_Widget *wd, void *) { wd->hide(); });
    }
};

Fl_Check_Button *check(int x, int y, const char *label, bool value) {
    auto *c = new Fl_Check_Button(x, y, 300, 24, label);
    c->value(value);
    return c;
}

Fl_Spinner *spinner(int x, int y, const char *label, int lo, int hi, int value) {
    auto *s = new Fl_Spinner(x, y, 70, 24, label);
    s->type(FL_INT_INPUT);
    s->range(lo, hi);
    s->step(1);
    s->value(value);
    return s;
}

}  // namespace

bool show_preferences_dialog() {
    App &app = App::instance();
    Settings &s = app.settings();
    const int W = 520, H = 440;
    auto win = std::make_unique<Fl_Double_Window>(W, H, _("Preferences"));
    auto *tabs = new Fl_Tabs(10, 10, W - 20, H - 60);
    const int top = 45, lx = 170;

    // General
    auto *g1 = new Fl_Group(10, 35, W - 20, H - 85, _("General"));
    auto *name = new Fl_Input(lx, top, 300, 26, _("Name:"));
    name->value(s.name.c_str());
    name->tooltip(_("Used by ChangeLog entries; empty: your account's real name"));
    auto *email = new Fl_Input(lx, top + 32, 300, 26, _("E-mail:"));
    email->value(s.email.c_str());
    auto *term = new Fl_Input(lx, top + 64, 300, 26, _("Terminal:"));
    term->value(s.terminal.c_str());
#if HAVE_EDETERM
    term->tooltip(_("External terminal for %term% build commands, e.g. foot.\n"
                  "Empty: the terminal of the bottom panel."));
#else
    term->tooltip(_("Terminal for %term% build commands, e.g. foot.\n"
                  "Empty: automatic."));
#endif
    auto *tabpos = new Fl_Choice(lx, top + 96, 120, 26, _("Tab position:"));
    tabpos->add(_("Top"));
    tabpos->add(_("Bottom"));
    tabpos->value(s.tab_position == TabPosition::Bottom ? 1 : 0);
    auto *fullpath = check(lx, top + 130, _("Show the full path in the title bar"), s.full_path_in_title);
    auto *restore = check(lx, top + 156, _("Reopen the files of the last session"), s.restore_session);
    g1->end();

    // Editor
    auto *g2 = new Fl_Group(10, 35, W - 20, H - 85, _("Editor"));
    std::vector<std::string> fonts = font_names();
    auto *font = new Fl_Choice(lx, top, 250, 26, _("Font:"));
    int fsel = 0;
    for (size_t i = 0; i < fonts.size(); i++) {
        font->add(menu_escape(fonts[i]).c_str());
        if (fonts[i] == s.font)
            fsel = int(i);
    }
    font->value(fsel);
    auto *fsize = spinner(lx + 330, top, _("Size:"), 6, 72, s.font_size);
    auto *scheme = new Fl_Choice(lx, top + 32, 250, 26, _("Color scheme:"));
    int ssel = 0;
    const auto &schemes = color_schemes();
    for (size_t i = 0; i < schemes.size(); i++) {
        scheme->add(menu_escape(schemes[i].name).c_str());
        if (schemes[i].name == s.color_scheme)
            ssel = int(i);
    }
    scheme->value(ssel);
    auto *tabw = spinner(lx, top + 64, _("Tab width:"), 1, 16, s.tab_width);
    auto *spaces = check(lx, top + 94, _("Insert spaces instead of tabs"), s.insert_spaces);
    auto *autoind = check(lx, top + 118, _("Automatic indentation"), s.auto_indent);
    auto *brackets = check(lx, top + 142, _("Highlight matching brackets"), s.bracket_match);
    auto *smart = check(lx, top + 166, _("Smart Home key"), s.smart_home_end);
    auto *margin = check(lx, top + 190, _("Show right margin"), s.show_right_margin);
    auto *margin_col = spinner(lx, top + 220, _("Right margin column:"), 20, 200, s.right_margin);
    auto *note = new Fl_Box(20, top + 254, W - 40, 40,
                            _("Languages may set their own indentation (Python uses spaces);\n"
                            "Edit > Properties changes it for one document."));
    note->labelsize(11);
    note->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_WRAP);
    g2->end();

    // View
    auto *g3 = new Fl_Group(10, 35, W - 20, H - 85, _("View"));
    auto *lnum = check(40, top, _("Show line numbers"), s.line_numbers);
    auto *hline = check(40, top + 26, _("Highlight the current line"), s.highlight_line);
    auto *wrap = check(40, top + 52, _("Wrap long lines"), s.wrap_lines);
    auto *syntax = check(40, top + 78, _("Syntax highlighting"), s.syntax_highlight);
    auto *tbar = check(40, top + 110, _("Show the toolbar"), s.show_toolbar);
    auto *sbar = check(40, top + 136, _("Show the status bar"), s.show_statusbar);
    g3->end();

    // Printing
    auto *g4 = new Fl_Group(10, 35, W - 20, H - 85, _("Printing"));
    auto *pfont = new Fl_Choice(lx, top, 250, 26, _("Font:"));
    int pfsel = 0;
    for (size_t i = 0; i < fonts.size(); i++) {
        pfont->add(menu_escape(fonts[i]).c_str());
        if (fonts[i] == s.print_font)
            pfsel = int(i);
    }
    pfont->value(pfsel);
    auto *pfsize = spinner(lx + 330, top, _("Size:"), 5, 40, s.print_font_size);
    auto *pnum = check(lx, top + 34, _("Print line numbers"), s.print_line_numbers);
    auto *phead = check(lx, top + 58, _("Print a header with the file name"), s.print_header);
    auto *pwrap = check(lx, top + 82, _("Wrap long lines"), s.print_wrap);
    g4->end();
    tabs->end();

    DialogButtons buttons;
    buttons.add(win.get(), W - 200, H - 40);
    win->end();
    if (!run_modal(win.get(), buttons.ok))
        return false;

    s.name = name->value();
    s.email = email->value();
    s.terminal = term->value();
    s.tab_position = tabpos->value() == 1 ? TabPosition::Bottom : TabPosition::Top;
    s.full_path_in_title = fullpath->value();
    s.restore_session = restore->value();
    if (font->value() >= 0 && size_t(font->value()) < fonts.size())
        s.font = fonts[size_t(font->value())];
    s.font_size = int(fsize->value());
    if (scheme->value() >= 0)
        s.color_scheme = schemes[size_t(scheme->value())].name;
    s.tab_width = int(tabw->value());
    s.insert_spaces = spaces->value();
    s.auto_indent = autoind->value();
    s.bracket_match = brackets->value();
    s.smart_home_end = smart->value();
    s.show_right_margin = margin->value();
    s.right_margin = int(margin_col->value());
    s.line_numbers = lnum->value();
    s.highlight_line = hline->value();
    s.wrap_lines = wrap->value();
    s.syntax_highlight = syntax->value();
    s.show_toolbar = tbar->value();
    s.show_statusbar = sbar->value();
    if (pfont->value() >= 0 && size_t(pfont->value()) < fonts.size())
        s.print_font = fonts[size_t(pfont->value())];
    s.print_font_size = int(pfsize->value());
    s.print_line_numbers = pnum->value();
    s.print_header = phead->value();
    s.print_wrap = pwrap->value();
    return true;
}

bool show_properties_dialog(Document &doc, const IndentSettings &current, bool auto_indent) {
    App &app = App::instance();
    const int W = 460, H = 380;
    auto win = std::make_unique<Fl_Double_Window>(W, H, _("Document Properties"));
    const int lx = 150;
    std::string where = doc.path().empty() ? _("(not saved)") : tilde_path(doc.path());
    Fl_Text_Buffer *b = doc.buffer();
    int lines = b->count_lines(0, b->length()) + (b->length() > 0 && b->byte_at(b->length() - 1) != '\n');
    std::string chars = std::to_string(b->count_displayed_characters(0, b->length()));
    std::string info = where + "\n" + std::to_string(lines) + _(" lines, ") + chars + _(" characters");
    auto *infobox = new Fl_Box(20, 10, W - 40, 44);
    infobox->copy_label(info.c_str());
    infobox->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
    infobox->labelsize(12);

    auto *lang = new Fl_Choice(lx, 64, 260, 26, _("Language:"));
    lang->add(_("(automatic)"));
    lang->add(_("Plain Text"));
    const auto &langs = app.languages().languages();
    int lsel = doc.language_explicit() ? 1 : 0;
    for (size_t i = 0; i < langs.size(); i++) {
        lang->add(menu_escape(langs[i]->name).c_str());
        if (doc.language_explicit() && langs[i].get() == doc.language())
            lsel = int(i) + 2;
    }
    lang->value(lsel);

    auto *tabw = spinner(lx, 100, _("Tab width:"), 1, 16, current.tab_width);
    auto *spaces = check(lx, 130, _("Insert spaces instead of tabs"), current.use_spaces);
    auto *autoind = check(lx, 156, _("Automatic indentation"), auto_indent);

    FileText &fi = doc.file_info();
    auto *eol = new Fl_Choice(lx, 192, 200, 26, _("Line endings:"));
    eol->add(_("Unix (LF)"));
    eol->add(_("Windows (CR LF)"));
    eol->add(_("Classic Mac (CR)"));
    eol->value(fi.eol == "crlf" ? 1 : fi.eol == "cr" ? 2 : 0);
    auto *enc = new Fl_Choice(lx, 226, 200, 26, _("Encoding:"));
    enc->add("UTF-8");
    enc->add(_("UTF-8 with BOM"));
    enc->add(_("Windows-1252 (Latin-1)"));
    enc->value(fi.encoding == "WINDOWS-1252" ? 2 : fi.bom ? 1 : 0);

    auto *convert = check(lx, 262, _("Convert the indentation now"), false);
    convert->tooltip(_("Change the leading tabs or spaces of every line to the setting above"));

    DialogButtons buttons;
    buttons.add(win.get(), W - 200, H - 40);
    win->end();
    if (!run_modal(win.get(), buttons.ok))
        return false;

    int lv = lang->value();
    if (lv == 0) {
        const LanguageDef *l = doc.path().empty() ? nullptr : app.languages().for_filename(doc.path());
        doc.set_language(l, false);
    } else if (lv == 1) {
        doc.set_language(nullptr, true);
    } else {
        doc.set_language(langs[size_t(lv - 2)].get(), true);
    }
    int tw = int(tabw->value());
    if (tw != current.tab_width)
        doc.tab_width = tw;
    if (bool(spaces->value()) != current.use_spaces)
        doc.use_spaces = bool(spaces->value());
    if (bool(autoind->value()) != auto_indent)
        doc.auto_indent = bool(autoind->value());

    std::string new_eol = eol->value() == 1 ? "crlf" : eol->value() == 2 ? "cr" : "lf";
    std::string new_enc = enc->value() == 2 ? "WINDOWS-1252" : "UTF-8";
    bool new_bom = enc->value() == 1;
    if (new_eol != fi.eol || new_enc != fi.encoding || new_bom != fi.bom) {
        fi.eol = new_eol;
        fi.encoding = new_enc;
        fi.bom = new_bom;
        doc.set_modified(true);  // saving now writes different bytes
    }
    if (convert->value()) {
        if (spaces->value())
            tabs_to_spaces(b, 0, 0, tw);
        else
            spaces_to_tabs(b, 0, 0, tw);
    }
    return true;
}

void show_build_commands_dialog(const LanguageDef *lang) {
    App &app = App::instance();
    const int W = 560, H = 330;
    auto win = std::make_unique<Fl_Double_Window>(W, H, _("Build Commands"));
    std::string title = _("Commands for ") + std::string(lang ? lang->name : _("files without a language"));
    auto *head = new Fl_Box(20, 10, W - 40, 24);
    head->copy_label(title.c_str());
    head->labelfont(FL_BOLD);
    head->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
    auto *compile = new Fl_Input(110, 44, W - 130, 26, _("Compile (F9):"));
    compile->value(app.build_command(lang, "compile").c_str());
    auto *debug = new Fl_Input(110, 76, W - 130, 26, _("Debug:"));
    debug->value(app.build_command(lang, "debug").c_str());
    auto *exec = new Fl_Input(110, 108, W - 130, 26, _("Execute (F5):"));
    exec->value(app.build_command(lang, "execute").c_str());
    auto *help = new Fl_Box(20, 144, W - 40, 120,
                            _("Commands run in the folder of the file, which is saved first.\n"
                            "%f file name   %p full path   %d folder   %n name without extension\n"
                            "%1 %2 %3 as in Glimmer (folder, file name, name without extension)\n"
                            "Start a command with %term% to run it in the terminal of the panel\n"
                            "(or in the terminal set in Preferences). Other commands show their\n"
                            "output in the output panel, where errors can be clicked."));
    help->labelsize(12);
    help->align(FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_INSIDE);
    bool reset = false;
    auto *reset_b = new Fl_Button(20, H - 40, 140, 28, _("Restore Defaults"));
    reset_b->callback([](Fl_Widget *b, void *d) {
        *static_cast<bool *>(d) = true;
        b->window()->hide();
    }, &reset);
    DialogButtons buttons;
    buttons.add(win.get(), W - 200, H - 40, _("Save"));
    win->end();
    run_modal(win.get(), buttons.ok);
    if (reset) {
        if (lang) {
            app.set_build_command(lang, "compile", lang->compile);
            app.set_build_command(lang, "debug", lang->debug);
            app.set_build_command(lang, "execute", lang->execute);
        } else {
            app.set_build_command(nullptr, "compile", "make");
            app.set_build_command(nullptr, "debug", "");
            app.set_build_command(nullptr, "execute", "");
        }
        return;
    }
    if (!buttons.ok)
        return;
    app.set_build_command(lang, "compile", compile->value());
    app.set_build_command(lang, "debug", debug->value());
    app.set_build_command(lang, "execute", exec->value());
}

}  // namespace glimmer
