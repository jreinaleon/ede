// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Bookmarks and history: the user's data, kept as plain text, one "address<TAB>title"
// (bookmarks) or "seconds<TAB>address<TAB>title" (history) per line.
#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace web {

struct Entry {
	long long time = 0;  // seconds since 1970; 0 in bookmarks
	std::string uri;
	std::string title;
};

class Bookmarks {
public:
	explicit Bookmarks(std::filesystem::path file);
	const std::vector<Entry> &all() const { return entries_; }
	bool has(const std::string &uri) const;
	// add or retitle; false if the address is not fit or the file cannot be written
	bool add(const std::string &uri, const std::string &title);
	bool remove(const std::string &uri);

private:
	bool save() const;
	std::filesystem::path file_;
	std::vector<Entry> entries_;
};

class History {
public:
	// limit: entries kept (0: no history at all)
	History(std::filesystem::path file, std::size_t limit);
	// newest last
	const std::vector<Entry> &all() const { return entries_; }
	void visit(const std::string &uri, const std::string &title, long long now);
	void set_limit(std::size_t limit);
	void clear();
	bool save() const;
	// addresses that contain text, most recently visited first, without repeats
	std::vector<Entry> matching(const std::string &text, std::size_t count) const;

private:
	void trim();
	std::filesystem::path file_;
	std::size_t limit_;
	std::vector<Entry> entries_;
};

}  // namespace web
