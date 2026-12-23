// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "diff.h"

#include <algorithm>
#include <cerrno>
#include <charconv>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace ediff {

LoadError load(const std::string &path, File &file) {
	file = File();
	// non blocking: opening a pipe would wait for a writer
	const int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NONBLOCK | O_NOCTTY);
	if (fd < 0) return errno == ENOENT ? LoadError::Missing : LoadError::Unreadable;
	struct stat st;
	LoadError error = LoadError::None;
	if (fstat(fd, &st) != 0)
		error = LoadError::Unreadable;
	else if (!S_ISREG(st.st_mode))
		error = LoadError::NotAFile;
	char buffer[65536];
	while (error == LoadError::None) {
		const ssize_t n = read(fd, buffer, sizeof(buffer));
		if (n == 0) break;
		if (n < 0) {
			if (errno != EINTR) error = LoadError::Unreadable;
			continue;
		}
		file.bytes.append(buffer, static_cast<std::size_t>(n));
		// counted as read: the size of a file of /proc says nothing
		if (file.bytes.size() > MAX_FILE) error = LoadError::TooLarge;
	}
	close(fd);
	if (error != LoadError::None) file = File();
	else split(file);
	return error;
}

void split(File &file) {
	file.lines.clear();
	file.crlf = file.no_final_newline = false;
	file.binary = file.bytes.find('\0') != std::string::npos;
	if (file.binary) return;
	const std::string &s = file.bytes;
	for (std::size_t pos = 0; pos < s.size();) {
		std::size_t end = s.find('\n', pos);
		if (end == std::string::npos) {
			end = s.size();
			file.no_final_newline = true;
		}
		if (end > pos && s[end - 1] == '\r') file.crlf = true;
		file.lines.emplace_back(s, pos, end - pos);
		pos = end + 1;
	}
}

std::vector<std::string> compare_command(const Options &options, const std::string &a, const std::string &b) {
	std::vector<std::string> argv = {"diff", "-a", "-U0"};
	if (options.ignore_space) argv.emplace_back("-w");
	if (options.ignore_case) argv.emplace_back("-i");
	argv.insert(argv.end(), {"--", a, b});
	return argv;
}

std::vector<std::string> patch_command(const std::string &a, const std::string &b) {
	return {"diff", "-a", "-u", "--", a, b};
}

namespace {

// "l" or "l,n" after the sign of a hunk header
bool range(std::string_view &text, char sign, std::size_t &start, std::size_t &count) {
	if (text.empty() || text.front() != sign) return false;
	text.remove_prefix(1);
	auto number = [&text](std::size_t &value) {
		const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
		if (error != std::errc() || value > MAX_FILE) return false;
		text.remove_prefix(static_cast<std::size_t>(end - text.data()));
		return true;
	};
	std::size_t line = 0;
	if (!number(line)) return false;
	count = 1;
	if (text.starts_with(',')) {
		text.remove_prefix(1);
		if (!number(count)) return false;
	}
	// with no lines, the number is that of the line before
	if (count > 0 && line == 0) return false;
	start = count > 0 ? line - 1 : line;
	return true;
}

}  // namespace

bool parse_hunks(std::string_view output, std::vector<Hunk> &hunks) {
	hunks.clear();
	for (std::size_t pos = 0; pos < output.size();) {
		std::size_t end = output.find('\n', pos);
		if (end == std::string_view::npos) end = output.size();
		std::string_view line = output.substr(pos, end - pos);
		pos = end + 1;
		if (!line.starts_with("@@ ")) continue;  // the lines of the files start with + - or a mark
		line.remove_prefix(3);
		Hunk h;
		if (!range(line, '-', h.a, h.a_count) || !line.starts_with(' ')) return false;
		line.remove_prefix(1);
		if (!range(line, '+', h.b, h.b_count) || !line.starts_with(" @@")) return false;
		hunks.push_back(h);
	}
	return true;
}

bool align(std::size_t a_lines, std::size_t b_lines, const std::vector<Hunk> &hunks, std::vector<Row> &rows,
           std::vector<Block> &blocks) {
	rows.clear();
	blocks.clear();
	std::size_t a = 0, b = 0;
	auto same_until = [&](std::size_t a_end, std::size_t b_end) {
		if (a_end < a || b_end < b || a_end > a_lines || b_end > b_lines || a_end - a != b_end - b) return false;
		for (; a < a_end; a++, b++) rows.push_back({static_cast<long>(a), static_cast<long>(b), Kind::Same});
		return true;
	};
	for (const Hunk &h : hunks) {
		if (!same_until(h.a, h.b) || h.a_count > a_lines - a || h.b_count > b_lines - b ||
		    (h.a_count == 0 && h.b_count == 0))
			return false;
		const std::size_t first = rows.size();
		for (std::size_t i = 0; i < std::max(h.a_count, h.b_count); i++) {
			Row row;
			if (i < h.a_count) row.a = static_cast<long>(a + i);
			if (i < h.b_count) row.b = static_cast<long>(b + i);
			row.kind = row.a < 0 ? Kind::Added : row.b < 0 ? Kind::Removed : Kind::Changed;
			rows.push_back(row);
		}
		a += h.a_count;
		b += h.b_count;
		blocks.push_back({first, rows.size() - 1});
	}
	return same_until(a_lines, b_lines);
}

namespace {

// bytes of the valid UTF-8 character at the start of `s`, 0 if there is none
std::size_t utf8_length(std::string_view s) {
	const auto byte = [&s](std::size_t i) { return static_cast<unsigned char>(s[i]); };
	const unsigned char c = byte(0);
	if (c < 0x80) return 1;
	const std::size_t n = c >= 0xc2 && c <= 0xdf ? 2 : (c & 0xf0) == 0xe0 ? 3 : c >= 0xf0 && c <= 0xf4 ? 4 : 0;
	if (n == 0 || s.size() < n) return 0;
	for (std::size_t i = 1; i < n; i++)
		if ((byte(i) & 0xc0) != 0x80) return 0;
	// overlong forms, surrogates and past the last character
	if ((c == 0xe0 && byte(1) < 0xa0) || (c == 0xed && byte(1) > 0x9f) || (c == 0xf0 && byte(1) < 0x90) ||
	    (c == 0xf4 && byte(1) > 0x8f))
		return 0;
	return n;
}

bool continuation(char c) { return (static_cast<unsigned char>(c) & 0xc0) == 0x80; }

}  // namespace

std::string printable(std::string_view line) {
	if (line.ends_with('\r')) line.remove_suffix(1);
	std::string out;
	std::size_t column = 0;
	for (std::size_t i = 0; i < line.size() && column < MAX_COLUMNS;) {
		const unsigned char c = static_cast<unsigned char>(line[i]);
		const std::size_t n = utf8_length(line.substr(i));
		if (c == '\t') {
			do {
				out += ' ';
				column++;
			} while (column % 8 != 0 && column < MAX_COLUMNS);
			i++;
			continue;
		}
		// C0 and C1 controls and DEL
		if (c < 0x20 || c == 0x7f || (n == 2 && c == 0xc2 && static_cast<unsigned char>(line[i + 1]) < 0xa0))
			out += "\xc2\xb7";
		else if (n == 0) {  // Latin-1
			if (c < 0xa0) out += "\xc2\xb7";
			else {
				out += static_cast<char>(0xc0 | (c >> 6));
				out += static_cast<char>(0x80 | (c & 0x3f));
			}
		} else
			out.append(line.substr(i, n));
		i += n == 0 ? 1 : n;
		column++;
	}
	return out;
}

std::size_t columns(std::string_view utf8) {
	return static_cast<std::size_t>(std::count_if(utf8.begin(), utf8.end(), [](char c) { return !continuation(c); }));
}

Span changed_span(std::string_view a, std::string_view b) {
	const std::size_t shortest = std::min(a.size(), b.size());
	std::size_t begin = 0;
	while (begin < shortest && a[begin] == b[begin]) begin++;
	while (begin > 0 && ((begin < a.size() && continuation(a[begin])) || (begin < b.size() && continuation(b[begin]))))
		begin--;
	std::size_t tail = 0;
	while (tail < shortest - begin && a[a.size() - 1 - tail] == b[b.size() - 1 - tail]) tail++;
	while (tail > 0 && continuation(a[a.size() - tail])) tail--;
	return {begin, a.size() - tail, b.size() - tail};
}

}  // namespace ediff
