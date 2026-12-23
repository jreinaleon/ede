// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "chars.h"

#include <pugixml.hpp>

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unordered_set>

namespace charmap {
namespace {

constexpr char32_t MAX_CP = 0x10FFFF;
constexpr char32_t FIRST_TONE = 0x1F3FB, LAST_TONE = 0x1F3FF, VS16 = 0xFE0F;

bool is_tone(char32_t cp) { return cp >= FIRST_TONE && cp <= LAST_TONE; }

std::string trimmed(const std::string &s) {
	const auto b = s.find_first_not_of(" \t\r\n");
	if (b == std::string::npos) return "";
	return s.substr(b, s.find_last_not_of(" \t\r\n") - b + 1);
}

std::vector<std::string> split(const std::string &line, char sep) {
	std::vector<std::string> out;
	std::size_t from = 0;
	for (;;) {
		const auto at = line.find(sep, from);
		out.push_back(trimmed(line.substr(from, at == std::string::npos ? at : at - from)));
		if (at == std::string::npos) return out;
		from = at + 1;
	}
}

bool parse_hex(const std::string &s, char32_t &cp) {
	std::uint32_t value = 0;
	const auto *end = s.data() + s.size();
	const auto r = std::from_chars(s.data(), end, value, 16);
	if (r.ec != std::errc() || r.ptr != end || value > MAX_CP) return false;
	cp = value;
	return true;
}

// without VS16, which CLDR leaves out and fonts do not need to be asked about
std::string bare(const std::string &ch) {
	std::string out;
	for (char32_t cp : code_points(ch))
		if (cp != VS16) out += utf8(cp);
	return out;
}

std::string tone_key(const std::string &ch) {
	std::string out;
	for (char32_t cp : code_points(ch))
		if (cp != VS16 && !is_tone(cp)) out += utf8(cp);
	return out;
}

// controls, surrogates and private use have nothing to show
bool listed(const std::string &gc) { return gc != "Cc" && gc != "Cs" && gc != "Co"; }

}  // namespace

std::string utf8(char32_t cp) {
	std::string s;
	if (cp > MAX_CP || (cp >= 0xD800 && cp <= 0xDFFF)) cp = 0xFFFD;
	if (cp < 0x80) {
		s += static_cast<char>(cp);
	} else if (cp < 0x800) {
		s += static_cast<char>(0xC0 | (cp >> 6));
		s += static_cast<char>(0x80 | (cp & 0x3F));
	} else if (cp < 0x10000) {
		s += static_cast<char>(0xE0 | (cp >> 12));
		s += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
		s += static_cast<char>(0x80 | (cp & 0x3F));
	} else {
		s += static_cast<char>(0xF0 | (cp >> 18));
		s += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
		s += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
		s += static_cast<char>(0x80 | (cp & 0x3F));
	}
	return s;
}

std::u32string code_points(const std::string &text) {
	std::u32string out;
	for (std::size_t i = 0; i < text.size();) {
		const auto c = static_cast<unsigned char>(text[i]);
		int len = 0;
		char32_t cp = 0, min = 0;
		if (c < 0x80) {
			len = 1, cp = c;
		} else if ((c & 0xE0) == 0xC0) {
			len = 2, cp = c & 0x1F, min = 0x80;
		} else if ((c & 0xF0) == 0xE0) {
			len = 3, cp = c & 0x0F, min = 0x800;
		} else if ((c & 0xF8) == 0xF0) {
			len = 4, cp = c & 0x07, min = 0x10000;
		}
		bool ok = len > 0 && i + static_cast<std::size_t>(len) <= text.size();
		for (int k = 1; ok && k < len; k++) {
			const auto n = static_cast<unsigned char>(text[i + static_cast<std::size_t>(k)]);
			ok = (n & 0xC0) == 0x80;
			cp = (cp << 6) | (n & 0x3F);
		}
		if (!ok || cp < min || cp > MAX_CP || (cp >= 0xD800 && cp <= 0xDFFF)) {
			out += U'\uFFFD';
			i++;
			continue;
		}
		out += cp;
		i += static_cast<std::size_t>(len);
	}
	return out;
}

std::string code_text(const std::string &ch) {
	std::string out;
	for (char32_t cp : code_points(ch)) {
		char buf[16];
		std::snprintf(buf, sizeof(buf), "U+%04X", static_cast<unsigned>(cp));
		if (!out.empty()) out += ' ';
		out += buf;
	}
	return out;
}

std::string bytes_text(const std::string &ch) {
	std::string out;
	for (char c : ch) {
		char buf[4];
		std::snprintf(buf, sizeof(buf), "%02X", static_cast<unsigned char>(c));
		if (!out.empty()) out += ' ';
		out += buf;
	}
	return out;
}

std::string html_text(const std::string &ch) {
	std::string out;
	for (char32_t cp : code_points(ch)) {
		char buf[16];
		std::snprintf(buf, sizeof(buf), "&#x%X;", static_cast<unsigned>(cp));
		out += buf;
	}
	return out;
}

std::string fold(const std::string &text) {
	// the letters of U+00C0..U+00FF without their accents; a space keeps the character
	static const char latin[] = "aaaaaa ceeeeiiii nooooo ouuuuy  aaaaaa ceeeeiiii nooooo ouuuuy y";
	std::string out;
	for (std::size_t i = 0; i < text.size(); i++) {
		const auto c = static_cast<unsigned char>(text[i]);
		if (c == 0xC3 && i + 1 < text.size()) {
			const int n = static_cast<unsigned char>(text[i + 1]) - 0x80;
			if (n >= 0 && n < 64 && latin[n] != ' ') {
				out += latin[n];
				i++;
				continue;
			}
		}
		out += (c >= 'A' && c <= 'Z') ? static_cast<char>(c + 32) : static_cast<char>(c);
	}
	return out;
}

bool needs_glyph(char32_t cp) {
	return !(cp == 0x200D || (cp >= 0xFE00 && cp <= 0xFE0F) || (cp >= 0xE0000 && cp <= 0xE01EF));
}

bool drawable(const std::string &ch, const Filter &shown) {
	if (!shown) return true;
	for (char32_t cp : code_points(ch))
		if (needs_glyph(cp) && !shown(cp)) return false;
	return true;
}

bool Database::load(const std::string &unicode_dir, const std::string &cldr_dir,
                    const std::vector<std::string> &languages) {
	*this = Database();
	if (!load_unicode(unicode_dir + "/UnicodeData.txt")) return false;
	load_emoji(unicode_dir + "/emoji/emoji-test.txt");
	load_blocks(unicode_dir + "/Blocks.txt");
	// the preferred language is read last, so that it wins
	for (auto it = languages.rbegin(); it != languages.rend(); ++it) {
		// a language name, never a path
		if (it->empty() || it->find_first_of("/.") != std::string::npos) continue;
		load_cldr(cldr_dir + "/annotations/" + *it + ".xml");
		load_cldr(cldr_dir + "/annotationsDerived/" + *it + ".xml");
	}
	build_index();
	return true;
}

bool Database::load_unicode(const std::string &file) {
	std::ifstream in(file);
	std::string line;
	char32_t range_first = 0;
	while (std::getline(in, line)) {
		const auto f = split(line, ';');
		char32_t cp = 0;
		if (f.size() < 11 || !parse_hex(f[0], cp)) continue;
		const std::string &name = f[1], &gc = f[2];
		if (name.ends_with(", First>")) {
			range_first = cp;
		} else if (name.ends_with(", Last>")) {
			if (listed(gc)) ranges_.push_back({range_first, cp, name.substr(1, name.size() - 8), gc});
		} else if (listed(gc)) {
			chars_[cp] = {name, gc};
		}
	}
	return !chars_.empty();
}

void Database::load_blocks(const std::string &file) {
	std::ifstream in(file);
	std::string line;
	while (std::getline(in, line)) {
		if (line.empty() || line[0] == '#') continue;
		const auto semi = line.find(';');
		const auto dots = line.find("..");
		if (semi == std::string::npos || dots == std::string::npos || dots > semi) continue;
		Category c;
		if (!parse_hex(line.substr(0, dots), c.first) ||
		    !parse_hex(line.substr(dots + 2, semi - dots - 2), c.last) || c.last < c.first)
			continue;
		c.name = trimmed(line.substr(semi + 1));
		// surrogates and private use: no character in them
		if (!c.name.empty() && !items(c, {}).empty()) cats_.push_back(c);
	}
}

void Database::load_emoji(const std::string &file) {
	std::ifstream in(file);
	std::string line, group;
	while (std::getline(in, line)) {
		if (line.starts_with("# group:")) {
			group = trimmed(line.substr(8));
			continue;
		}
		if (line.empty() || line[0] == '#') continue;
		// "1F44D 1F3FD ; fully-qualified # <emoji> E1.0 thumbs up: medium skin tone"
		const auto semi = line.find(';');
		const auto hash = line.find('#');
		if (semi == std::string::npos || hash == std::string::npos || hash < semi) continue;
		if (trimmed(line.substr(semi + 1, hash - semi - 1)) != "fully-qualified") continue;
		std::istringstream codes(line.substr(0, semi));
		std::string code, ch;
		std::vector<int> tones;
		bool ok = true;
		while (codes >> code) {
			char32_t cp = 0;
			if (!(ok = parse_hex(code, cp))) break;
			if (is_tone(cp)) tones.push_back(static_cast<int>(cp - FIRST_TONE));
			ch += utf8(cp);
		}
		if (!ok || ch.empty()) continue;
		std::istringstream rest(line.substr(hash + 1));
		std::string picture, version, name;
		rest >> picture >> version;
		std::getline(rest, name);
		emoji_[ch] = trimmed(name);

		if (!tones.empty()) {
			// only the same tone for everybody in the picture
			if (std::ranges::all_of(tones, [&](int t) { return t == tones[0]; }))
				tones_[tone_key(ch)][static_cast<std::size_t>(tones[0])] = ch;
			continue;  // shown through the skin tone choice, not by itself
		}
		if (cats_.empty() || cats_.back().name != group) {
			Category c;
			c.name = group;
			c.emoji = true;
			cats_.push_back(c);
		}
		cats_.back().items.push_back(ch);
	}
}

void Database::load_cldr(const std::string &file) {
	pugi::xml_document doc;
	// the files have a DOCTYPE; pugixml does not follow it
	if (!doc.load_file(file.c_str())) return;
	std::unordered_set<std::string> seen;
	for (auto a : doc.child("ldml").child("annotations").children("annotation")) {
		const std::string ch = bare(a.attribute("cp").value());
		const std::string text = a.child_value();
		if (ch.empty() || text.empty() || text == "\u2191\u2191\u2191") continue;
		if (std::string_view(a.attribute("type").value()) == "tts")
			annotations_[ch].name = text;
		else
			annotations_[ch].keywords = text;
	}
}

void Database::build_index() {
	std::unordered_set<std::string> done;
	auto add = [&](const std::string &ch, const std::string &english) {
		if (!done.insert(bare(ch)).second) return;
		const Annotation *a = annotation(ch);
		const std::string local = a && !a->name.empty() ? a->name : english;
		std::string text = local + " | " + english;
		if (a) text += " | " + a->keywords;
		index_.push_back({ch, fold(local), fold(text)});
	};
	// emoji first, in the order of their groups, then the characters by code
	for (const auto &c : cats_)
		if (c.emoji)
			for (const auto &ch : c.items) add(ch, emoji_[ch]);
	for (const auto &[cp, c] : chars_) add(utf8(cp), c.name);
}

const Database::Range *Database::range_of(char32_t cp) const {
	for (const auto &r : ranges_)
		if (cp >= r.first && cp <= r.last) return &r;
	return nullptr;
}

const Database::Annotation *Database::annotation(const std::string &ch) const {
	const auto it = annotations_.find(bare(ch));
	return it == annotations_.end() ? nullptr : &it->second;
}

std::vector<std::string> Database::items(const Category &cat, const Filter &shown) const {
	std::vector<std::string> out;
	if (cat.emoji) {
		for (const auto &ch : cat.items)
			if (drawable(ch, shown)) out.push_back(ch);
		return out;
	}
	for (char32_t cp = cat.first; cp <= cat.last && cp <= MAX_CP; cp++) {
		if (!chars_.contains(cp) && !range_of(cp)) continue;
		if (shown && needs_glyph(cp) && !shown(cp)) continue;
		out.push_back(utf8(cp));
	}
	return out;
}

std::string Database::unicode_name(const std::string &ch) const {
	const auto e = emoji_.find(ch);
	const auto cps = code_points(ch);
	if (cps.size() != 1) return e == emoji_.end() ? "" : e->second;
	if (const auto it = chars_.find(cps[0]); it != chars_.end()) return it->second.name;
	if (const Range *r = range_of(cps[0])) return r->name + " " + code_text(ch);
	return "";
}

std::string Database::name(const std::string &ch) const {
	const Annotation *a = annotation(ch);
	return a && !a->name.empty() ? a->name : unicode_name(ch);
}

std::string Database::general_category(const std::string &ch) const {
	const auto cps = code_points(ch);
	if (cps.empty()) return "";
	if (const auto it = chars_.find(cps[0]); it != chars_.end()) return it->second.gc;
	const Range *r = range_of(cps[0]);
	return r ? r->gc : "";
}

std::string Database::toned(const std::string &ch, int tone) const {
	if (tone < 0 || tone >= TONES) return ch;
	const auto it = tones_.find(tone_key(ch));
	if (it == tones_.end() || it->second[static_cast<std::size_t>(tone)].empty()) return ch;
	return it->second[static_cast<std::size_t>(tone)];
}

std::vector<std::string> Database::search(const std::string &query, const Filter &shown,
                                          std::size_t limit) const {
	std::vector<std::string> out;
	const std::string q = trimmed(query);
	if (q.empty()) return out;
	std::unordered_set<std::string> found;
	auto add = [&](const std::string &ch) {
		if (out.size() < limit && found.insert(bare(ch)).second && drawable(ch, shown)) out.push_back(ch);
	};

	// a pasted character or emoji
	const auto cps = code_points(q);
	if (emoji_.contains(q) || (cps.size() == 1 && cps[0] >= 0x80 && !general_category(q).empty())) add(q);
	// a code: "U+00E9", "0xe9" or four to six hexadecimal digits
	std::string hex = q;
	const bool prefixed = hex.starts_with("U+") || hex.starts_with("u+") || hex.starts_with("0x");
	if (prefixed) hex.erase(0, 2);
	char32_t cp = 0;
	if ((prefixed || (hex.size() >= 4 && hex.size() <= 6)) && parse_hex(hex, cp) &&
	    !general_category(utf8(cp)).empty())
		add(utf8(cp));

	std::istringstream words(fold(q));
	std::vector<std::string> wanted;
	for (std::string w; words >> w;) wanted.push_back(w);
	const std::string whole = fold(q);
	// the name itself, then names that begin so, then the rest
	std::vector<const Indexed *> ranked[3];
	for (const auto &e : index_) {
		if (!std::ranges::all_of(wanted, [&](const std::string &w) { return e.text.find(w) != std::string::npos; }))
			continue;
		ranked[e.name == whole ? 0 : e.name.starts_with(whole) ? 1 : 2].push_back(&e);
	}
	for (const auto &list : ranked)
		for (const Indexed *e : list) add(e->ch);
	return out;
}

std::vector<std::string> read_recent(const std::string &file, std::size_t limit) {
	std::vector<std::string> out;
	std::ifstream in(file);
	// an emoji is at most some forty bytes: anything longer is not ours
	for (std::string line; out.size() < limit && std::getline(in, line);)
		if (!line.empty() && line.size() <= 64 && code_points(line).find(U'\uFFFD') == std::u32string::npos)
			out.push_back(line);
	return out;
}

bool write_recent(const std::string &file, const std::vector<std::string> &recent) {
	std::error_code ec;
	std::filesystem::create_directories(std::filesystem::path(file).parent_path(), ec);
	const std::string tmp = file + ".new";
	{
		std::ofstream out(tmp, std::ios::trunc);
		for (const auto &ch : recent) out << ch << '\n';
		if (!out.flush()) return false;
	}
	std::filesystem::rename(tmp, file, ec);
	return !ec;
}

void add_recent(std::vector<std::string> &recent, const std::string &ch, std::size_t limit) {
	std::erase(recent, ch);
	recent.insert(recent.begin(), ch);
	if (recent.size() > limit) recent.resize(limit);
}

}  // namespace charmap
