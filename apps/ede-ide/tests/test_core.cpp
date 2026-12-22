// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Tests of the core library and of the highlighting with the languages of ede-ide (no windows).

#include "check.h"

#include "BuildCommand.h"
#include "Highlighter.h"
#include "IniFile.h"
#include "InsertText.h"
#include "Language.h"
#include "TextOps.h"

#include <FL/Fl_Text_Buffer.H>

#include <cstdlib>
#include <random>

using namespace glimmer;

namespace {

std::string lang_dir() {
    const char *d = std::getenv("EDE_IDE_TEST_LANG_DIR");
    return d ? d : "";
}

const LanguageManager &langs() {
    static LanguageManager m;
    static bool loaded = false;
    if (!loaded) {
        m.load_directories({lang_dir()});
        loaded = true;
    }
    return m;
}

std::string text_of(Fl_Text_Buffer &b) { return buffer_text(&b, 0, b.length()); }

// Base styles as letters: '.' default, 'c' comment, 's' string, 'k'
// keyword, other styles their index as a digit or letter.
std::string styles_of(Fl_Text_Buffer &style) {
    std::string out;
    for (int i = 0; i < style.length(); i++) {
        Style s = style_base(char(style.byte_at(i)));
        switch (s) {
        case Style::Default: out += '.'; break;
        case Style::Comment: out += 'c'; break;
        case Style::String: out += 's'; break;
        case Style::Keyword: out += 'k'; break;
        case Style::DataType: out += 't'; break;
        case Style::Preprocessor: out += 'p'; break;
        case Style::Decimal: out += 'n'; break;
        default: out += '*';
        }
    }
    return out;
}

}  // namespace

TEST(languages_load) {
    const auto &m = langs();
    CHECK(m.languages().size() >= 28);
    for (const auto &e : m.errors())
        std::cerr << "  language warning: " << e << "\n";
    CHECK(m.errors().empty());
    const LanguageDef *c = m.for_filename("/tmp/x/main.c");
    CHECK(c && c->id == "c");
    const LanguageDef *cpp = m.for_filename("foo.cpp");
    CHECK(cpp && cpp->id == "cpp");
    const LanguageDef *mk = m.for_filename("/src/Makefile");
    CHECK(mk && mk->id == "make");
    const LanguageDef *py = m.for_filename("tool.PY");
    CHECK(py && py->id == "python");
    CHECK(m.for_filename("README") == nullptr);
}

TEST(highlight_c) {
    const LanguageDef *c = langs().by_id("c");
    CHECK(c != nullptr);
    if (!c)
        return;
    Fl_Text_Buffer text, style;
    text.text("int x; /* a\nb */ if \"s\" // e\n");
    Highlighter h(&text, &style);
    text.add_modify_callback(
        [](int pos, int ins, int del, int, const char *dt, void *d) {
            static_cast<Highlighter *>(d)->text_modified(pos, ins, del, dt);
        },
        &h);
    h.set_language(c);
    h.run_all();
    CHECK_EQ(style.length(), text.length());
    std::string st = styles_of(style);
    // "int" type, comment over two lines, keyword, string, line comment.
    CHECK_EQ(st.substr(0, 3), std::string("ttt"));
    CHECK_EQ(st.substr(7, 4), std::string("cccc"));   // "/* a"
    CHECK_EQ(st.substr(12, 4), std::string("cccc"));  // "b */"
    CHECK_EQ(st.substr(17, 2), std::string("kk"));    // "if"
    CHECK_EQ(st.substr(20, 3), std::string("sss"));   // "\"s\""

    // Opening a comment on the first line restyles the following lines.
    text.insert(0, "/* ");
    h.run_all();
    std::string st2 = styles_of(style);
    CHECK_EQ(st2.substr(0, 10), std::string("cccccccccc"));
    text.remove(0, 3);
    h.run_all();
    CHECK_EQ(styles_of(style), st);
}

// Random edits must give the same styles as highlighting from scratch.
TEST(highlight_incremental_random) {
    const LanguageDef *c = langs().by_id("c");
    if (!c)
        return;
    Fl_Text_Buffer text, style;
    text.text("int main() {\n  /* x */\n  return 0; // y\n}\n\"str\"\n");
    Highlighter h(&text, &style);
    text.add_modify_callback(
        [](int pos, int ins, int del, int, const char *dt, void *d) {
            static_cast<Highlighter *>(d)->text_modified(pos, ins, del, dt);
        },
        &h);
    h.set_language(c);
    h.run_all();
    std::mt19937 rng(42);
    const char *pieces[] = {"/*", "*/", "\n", "\"", "if ", "x", "//", " 12 "};
    for (int i = 0; i < 300; i++) {
        int len = text.length();
        if (rng() % 3 == 0 && len > 0) {
            int a = int(rng() % len);
            int b = std::min(len, a + int(rng() % 4) + 1);
            text.remove(a, b);
        } else {
            int a = len ? int(rng() % (len + 1)) : 0;
            text.insert(a, pieces[rng() % 8]);
        }
        h.run(int(rng() % 3) + 1);  // partial work in between
        if (i % 10 == 0) {
            h.run_all();
            Fl_Text_Buffer t2, s2;
            t2.text(text_of(text).c_str());
            Highlighter h2(&t2, &s2);
            h2.set_language(c);
            h2.run_all();
            CHECK_EQ(styles_of(style), styles_of(s2));
        }
    }
}

TEST(ini) {
    IniFile ini;
    ini.parse("# comment\n[a]\nx=1\ny = two words \n\n[b]\nz=true\n");
    CHECK_EQ(ini.get("a", "y"), std::string("two words"));
    CHECK_EQ(ini.get_int("a", "x", 0), 1);
    CHECK(ini.get_bool("b", "z", false));
    ini.set("a", "w", "new");
    ini.set("c", "k", "v");
    ini.remove_key("a", "x");
    std::string out = ini.to_string();
    CHECK(out.find("# comment") != std::string::npos);
    IniFile again;
    again.parse(out);
    CHECK_EQ(again.get("a", "w"), std::string("new"));
    CHECK_EQ(again.get("c", "k"), std::string("v"));
    CHECK(!again.has("a", "x"));
}

TEST(build_command) {
    bool term = false;
    std::string c = expand_command("gcc \"%f\" -o \"%n\" %%", "/src/dir/main.c", term);
    CHECK_EQ(c, std::string("gcc \"main.c\" -o \"main\" %"));
    CHECK(!term);
    c = expand_command("%term% %1/%3", "/a/b.py", term);
    CHECK(term);
    CHECK_EQ(c, std::string("/a/b"));
    CHECK_EQ(shell_quote("it's"), std::string("'it'\\''s'"));
    CHECK(wrap_in_terminal("foot", "", "make").rfind("foot sh -c '", 0) == 0);
    CHECK(wrap_in_terminal("xterm", "-e", "make").rfind("xterm -e sh -c '", 0) == 0);

    auto l = parse_output_line("src/main.c:12:5: error: expected ';'");
    CHECK(l && l->file == "src/main.c" && l->line == 12 && l->column == 5 && l->is_error);
    l = parse_output_line("main.c:3: warning: unused");
    CHECK(l && l->line == 3 && l->is_warning);
    l = parse_output_line("  File \"t.py\", line 7, in <module>");
    CHECK(l && l->file == "t.py" && l->line == 7);
    l = parse_output_line("In file included from a.h:2,");
    CHECK(l && l->file == "a.h" && l->line == 2);
    CHECK(!parse_output_line("make: *** [Makefile:3: all] Error 1"));
    CHECK(!parse_output_line("plain text"));
}

TEST(insert_text) {
    std::string g = text_license_notice(License::GPL, CommentStyle::Auto, "#", "");
    CHECK(g.rfind("# This program is free software", 0) == 0);
    std::string c = text_license_notice(License::LGPL, CommentStyle::Auto, "//", "/*");
    CHECK(c.rfind("/*\n * This library", 0) == 0);
    CHECK(c.find(" */\n") != std::string::npos);
    CHECK_EQ(text_color(255, 0, 16), std::string("#ff0010"));
    std::string cl = text_changelog_entry("Jose", "j@x");
    CHECK(cl.find("  Jose  <j@x>\n\n\t* ") != std::string::npos);
}

int main(int argc, char **argv) { return check::run_all(argc, argv); }
