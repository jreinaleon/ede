// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// The fonts of the system, what a font file holds, and adding or removing the user's own.

#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace fonts {

namespace fs = std::filesystem;

// one face: a style of a family, inside a file
struct Face {
	std::string family, style, file;
	int index = 0;  // inside the file (collections and variable instances)
	int weight = 0, slant = 0, width = 0;
};

struct Family {
	std::string name;
	std::vector<Face> faces;  // regular first, then by width, weight and slant
};

// text from a font made safe to show: valid UTF-8 without control characters
std::string printable(const std::string &text, std::size_t max = 600);

// the families fontconfig knows, by name
std::vector<Family> installed();

// the faces of one file; empty when it is not a font (or is too big to be one)
std::vector<Face> read_file(const fs::path &file);

// faces grouped as installed() does
std::vector<Family> group(std::vector<Face> faces);

struct Details {
	std::string format, version, copyright, license, designer, vendor;
	long glyphs = 0, characters = 0;
	bool scalable = false, fixed_width = false, color = false;
	std::uintmax_t size = 0;
};
Details details(const Face &face);

// the first `max` visible characters of the face, as UTF-8: for fonts with no Latin letters
std::string some_characters(const Face &face, std::size_t max);
// true when the face has a glyph for every character of the text (spaces aside)
bool covers(const Face &face, const std::string &text);

// the text without the characters the face has no glyph for
std::string only_covered(const Face &face, const std::string &text);

// where installed fonts go ($XDG_DATA_HOME/fonts), and the older ~/.fonts
struct UserDirs {
	fs::path install, legacy;
};

// true when the file is one the user can remove: inside a user font folder
bool is_users(const fs::path &file, const UserDirs &dirs);

enum class Result { Done, NotAFont, Exists, Failed };

// copies a font file into the user's fonts; never replaces a different file
Result install(const fs::path &file, const UserDirs &dirs, fs::path &installed_as);
// deletes a font file of the user; refuses anything else
Result remove(const fs::path &file, const UserDirs &dirs);

}  // namespace fonts
