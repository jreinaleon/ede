// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Two text files and what `diff -u` says about them, as rows to show side by side. No window
// here, so all of it is tested by itself.

#ifndef EDE_DIFF_CORE_H
#define EDE_DIFF_CORE_H

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace ediff {

// Safeguards
constexpr std::size_t MAX_FILE = 16 * 1024 * 1024;
constexpr std::size_t MAX_OUTPUT = 40 * 1024 * 1024;  // of diff: both files and the marks
constexpr std::size_t MAX_COLUMNS = 2000;             // of a line shown

struct File {
	std::string bytes;               // as read
	std::vector<std::string> lines;  // without the line feed
	bool binary = false;             // has a NUL byte: no lines
	bool crlf = false;               // some line ends with CR LF
	bool no_final_newline = false;
};

enum class LoadError { None, Missing, NotAFile, TooLarge, Unreadable };

// Only a regular file is read: a pipe or a device could never end
LoadError load(const std::string &path, File &file);

void split(File &file);  // bytes -> the rest

struct Options {
	bool ignore_space = false;  // diff -w
	bool ignore_case = false;   // diff -i
};

// The command that says where the files differ (hunks without context)
std::vector<std::string> compare_command(const Options &options, const std::string &a, const std::string &b);

// The command that writes the patch from `a` to `b`, with nothing ignored
std::vector<std::string> patch_command(const std::string &a, const std::string &b);

struct Hunk {
	std::size_t a = 0, a_count = 0, b = 0, b_count = 0;  // the first line is 0
};

// The "@@ -l,n +l,n @@" lines of a unified diff. False if one of them makes no sense.
bool parse_hunks(std::string_view output, std::vector<Hunk> &hunks);

enum class Kind { Same, Changed, Removed, Added };

struct Row {
	long a = -1, b = -1;  // line of each file, -1: none on that side
	Kind kind = Kind::Same;
};

struct Block {
	std::size_t first = 0, last = 0;  // rows of one difference, both included
};

// The files as rows side by side. False if the hunks don't fit the files (one of them changed
// while it was being compared).
bool align(std::size_t a_lines, std::size_t b_lines, const std::vector<Hunk> &hunks, std::vector<Row> &rows,
           std::vector<Block> &blocks);

// A line ready to draw: valid UTF-8 (other bytes are taken as Latin-1), tabs expanded to
// columns of 8, control characters as dots, no CR at the end, at most MAX_COLUMNS characters
std::string printable(std::string_view line);

std::size_t columns(std::string_view utf8);  // characters of a printable line

// The part of two printable lines that differs: what remains after their common start and end
struct Span {
	std::size_t begin = 0, a_end = 0, b_end = 0;  // bytes, at character boundaries
};
Span changed_span(std::string_view a, std::string_view b);

}  // namespace ediff

#endif
