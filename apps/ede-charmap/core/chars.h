// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// The characters and emoji of Unicode, read from the files of the system (unicode-data and
// unicode-cldr-core). No window. A "character" is a UTF-8 string: an emoji may be several
// code points.

#pragma once

#include <array>
#include <cstddef>
#include <functional>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

namespace charmap {

constexpr int TONES = 5;  // U+1F3FB..U+1F3FF

struct Category {
	std::string name;                // of Unicode, in English
	bool emoji = false;              // a group of emoji, else a block
	char32_t first = 0, last = 0;    // of a block
	std::vector<std::string> items;  // of a group of emoji
};

// Whether a code point can be drawn; empty means all of them can
using Filter = std::function<bool(char32_t)>;

class Database {
public:
	// unicode_dir: UnicodeData.txt, Blocks.txt and emoji/emoji-test.txt. cldr_dir: annotations/
	// and annotationsDerived/. languages: CLDR names, the preferred one first ("es_ES", "es").
	// False without UnicodeData.txt; whatever else is missing only leaves its part out.
	bool load(const std::string &unicode_dir, const std::string &cldr_dir,
	          const std::vector<std::string> &languages);

	const std::vector<Category> &categories() const { return cats_; }
	std::vector<std::string> items(const Category &cat, const Filter &shown) const;

	// in the language of the user when CLDR has it, else the Unicode name
	std::string name(const std::string &ch) const;
	std::string unicode_name(const std::string &ch) const;
	// general category ("Lu", "Mn", "Zs"...) of the first code point, "" if not assigned
	std::string general_category(const std::string &ch) const;

	// the emoji with a skin tone (0..TONES-1), or ch itself if it has none
	std::string toned(const std::string &ch, int tone) const;

	// every word must be in a name or keyword; also "U+1F600", "1f600" or a pasted character
	std::vector<std::string> search(const std::string &query, const Filter &shown,
	                                std::size_t limit) const;

private:
	struct Char {
		std::string name, gc;
	};
	struct Range {
		char32_t first, last;
		std::string name, gc;
	};
	struct Annotation {
		std::string name, keywords;
	};
	struct Indexed {
		std::string ch, name, text;  // name and text are folded
	};

	bool load_unicode(const std::string &file);
	void load_blocks(const std::string &file);
	void load_emoji(const std::string &file);
	void load_cldr(const std::string &file);
	void build_index();
	const Range *range_of(char32_t cp) const;
	const Annotation *annotation(const std::string &ch) const;

	std::map<char32_t, Char> chars_;
	std::vector<Range> ranges_;
	std::vector<Category> cats_;
	std::unordered_map<std::string, std::string> emoji_;  // sequence -> English name
	std::unordered_map<std::string, std::array<std::string, TONES>> tones_;
	std::unordered_map<std::string, Annotation> annotations_;
	std::vector<Indexed> index_;
};

std::string utf8(char32_t cp);
std::u32string code_points(const std::string &text);  // invalid bytes give U+FFFD
std::string code_text(const std::string &ch);         // "U+1F44D U+1F3FD"
std::string bytes_text(const std::string &ch);        // "F0 9F 91 8D"
std::string html_text(const std::string &ch);         // "&#x1F44D;"
std::string fold(const std::string &text);            // lower case, no accents
// false for what only joins or selects (ZWJ, variation selectors, tags): no font needs it
bool needs_glyph(char32_t cp);
bool drawable(const std::string &ch, const Filter &shown);

// the recently used ones, newest first, in a file with one per line
std::vector<std::string> read_recent(const std::string &file, std::size_t limit);
bool write_recent(const std::string &file, const std::vector<std::string> &recent);
void add_recent(std::vector<std::string> &recent, const std::string &ch, std::size_t limit);

}  // namespace charmap
