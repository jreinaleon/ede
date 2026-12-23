// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Uses a font of the system (skipped without one) and temporary folders.

#include "fonts.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <unistd.h>

namespace fs = std::filesystem;

static int failed = 0;
#define CHECK(x) \
	do { \
		if (!(x)) { \
			std::printf("FAIL line %d: %s\n", __LINE__, #x); \
			failed++; \
		} \
	} while (0)

int main() {
	CHECK(fonts::printable("  a\n\tb \x01 c  ") == "a b c");
	CHECK(fonts::printable("a\xff" "b") == "a\uFFFD" "b");
	CHECK(fonts::printable("a\u202E" "b") == "ab");
	CHECK(fonts::printable("abcdef", 3) == "abc\u2026");

	const auto families = fonts::installed();
	fonts::Face sample;
	for (const auto &family : families)
		for (const auto &f : family.faces)
			if (sample.file.empty() && f.file.ends_with(".ttf") && fonts::covers(f, "Abc 123")) sample = f;
	if (sample.file.empty()) return failed ? 1 : 77;

	const auto faces = fonts::read_file(sample.file);
	CHECK(!faces.empty());
	CHECK(faces.front().family == sample.family);

	const auto d = fonts::details(sample);
	CHECK(d.glyphs > 0 && d.characters > 0 && d.size > 0 && !d.format.empty());
	CHECK(!fonts::covers(sample, "\U000E0001\U0010FFFD"));
	CHECK(!fonts::some_characters(sample, 5).empty());

	char pattern[] = "/tmp/ede-fonts-XXXXXX";
	CHECK(mkdtemp(pattern) != nullptr);
	const fs::path tmp = pattern;
	const fonts::UserDirs dirs{tmp / "data" / "fonts", tmp / "legacy"};

	std::ofstream(tmp / "bad.ttf") << "not a font";
	std::ofstream(tmp / "empty.ttf").flush();
	fs::path to;
	CHECK(fonts::read_file(tmp / "bad.ttf").empty());
	CHECK(fonts::read_file(tmp / "empty.ttf").empty());
	CHECK(fonts::read_file(tmp).empty());
	CHECK(fonts::install(tmp / "bad.ttf", dirs, to) == fonts::Result::NotAFont);

	CHECK(!fonts::is_users(sample.file, dirs));
	CHECK(fonts::remove(sample.file, dirs) == fonts::Result::Failed);
	CHECK(fs::exists(sample.file));

	CHECK(fonts::install(sample.file, dirs, to) == fonts::Result::Done);
	CHECK(fs::exists(to) && fonts::is_users(to, dirs));
	CHECK(fonts::install(sample.file, dirs, to) == fonts::Result::Done);  // the same again
	// another file with that name is never replaced
	const fs::path other = tmp / "other" ;
	fs::create_directories(other);
	fs::copy_file(sample.file, other / to.filename());
	std::ofstream(other / to.filename(), std::ios::app) << 'x';
	CHECK(fonts::install(other / to.filename(), dirs, to) == fonts::Result::Exists);

	// a way out of the folder is not followed
	CHECK(!fonts::is_users(dirs.install / ".." / ".." / "bad.ttf", dirs));
	fs::create_directory_symlink(other, dirs.install / "link");
	CHECK(!fonts::is_users(dirs.install / "link" / to.filename(), dirs));
	CHECK(fonts::remove(dirs.install / "link" / to.filename(), dirs) == fonts::Result::Failed);
	CHECK(fonts::remove(dirs.install, dirs) == fonts::Result::Failed);
	CHECK(fonts::remove(to, dirs) == fonts::Result::Done && !fs::exists(to));

	fs::remove_all(tmp);
	if (!failed) std::printf("all passed\n");
	return failed ? 1 : 0;
}
