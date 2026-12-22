// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Tests of the text logic of the editor library (no windows needed).

#include "check.h"

#include "FileText.h"
#include "RegexConvert.h"
#include "Language.h"
#include "Search.h"
#include "TextOps.h"
#include "Xml.h"

#include <FL/Fl_Text_Buffer.H>

using namespace glimmer;

namespace {

std::string text_of(Fl_Text_Buffer &b) { return buffer_text(&b, 0, b.length()); }

}  // namespace

TEST(xml_basic) {
    std::string err;
    auto n = xml_parse("<?xml version='1.0'?><!-- c --><a x=\"1&amp;2\"><b>t&lt;&#65;&#x42;</b>"
                       "<b/><![CDATA[<raw>]]></a><second>ignored", &err);
    CHECK(n != nullptr);
    if (!n)
        return;
    CHECK_EQ(n->name, std::string("a"));
    CHECK_EQ(*n->attribute("x"), std::string("1&2"));
    CHECK_EQ(n->children_named("b").size(), size_t(2));
    CHECK_EQ(n->child_text("b"), std::string("t<AB"));
    CHECK_EQ(n->text, std::string("<raw>"));
    CHECK(xml_parse("<a><b></a>", &err) == nullptr);
    CHECK(err.find("line 1") != std::string::npos);
}

TEST(regex_convert) {
    CHECK_EQ(glimmer_regex_to_ecma("\\b\\(if\\|else\\)\\b"), std::string("\\b(if|else)\\b"));
    CHECK_EQ(glimmer_regex_to_ecma("(a)|{b}"), std::string("\\(a\\)\\|\\{b\\}"));
    CHECK_EQ(glimmer_regex_to_ecma("^#\\ *\\t*"), std::string("^# *\\t*"));
    CHECK_EQ(glimmer_regex_to_ecma("[a\\]"), std::string("[a\\\\]"));
    CHECK_EQ(glimmer_regex_to_ecma("\\(++\\|--\\)"), std::string("(\\++|--)"));
    CHECK_EQ(glimmer_regex_to_ecma("\\<w\\>"), std::string("\\bw\\b"));
    // Every converted expression must compile.
    Regex r = compile_glimmer_regex("\\(\\*\\|\\*\\*\\|->\\|++\\|+\\|||\\)");
    CHECK(r.search("a ++ b"));
    int a = 0, b = 0;
    CHECK(compile_glimmer_regex("\\bfoo").search("xfoo foo", 1, a, b));
    CHECK_EQ(a, 5);  // "\\b" sees the 'x' before the start position
}

TEST(textops_indent_comment) {
    Fl_Text_Buffer b;
    b.text("a\n  b\n\nc\n");
    int s = 0, e = b.length();
    IndentSettings is{4, true};
    indent_lines(&b, s, e, is);
    CHECK_EQ(text_of(b), std::string("    a\n      b\n\n    c\n"));
    b.undo();
    CHECK_EQ(text_of(b), std::string("a\n  b\n\nc\n"));
    s = 0; e = b.length();
    unindent_lines(&b, s, e, is);
    CHECK_EQ(text_of(b), std::string("a\nb\n\nc\n"));

    b.text("  x = 1;\n    y = 2;\n");
    s = 0; e = b.length();
    toggle_comment(&b, s, e, "//", "/*", "*/");
    CHECK_EQ(text_of(b), std::string("  // x = 1;\n  //   y = 2;\n"));
    s = 0; e = b.length();
    toggle_comment(&b, s, e, "//", "/*", "*/");
    CHECK_EQ(text_of(b), std::string("  x = 1;\n    y = 2;\n"));
    s = 0; e = 3;
    toggle_comment(&b, s, e, "", "/*", "*/");
    CHECK_EQ(text_of(b), std::string("  /* x = 1; */\n    y = 2;\n"));
    s = 0; e = 3;
    toggle_comment(&b, s, e, "", "/*", "*/");
    CHECK_EQ(text_of(b), std::string("  x = 1;\n    y = 2;\n"));
}

TEST(textops_lines) {
    Fl_Text_Buffer b;
    b.text("one\ntwo\nthree");
    delete_line(&b, 5);
    CHECK_EQ(text_of(b), std::string("one\nthree"));
    delete_line(&b, 6);
    CHECK_EQ(text_of(b), std::string("one"));
    b.text("hello world");
    delete_to_line_end(&b, 5);
    CHECK_EQ(text_of(b), std::string("hello"));
    delete_to_line_start(&b, 2);
    CHECK_EQ(text_of(b), std::string("llo"));
    b.text("foo_bar baz");
    int ws, we;
    word_at(&b, 3, ws, we);
    CHECK_EQ(ws, 0);
    CHECK_EQ(we, 7);
    word_at(&b, 11, ws, we);
    CHECK_EQ(ws, 8);
    b.text("   x");
    CHECK_EQ(smart_home(&b, 4), 3);
    CHECK_EQ(smart_home(&b, 3), 0);
}

TEST(textops_brackets_goto) {
    Fl_Text_Buffer b;
    b.text("f(a[1], {b})");
    CHECK_EQ(matching_bracket(&b, nullptr, 1), 11);
    CHECK_EQ(matching_bracket(&b, nullptr, 12), 1);  // just after ')'
    CHECK_EQ(matching_bracket(&b, nullptr, 3), 5);
    CHECK_EQ(matching_bracket(&b, nullptr, 0), -1);

    auto g = parse_goto("12", 5);
    CHECK(g && g->line == 12 && g->column == 1);
    g = parse_goto("12:7", 5);
    CHECK(g && g->line == 12 && g->column == 7);
    g = parse_goto("+3", 5);
    CHECK(g && g->line == 8);
    g = parse_goto("-10", 5);
    CHECK(g && g->line == 1);
    CHECK(!parse_goto("abc", 1));
    CHECK(!parse_goto("1:x", 1));

    b.text("ab\ncd\xc3\xa9\nf");
    CHECK_EQ(position_of(&b, 2, 1), 3);
    CHECK_EQ(position_of(&b, 2, 4), 7);   // after the 2-byte e with acute accent
    CHECK_EQ(position_of(&b, 2, 99), 7);  // clamped to the line end
    CHECK_EQ(position_of(&b, 9, 1), b.length());
}

TEST(textops_newline_indent) {
    IndentSettings is{4, true};
    std::optional<Regex> after = compile_glimmer_regex("[{:]\\s*$");
    CHECK_EQ(newline_indent("  if (x) {", is, after), std::string("\n      "));
    CHECK_EQ(newline_indent("\tfoo();", is, after), std::string("\n\t"));
    CHECK_EQ(newline_indent("x", is, std::nullopt), std::string("\n"));
}

TEST(textops_tabs_eol) {
    Fl_Text_Buffer b;
    b.text("\tx\n  \ty\n");
    tabs_to_spaces(&b, 0, 0, 4);
    CHECK_EQ(text_of(b), std::string("    x\n    y\n"));
    spaces_to_tabs(&b, 0, 0, 4);
    CHECK_EQ(text_of(b), std::string("\tx\n\ty\n"));
    CHECK_EQ(detect_eol("a\r\nb"), std::string("crlf"));
    CHECK_EQ(detect_eol("a\rb"), std::string("cr"));
    CHECK_EQ(convert_eol("a\r\nb\rc\n", "lf"), std::string("a\nb\nc\n"));
    CHECK_EQ(convert_eol("a\nb", "crlf"), std::string("a\r\nb"));
}

TEST(search) {
    Searcher s;
    SearchOptions o;
    CHECK(s.set_pattern("foo", o));
    std::string t = "Foo foo food";
    auto m = s.find(t, 0, true, false);
    CHECK_EQ(m.start, 0);
    m = s.find(t, 1, true, false);
    CHECK_EQ(m.start, 4);
    m = s.find(t, 12, false, false);
    CHECK_EQ(m.start, 8);
    o.match_case = true;
    o.whole_word = true;
    s.set_pattern("foo", o);
    m = s.find(t, 0, true, false);
    CHECK_EQ(m.start, 4);
    m = s.find(t, 5, true, true);  // wraps around
    CHECK_EQ(m.start, 4);
    o = {};
    o.regex = true;
    CHECK(s.set_pattern("(\\w+)@(\\w+)", o));
    std::string mail = "a@b c@d";
    int n = 0;
    CHECK_EQ(s.replace_all(mail, 0, int(mail.size()), "$2 at $1", n), std::string("b at a d at c"));
    CHECK_EQ(n, 2);
    CHECK(!s.set_pattern("(", o));
    o.regex = false;
    s.set_pattern("$1", o);
    CHECK_EQ(s.replace_all("x$1y", 0, 4, "$&", n), std::string("x$&y"));
    o.regex = true;
    s.set_pattern("^", o);  // empty matches are skipped
    CHECK(!s.find("abc", 0, true, true));
}

TEST(file_text) {
    std::string latin1 = "caf\xe9\r\nna\xefve\r\n";
    FileText ft = decode_file(latin1);
    CHECK_EQ(ft.encoding, std::string("WINDOWS-1252"));
    CHECK_EQ(ft.eol, std::string("crlf"));
    CHECK_EQ(ft.text, std::string("caf\xc3\xa9\nna\xc3\xafve\n"));
    int lost = 0;
    CHECK_EQ(encode_file(ft, lost), latin1);
    CHECK_EQ(lost, 0);
    ft.text += "\xe2\x82\xac\xe2\x98\x83";  // euro (in 1252) and a snowman (not)
    std::string enc = encode_file(ft, lost);
    CHECK_EQ(lost, 1);
    CHECK_EQ(enc.substr(enc.size() - 2), std::string("\x80?"));
    FileText u = decode_file("\xEF\xBB\xBFok\n");
    CHECK(u.bom);
    CHECK_EQ(u.text, std::string("ok\n"));
    CHECK_EQ(encode_file(u, lost), std::string("\xEF\xBB\xBFok\n"));
}

int main(int argc, char **argv) { return check::run_all(argc, argv); }
