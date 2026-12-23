// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// The core against the real diff, in a temporary folder.

#include <edelib/Child.h>
#include <edelib/LocalPath.h>

#include "diff.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <random>
#include <sys/stat.h>
#include <unistd.h>

using namespace ediff;

namespace {

int failures = 0;
std::string dir;

#define CHECK(x)                                                \
	do {                                                        \
		if (!(x)) {                                             \
			std::printf("line %d: failed: %s\n", __LINE__, #x); \
			failures++;                                         \
		}                                                       \
	} while (0)

std::string write_file(const std::string &name, const std::string &text) {
	const std::string path = dir + "/" + name;
	std::ofstream(path, std::ios::binary | std::ios::trunc) << text;
	return path;
}

int run(edelib::Child &child, const std::vector<std::string> &argv) {
	child.set_output_limit(MAX_OUTPUT);
	if (!child.start(argv)) return -1;
	while (!child.poll()) usleep(1000);
	return child.exit_code();
}

struct Result {
	int code = -1;
	bool ok = false;
	File a, b;
	std::vector<Row> rows;
	std::vector<Block> blocks;
};

Result compare(const std::string &a_text, const std::string &b_text, const Options &options = {}) {
	// names that look like options
	const std::string a = write_file("-a", a_text), b = write_file("-b b", b_text);
	Result r;
	CHECK(load(a, r.a) == LoadError::None && load(b, r.b) == LoadError::None);
	edelib::Child child;
	r.code = run(child, compare_command(options, a, b));
	std::vector<Hunk> hunks;
	r.ok = parse_hunks(child.output(), hunks) && align(r.a.lines.size(), r.b.lines.size(), hunks, r.rows, r.blocks);
	return r;
}

void test_compare() {
	Result r = compare("one\ntwo\nthree\n", "one\ntwo\nthree\n");
	CHECK(r.code == 0 && r.ok && r.rows.size() == 3 && r.blocks.empty());

	r = compare("one\ntwo\nthree\n", "one\n2\nthree\nfour\n");
	CHECK(r.code == 1 && r.ok && r.rows.size() == 4 && r.blocks.size() == 2);
	CHECK(r.rows[1].kind == Kind::Changed && r.rows[1].a == 1 && r.rows[1].b == 1);
	CHECK(r.rows[3].kind == Kind::Added && r.rows[3].a == -1 && r.rows[3].b == 3);

	r = compare("zero\none\ntwo\n", "one\ntwo\n");
	CHECK(r.ok && r.rows.size() == 3 && r.rows[0].kind == Kind::Removed && r.rows[0].b == -1);
	r = compare("one\n", "zero\none\n");
	CHECK(r.ok && r.rows[0].kind == Kind::Added && r.rows[1].a == 0 && r.rows[1].b == 1);
	r = compare("", "a\nb\n");
	CHECK(r.ok && r.rows.size() == 2 && r.blocks.size() == 1);
	r = compare("a\nb\n", "");
	CHECK(r.ok && r.rows.size() == 2 && r.rows[1].kind == Kind::Removed);
	// lines that look like the marks of diff
	r = compare("@@ -1 +1 @@\n-x\n", "@@ -9,9 +9,9 @@\n+y\n");
	CHECK(r.ok && r.rows.size() == 2);

	r = compare("Hello  World\n", "hello world\n");
	CHECK(r.blocks.size() == 1);
	r = compare("Hello  World\n", "hello world\n", {true, true});
	CHECK(r.code == 0 && r.ok && r.blocks.empty() && r.rows.size() == 1);

	r = compare("a\n", "a");
	CHECK(r.code == 1 && r.ok && r.blocks.size() == 1 && r.b.no_final_newline && !r.a.no_final_newline);
	r = compare("a\nb\n", "a\r\nb\r\n");
	CHECK(r.ok && r.b.crlf && !r.a.crlf && r.blocks.size() == 1);
}

// whatever the files, the rows hold every line once and the lines marked equal are equal
void test_random() {
	std::mt19937 random(1);
	for (int round = 0; round < 200; round++) {
		std::string text[2];
		for (auto &t : text)
			for (int i = static_cast<int>(random() % 30); i > 0; i--) t += std::string(1, "abc "[random() % 4]) + "\n";
		const Result r = compare(text[0], text[1]);
		CHECK(r.ok);
		long a = 0, b = 0;
		for (const Row &row : r.rows) {
			if (row.a >= 0) CHECK(row.a == a++);
			if (row.b >= 0) CHECK(row.b == b++);
			if (row.kind == Kind::Same) CHECK(r.a.lines[std::size_t(row.a)] == r.b.lines[std::size_t(row.b)]);
		}
		CHECK(a == long(r.a.lines.size()) && b == long(r.b.lines.size()));
	}
}

void test_hunks() {
	std::vector<Hunk> h;
	CHECK(parse_hunks("--- a\n+++ b\n@@ -3 +2,0 @@ text\n-x\n", h) && h.size() == 1);
	CHECK(h[0].a == 2 && h[0].a_count == 1 && h[0].b == 2 && h[0].b_count == 0);
	for (const char *bad : {"@@ -x +1 @@\n", "@@ -1 1 @@\n", "@@ -0 +1 @@\n", "@@ -1,99999999999 +1 @@\n", "@@ -1 +1"})
		CHECK(!parse_hunks(bad, h));
	std::vector<Row> rows;
	std::vector<Block> blocks;
	// hunks that don't fit the files
	CHECK(!align(3, 3, {{5, 1, 5, 1}}, rows, blocks));
	CHECK(!align(3, 3, {{1, 9, 1, 1}}, rows, blocks));
	CHECK(!align(3, 4, {}, rows, blocks));
}

void test_load() {
	File f;
	CHECK(load(dir + "/none", f) == LoadError::Missing);
	CHECK(load(dir, f) == LoadError::NotAFile);
	CHECK(mkfifo((dir + "/fifo").c_str(), 0600) == 0);
	CHECK(load(dir + "/fifo", f) == LoadError::NotAFile);
	CHECK(load("/dev/zero", f) == LoadError::NotAFile);
	CHECK(load(write_file("big", std::string(MAX_FILE + 1, 'x')), f) == LoadError::TooLarge);
	CHECK(load(write_file("bin", std::string("a\0b", 3)), f) == LoadError::None && f.binary && f.lines.empty());
}

void test_patch() {
	const std::string a = write_file("old", "a\nb\n"), b = write_file("new", "a\nc\n");
	edelib::Child child;
	CHECK(run(child, patch_command(a, b)) == 1);
	CHECK(child.output().find("\n-b\n+c\n") != std::string::npos);
	CHECK(run(child, patch_command(a, dir + "/none")) == 2 && !child.errors().empty());
}

void test_text() {
	CHECK(printable("a\tb\r") == "a       b");
	CHECK(printable("\x01\x7f") == "\xc2\xb7\xc2\xb7");
	CHECK(printable("\xf1") == "\xc3\xb1");          // Latin-1
	CHECK(printable("\xc3\xb1") == "\xc3\xb1");      // UTF-8
	CHECK(printable("\xc2\x9b") == "\xc2\xb7");      // a C1 control
	CHECK(printable("\xed\xa0\x80").find("\xed") == std::string::npos);
	CHECK(columns(printable(std::string(MAX_COLUMNS * 2, 'x'))) == MAX_COLUMNS);
	CHECK(columns("a\xc3\xb1") == 2);

	Span s = changed_span("abcdef", "abXYef");
	CHECK(s.begin == 2 && s.a_end == 4 && s.b_end == 4);
	s = changed_span("aaa", "aaaa");
	CHECK(s.begin == 3 && s.a_end == 3 && s.b_end == 4);
	s = changed_span("\xc3\xb1", "\xc3\xb2");  // never half a character
	CHECK(s.begin == 0 && s.a_end == 2 && s.b_end == 2);
	s = changed_span("\xc3\xa1x", "\xc4\xa1x");
	CHECK(s.begin == 0 && s.a_end == 2 && s.b_end == 2);
}

void test_local_path() {
	CHECK(edelib::local_path("/a b") == "/a b");
	CHECK(edelib::local_path("file:///tmp/a%20b%23.txt\r\nfile:///x") == "/tmp/a b#.txt");
	CHECK(edelib::local_path("file://host") == "");
}

}  // namespace

int main() {
	char name[] = "/tmp/ede-diff-test-XXXXXX";
	if (!mkdtemp(name)) return 1;
	dir = name;
	test_compare();
	test_random();
	test_hunks();
	test_load();
	test_patch();
	test_text();
	test_local_path();
	std::filesystem::remove_all(dir);
	if (failures) std::printf("%d checks failed\n", failures);
	return failures ? 1 : 0;
}
