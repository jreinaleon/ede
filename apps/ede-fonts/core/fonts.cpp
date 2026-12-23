// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "fonts.h"

#include <fontconfig/fontconfig.h>
#include <fontconfig/fcfreetype.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_FONT_FORMATS_H
#include FT_SFNT_NAMES_H
#include FT_TRUETYPE_IDS_H
#include FT_TRUETYPE_TABLES_H

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string_view>
#include <system_error>

namespace fonts {
namespace {

// the largest real fonts (CJK collections) are far below this
constexpr std::uintmax_t MAX_FILE = 512u * 1024 * 1024;
constexpr int MAX_FACES = 2000;

std::string text_of(FcPattern *p, const char *object) {
	FcChar8 *s = nullptr;
	if (FcPatternGetString(p, object, 0, &s) != FcResultMatch) return "";
	return reinterpret_cast<const char *>(s);
}

int number_of(FcPattern *p, const char *object, int fallback) {
	int n = 0;
	if (FcPatternGetInteger(p, object, 0, &n) == FcResultMatch) return n;
	double d = 0;
	if (FcPatternGetDouble(p, object, 0, &d) == FcResultMatch) return static_cast<int>(d);
	return fallback;
}

bool is_variable(FcPattern *p) {
	FcBool b = FcFalse;
	return FcPatternGetBool(p, FC_VARIABLE, 0, &b) == FcResultMatch && b;
}

Face face_of(FcPattern *p, const std::string &file) {
	Face f;
	f.family = text_of(p, FC_FAMILY);
	f.style = text_of(p, FC_STYLE);
	f.file = file;
	f.index = number_of(p, FC_INDEX, 0);
	f.weight = number_of(p, FC_WEIGHT, FC_WEIGHT_REGULAR);
	f.slant = number_of(p, FC_SLANT, FC_SLANT_ROMAN);
	f.width = number_of(p, FC_WIDTH, FC_WIDTH_NORMAL);
	return f;
}

// A variable font is listed as a whole and as each of its named styles: keep the styles,
// and the whole only for a file that has nothing else
std::vector<Face> without_wholes(std::vector<std::pair<Face, bool>> all) {
	std::set<std::string> with_styles;
	for (const auto &[face, variable] : all)
		if (!variable) with_styles.insert(face.file);
	std::vector<Face> out;
	for (auto &[face, variable] : all)
		if (!variable || !with_styles.contains(face.file)) out.push_back(std::move(face));
	return out;
}

// TrueType and OpenType only: Pango, and so every program of the desktop, cannot draw the
// others (Type 1, bitmap, WOFF)
bool usable(const std::string &file) {
	char magic[4] = {};
	std::ifstream in(file, std::ios::binary);
	if (!in.read(magic, 4)) return false;
	const std::string_view m(magic, 4);
	return m == std::string_view("\0\1\0\0", 4) || m == "OTTO" || m == "ttcf" || m == "true";
}

struct Library {
	FT_Library ft = nullptr;
	Library() { if (FT_Init_FreeType(&ft)) ft = nullptr; }
	~Library() { if (ft) FT_Done_FreeType(ft); }
};

struct OpenFace {
	Library lib;
	FT_Face ft = nullptr;
	explicit OpenFace(const Face &face) {
		if (lib.ft && FT_New_Face(lib.ft, face.file.c_str(), face.index, &ft)) ft = nullptr;
	}
	~OpenFace() { if (ft) FT_Done_Face(ft); }
};

void append_utf8(std::string &out, char32_t cp) {
	if (cp < 0x80) {
		out += static_cast<char>(cp);
	} else if (cp < 0x800) {
		out += static_cast<char>(0xC0 | (cp >> 6));
		out += static_cast<char>(0x80 | (cp & 0x3F));
	} else if (cp < 0x10000) {
		out += static_cast<char>(0xE0 | (cp >> 12));
		out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
		out += static_cast<char>(0x80 | (cp & 0x3F));
	} else {
		out += static_cast<char>(0xF0 | (cp >> 18));
		out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
		out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
		out += static_cast<char>(0x80 | (cp & 0x3F));
	}
}

// the next code point of a UTF-8 text; bytes that are not UTF-8 give U+FFFD
char32_t next(const std::string &s, std::size_t &i) {
	const auto c = static_cast<unsigned char>(s[i++]);
	if (c < 0x80) return c;
	int more = c >= 0xF0 && c <= 0xF4 ? 3 : c >= 0xE0 && c < 0xF0 ? 2 : c >= 0xC2 && c < 0xE0 ? 1 : 0;
	if (!more) return 0xFFFD;
	char32_t cp = c & (0x3F >> more);
	const char32_t least = more == 3 ? 0x10000 : more == 2 ? 0x800 : 0x80;
	for (; more; more--) {
		if (i >= s.size() || (static_cast<unsigned char>(s[i]) & 0xC0) != 0x80) return 0xFFFD;
		cp = (cp << 6) | (static_cast<unsigned char>(s[i++]) & 0x3F);
	}
	if (cp < least || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return 0xFFFD;
	return cp;
}

// an entry of the name table, English first
std::string sfnt_name(FT_Face face, unsigned id) {
	std::string best;
	int best_rank = 0;
	const unsigned count = FT_Get_Sfnt_Name_Count(face);
	for (unsigned i = 0; i < count; i++) {
		FT_SfntName n;
		if (FT_Get_Sfnt_Name(face, i, &n) || n.name_id != id) continue;
		// only the Unicode (UTF-16BE) entries
		if (n.platform_id != TT_PLATFORM_MICROSOFT && n.platform_id != TT_PLATFORM_APPLE_UNICODE) continue;
		const int rank = n.platform_id == TT_PLATFORM_MICROSOFT && n.language_id == TT_MS_LANGID_ENGLISH_UNITED_STATES ? 2 : 1;
		if (rank <= best_rank) continue;
		std::string out;
		for (unsigned k = 0; k + 1 < n.string_len && out.size() < 20000; k += 2) {
			char32_t cp = static_cast<char32_t>((n.string[k] << 8) | n.string[k + 1]);
			if (cp >= 0xD800 && cp <= 0xDBFF && k + 3 < n.string_len) {
				const char32_t low = static_cast<char32_t>((n.string[k + 2] << 8) | n.string[k + 3]);
				if (low >= 0xDC00 && low <= 0xDFFF) {
					cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
					k += 2;
				}
			}
			if (cp >= 0xD800 && cp <= 0xDFFF) cp = 0xFFFD;
			append_utf8(out, cp);
		}
		best = out;
		best_rank = rank;
	}
	return printable(best, 12000);
}

bool visible(char32_t cp) {
	return cp > 0x20 && !(cp >= 0x7F && cp <= 0xA0) && !(cp >= 0x300 && cp <= 0x36F) &&
	       !(cp >= 0x2000 && cp <= 0x200F) && !(cp >= 0x2028 && cp <= 0x202F) &&
	       !(cp >= 0xFE00 && cp <= 0xFE0F) && cp != 0xFEFF && !(cp >= 0xE0000 && cp <= 0xE01EF);
}

bool inside(const fs::path &file, const fs::path &dir) {
	if (dir.empty()) return false;
	std::error_code ec;
	// the folders are resolved, not the file itself: removing a link removes only the link
	const fs::path parent = fs::weakly_canonical(file.parent_path(), ec);
	if (ec) return false;
	const fs::path base = fs::weakly_canonical(dir, ec);
	if (ec) return false;
	const auto [b, p] = std::mismatch(base.begin(), base.end(), parent.begin(), parent.end());
	return b == base.end();
}

bool same_content(const fs::path &a, const fs::path &b) {
	std::error_code ec;
	if (fs::file_size(a, ec) != fs::file_size(b, ec) || ec) return false;
	std::ifstream x(a, std::ios::binary), y(b, std::ios::binary);
	return x && y &&
	       std::equal(std::istreambuf_iterator<char>(x), std::istreambuf_iterator<char>(),
	                  std::istreambuf_iterator<char>(y));
}

}  // namespace

std::string printable(const std::string &text, std::size_t max) {
	std::string out;
	for (std::size_t i = 0; i < text.size();) {
		char32_t cp = next(text, i);
		if (cp < 0x20 || (cp >= 0x7F && cp < 0xA0) || cp == 0x2028 || cp == 0x2029) cp = ' ';
		// marks that reorder text
		if ((cp >= 0x202A && cp <= 0x202E) || (cp >= 0x2066 && cp <= 0x2069)) continue;
		if (cp == ' ' && (out.empty() || out.back() == ' ')) continue;
		std::string c;
		append_utf8(c, cp);
		if (out.size() + c.size() > max) {
			out += "\u2026";
			break;
		}
		out += c;
	}
	while (!out.empty() && out.back() == ' ') out.pop_back();
	return out;
}

std::vector<Family> group(std::vector<Face> faces) {
	std::map<std::string, std::vector<Face>> by_name;
	for (auto &f : faces)
		if (!f.family.empty()) by_name[f.family].push_back(std::move(f));
	std::vector<Family> out;
	for (auto &[name, list] : by_name) {
		auto key = [](const Face &f) {
			const bool regular = f.weight == FC_WEIGHT_REGULAR && f.slant == FC_SLANT_ROMAN &&
			                     f.width == FC_WIDTH_NORMAL;
			return std::tuple(!regular, f.width != FC_WIDTH_NORMAL, f.width, f.weight, f.slant, f.style, f.file, f.index);
		};
		std::ranges::sort(list, {}, key);
		out.push_back({name, std::move(list)});
	}
	std::ranges::sort(out, [](const Family &a, const Family &b) {
		return FcStrCmpIgnoreCase(reinterpret_cast<const FcChar8 *>(a.name.c_str()),
		                          reinterpret_cast<const FcChar8 *>(b.name.c_str())) < 0;
	});
	return out;
}

std::vector<Family> installed() {
	FcPattern *pattern = FcPatternCreate();
	FcObjectSet *wanted = FcObjectSetBuild(FC_FAMILY, FC_STYLE, FC_FILE, FC_INDEX, FC_WEIGHT,
	                                       FC_SLANT, FC_WIDTH, FC_VARIABLE, nullptr);
	FcFontSet *set = FcFontList(nullptr, pattern, wanted);
	std::vector<std::pair<Face, bool>> all;
	for (int i = 0; set && i < set->nfont; i++) {
		const std::string file = text_of(set->fonts[i], FC_FILE);
		if (!file.empty() && usable(file)) all.emplace_back(face_of(set->fonts[i], file), is_variable(set->fonts[i]));
	}
	if (set) FcFontSetDestroy(set);
	FcObjectSetDestroy(wanted);
	FcPatternDestroy(pattern);
	return group(without_wholes(std::move(all)));
}

std::vector<Face> read_file(const fs::path &file) {
	std::error_code ec;
	if (!fs::is_regular_file(file, ec)) return {};
	const auto size = fs::file_size(file, ec);
	if (ec || size == 0 || size > MAX_FILE || !usable(file.string())) return {};

	std::vector<std::pair<Face, bool>> all;
	FcFontSet *set = FcFontSetCreate();
	FcFreeTypeQueryAll(reinterpret_cast<const FcChar8 *>(file.c_str()), static_cast<unsigned>(-1),
	                   nullptr, nullptr, set);
	for (int i = 0; i < set->nfont && i < MAX_FACES; i++)
		all.emplace_back(face_of(set->fonts[i], file.string()), is_variable(set->fonts[i]));
	FcFontSetDestroy(set);
	std::vector<Face> out = without_wholes(std::move(all));
	std::erase_if(out, [](const Face &f) { return f.family.empty(); });
	return out;
}

Details details(const Face &face) {
	Details d;
	std::error_code ec;
	d.size = fs::file_size(face.file, ec);
	if (ec) d.size = 0;
	OpenFace f(face);
	if (!f.ft) return d;
	const char *format = FT_Get_Font_Format(f.ft);
	d.format = format ? format : "";
	if (d.format == "CFF") d.format = "OpenType (CFF)";
	d.glyphs = f.ft->num_glyphs;
	d.scalable = FT_IS_SCALABLE(f.ft);
	d.fixed_width = FT_IS_FIXED_WIDTH(f.ft);
	d.color = FT_HAS_COLOR(f.ft);
	d.copyright = sfnt_name(f.ft, TT_NAME_ID_COPYRIGHT);
	d.version = sfnt_name(f.ft, TT_NAME_ID_VERSION_STRING);
	d.license = sfnt_name(f.ft, TT_NAME_ID_LICENSE);
	if (d.license.empty()) d.license = sfnt_name(f.ft, TT_NAME_ID_LICENSE_URL);
	d.designer = sfnt_name(f.ft, TT_NAME_ID_DESIGNER);
	d.vendor = sfnt_name(f.ft, TT_NAME_ID_MANUFACTURER);
	FT_UInt glyph = 0;
	for (FT_ULong c = FT_Get_First_Char(f.ft, &glyph); glyph; c = FT_Get_Next_Char(f.ft, c, &glyph))
		d.characters++;
	return d;
}

std::string some_characters(const Face &face, std::size_t max) {
	std::string out;
	OpenFace f(face);
	if (!f.ft) return out;
	std::size_t n = 0;
	FT_UInt glyph = 0;
	for (FT_ULong c = FT_Get_First_Char(f.ft, &glyph); glyph && n < max; c = FT_Get_Next_Char(f.ft, c, &glyph)) {
		if (!visible(static_cast<char32_t>(c)) || c > 0x10FFFF) continue;
		append_utf8(out, static_cast<char32_t>(c));
		out += ' ';
		n++;
	}
	return out;
}

bool covers(const Face &face, const std::string &text) {
	OpenFace f(face);
	if (!f.ft) return false;
	for (std::size_t i = 0; i < text.size();) {
		const char32_t cp = next(text, i);
		if (visible(cp) && !FT_Get_Char_Index(f.ft, cp)) return false;
	}
	return true;
}

std::string only_covered(const Face &face, const std::string &text) {
	std::string out;
	OpenFace f(face);
	if (!f.ft) return out;
	for (std::size_t i = 0; i < text.size();) {
		const char32_t cp = next(text, i);
		if (cp == '\n' || FT_Get_Char_Index(f.ft, cp)) append_utf8(out, cp);
	}
	return out;
}

bool is_users(const fs::path &file, const UserDirs &dirs) {
	return inside(file, dirs.install) || inside(file, dirs.legacy);
}

Result install(const fs::path &file, const UserDirs &dirs, fs::path &installed_as) {
	if (read_file(file).empty()) return Result::NotAFont;
	if (dirs.install.empty()) return Result::Failed;
	std::error_code ec;
	fs::create_directories(dirs.install, ec);
	if (ec) return Result::Failed;
	const fs::path to = dirs.install / file.filename();
	installed_as = to;
	if (fs::exists(fs::symlink_status(to, ec)))
		return same_content(file, to) ? Result::Done : Result::Exists;
	// copied under another name first, so that nobody reads half a font
	const fs::path part = dirs.install / ("." + file.filename().string() + ".part");
	fs::remove(part, ec);
	fs::copy_file(file, part, ec);
	if (!ec) fs::permissions(part, fs::perms::owner_read | fs::perms::owner_write | fs::perms::group_read | fs::perms::others_read, ec);
	if (!ec) fs::rename(part, to, ec);
	if (ec) {
		std::error_code ignored;
		fs::remove(part, ignored);
		return Result::Failed;
	}
	return Result::Done;
}

Result remove(const fs::path &file, const UserDirs &dirs) {
	std::error_code ec;
	if (!is_users(file, dirs) || fs::is_directory(file, ec)) return Result::Failed;
	return fs::remove(file, ec) && !ec ? Result::Done : Result::Failed;
}

}  // namespace fonts
