// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "library.h"

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <fstream>
#include <set>
#include <system_error>
#include <unistd.h>

namespace web {
namespace {

// A line cannot hold tabs or line breaks: titles lose them, addresses with them are refused
std::string one_line(std::string s) {
	std::replace_if(s.begin(), s.end(), [](char c) { return c == '\t' || c == '\n' || c == '\r'; }, ' ');
	if (s.size() > 500) {
		std::size_t cut = 500;
		while (cut > 0 && (static_cast<unsigned char>(s[cut]) & 0xC0) == 0x80) cut--;  // whole characters
		s.resize(cut);
	}
	return s;
}

bool fit_address(const std::string &uri) {
	return !uri.empty() && uri.size() <= 8192 && uri.find_first_of("\t\n\r") == std::string::npos;
}

// Written to a new file and renamed over the old one, readable only by the user
bool write_file(const std::filesystem::path &file, const std::string &text) {
	std::error_code ec;
	std::filesystem::create_directories(file.parent_path(), ec);
	std::string name = file.string() + ".XXXXXX";
	const int fd = mkstemp(name.data());
	if (fd < 0) return false;
	std::size_t done = 0;
	while (done < text.size()) {
		const ssize_t n = write(fd, text.data() + done, text.size() - done);
		if (n <= 0) break;
		done += std::size_t(n);
	}
	const bool ok = close(fd) == 0 && done == text.size() && std::rename(name.c_str(), file.c_str()) == 0;
	if (!ok) unlink(name.c_str());
	return ok;
}

}  // namespace

Bookmarks::Bookmarks(std::filesystem::path file) : file_(std::move(file)) {
	std::ifstream in(file_);
	for (std::string line; std::getline(in, line);) {
		const std::size_t tab = line.find('\t');
		const std::string uri = line.substr(0, tab);
		if (fit_address(uri) && !has(uri))
			entries_.push_back({0, uri, tab == std::string::npos ? "" : one_line(line.substr(tab + 1))});
	}
}

bool Bookmarks::has(const std::string &uri) const {
	return std::any_of(entries_.begin(), entries_.end(), [&](const Entry &e) { return e.uri == uri; });
}

bool Bookmarks::add(const std::string &uri, const std::string &title) {
	if (!fit_address(uri)) return false;
	const auto at = std::find_if(entries_.begin(), entries_.end(), [&](const Entry &e) { return e.uri == uri; });
	if (at == entries_.end())
		entries_.push_back({0, uri, one_line(title)});
	else
		at->title = one_line(title);
	return save();
}

bool Bookmarks::remove(const std::string &uri) {
	if (std::erase_if(entries_, [&](const Entry &e) { return e.uri == uri; }) == 0) return false;
	return save();
}

bool Bookmarks::save() const {
	std::string text;
	for (const Entry &e : entries_) text += e.uri + '\t' + e.title + '\n';
	return write_file(file_, text);
}

History::History(std::filesystem::path file, std::size_t limit) : file_(std::move(file)), limit_(limit) {
	std::ifstream in(file_);
	for (std::string line; std::getline(in, line);) {
		const std::size_t a = line.find('\t');
		if (a == std::string::npos) continue;
		const std::size_t b = line.find('\t', a + 1);
		Entry e;
		if (std::from_chars(line.data(), line.data() + a, e.time).ptr != line.data() + a) continue;
		e.uri = line.substr(a + 1, b == std::string::npos ? std::string::npos : b - a - 1);
		if (b != std::string::npos) e.title = one_line(line.substr(b + 1));
		if (fit_address(e.uri)) entries_.push_back(std::move(e));
	}
	trim();
}

void History::trim() {
	if (entries_.size() > limit_) entries_.erase(entries_.begin(), entries_.end() - std::ptrdiff_t(limit_));
}

void History::visit(const std::string &uri, const std::string &title, long long now) {
	if (limit_ == 0 || !fit_address(uri) || uri.rfind("data:", 0) == 0 || uri.rfind("about:", 0) == 0) return;
	// a reload, or the title that arrives after the page: the same visit
	if (!entries_.empty() && entries_.back().uri == uri) {
		entries_.back().time = now;
		if (!title.empty()) entries_.back().title = one_line(title);
		return;
	}
	entries_.push_back({now, uri, one_line(title)});
	trim();
}

void History::set_limit(std::size_t limit) {
	limit_ = limit;
	trim();
}

void History::clear() { entries_.clear(); }

bool History::save() const {
	std::string text;
	for (const Entry &e : entries_) text += std::to_string(e.time) + '\t' + e.uri + '\t' + e.title + '\n';
	return write_file(file_, text);
}

std::vector<Entry> History::matching(const std::string &text, std::size_t count) const {
	std::vector<Entry> out;
	std::set<std::string> seen;
	for (auto it = entries_.rbegin(); it != entries_.rend() && out.size() < count; ++it) {
		if (it->uri.find(text) == std::string::npos && it->title.find(text) == std::string::npos) continue;
		if (seen.insert(it->uri).second) out.push_back(*it);
	}
	return out;
}

}  // namespace web
