// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// The notes on disk: one UTF-8 text file per note ("<id>.txt") in one directory. No window.

#pragma once

#include <cstddef>
#include <ctime>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace notes {

constexpr std::size_t MAX_SIZE = 1024 * 1024;  // of a note

struct Note {
	std::string id;
	std::string text;
	std::time_t changed = 0;
};

// The note being edited: its file and what that file held when last read or written
struct Draft {
	std::string id;
	std::optional<std::string> known;  // empty: not on disk yet
};

enum class Saved {
	Unchanged,  // nothing to do
	Written,
	Copied,   // another program changed the file: ours went to a new note
	Removed,  // an emptied note has no file
	Failed
};

class Store {
public:
	explicit Store(std::filesystem::path dir) : dir_(std::move(dir)) {}

	const std::filesystem::path &dir() const { return dir_; }

	// The notes, the last changed first. skipped: files too big, unreadable or not text.
	std::vector<Note> load(std::size_t *skipped = nullptr) const;
	std::optional<Note> read(const std::string &id) const;

	// An id no note has
	std::string new_id() const;

	// Writes atomically; only the user can read it
	bool write(const std::string &id, const std::string &text, std::string &error) const;
	bool remove(const std::string &id, std::string &error) const;

	Saved save(Draft &draft, const std::string &text, std::string &error) const;

private:
	std::filesystem::path path(const std::string &id) const { return dir_ / (id + ".txt"); }

	std::filesystem::path dir_;
};

// Valid UTF-8 with no NUL bytes
bool is_text(const std::string &s);
bool blank(const std::string &s);
// A file of at most MAX_SIZE that is text
std::optional<std::string> read_text(const std::filesystem::path &file);
// The first line with something, shortened; "" for a blank note
std::string title(const std::string &text);
// Every word of the query is in the text, whatever the case and the accents
bool matches(const std::string &text, const std::string &query);

}  // namespace notes
