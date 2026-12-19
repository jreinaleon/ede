/*
 * List of the fonts known to FLTK
 * Copyright (c) 2005-2026 edelib authors
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this library. If not, see <http://www.gnu.org/licenses/>.
 */

#include <string.h>
#include <ctype.h>
#include <algorithm>
#include <cstdlib>
#include <map>
#include <string>

#include <FL/Fl.H>
#include <FL/platform.H>

#include <edelib/FontCache.h>
#include <edelib/Debug.h>

namespace edelib {

struct FontCache_P {
	std::map<std::string, FontInfo> fonts;   /* sorted by lowercase name */
	int fltk_count;                          /* size of FLTK's font table after Fl::set_fonts() */
};

static std::string lowercase(std::string s) {
	std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)tolower(c); });
	return s;
}

static std::string trim(const std::string &s) {
	size_t b = s.find_first_not_of(" \t"), e = s.find_last_not_of(" \t");
	return (b == std::string::npos) ? std::string() : s.substr(b, e - b + 1);
}

/* splits "face size" into the lowercase face and the size (12 when missing) */
static bool parse_font(const char *font, std::string &face, int &size) {
	std::string f = trim(font ? font : "");
	if(f.empty()) return false;

	size_t sp = f.find_last_of(" \t");
	const char *num = (sp == std::string::npos) ? f.c_str() : f.c_str() + sp + 1;

	if(*num && strspn(num, "0123456789") == strlen(num)) {
		if(sp == std::string::npos) return false;   /* only a number */
		size = atoi(num);
		face = lowercase(trim(f.substr(0, sp)));
	} else {
		E_WARNING(E_STRLOC ": Missing font size; setting default to '12'\n");
		size = 12;
		face = lowercase(f);
	}

	return !face.empty();
}

static bool have_size(const FontInfo &fi, int sz) {
	return std::find(fi.sizes, fi.sizes + fi.nsizes, sz) != fi.sizes + fi.nsizes;
}

bool FontCache::load(void) {
	if(priv) return !priv->fonts.empty();

	priv = new FontCache_P;
	fl_open_display();

	/* registers every installed font in FLTK's font table */
	int count = Fl::set_fonts("-*");
	priv->fltk_count = count;
	for(int i = 0; i < count; i++) {
		int type = 0, *sizes = NULL;
		const char *name = Fl::get_font_name((Fl_Font)i, &type);
		if(!name) continue;

		int nsizes = Fl::get_font_sizes((Fl_Font)i, sizes);
		if(!nsizes) continue;

		FontInfo fi;
		strncpy(fi.face, Fl::get_font((Fl_Font)i), EDELIB_FONT_CACHE_FACE_LEN - 1);
		fi.face[EDELIB_FONT_CACHE_FACE_LEN - 1] = '\0';
		fi.type = type;

		/* a first size of 0 means a scalable font */
		if(sizes[0] == 0) {
			fi.nsizes = 64;
			for(int j = 0; j < fi.nsizes; j++) fi.sizes[j] = j + 1;
		} else {
			fi.nsizes = std::min(nsizes, 64);
			for(int j = 0; j < fi.nsizes; j++) fi.sizes[j] = sizes[j];
		}

		priv->fonts.emplace(lowercase(trim(name)), fi);
	}

	return !priv->fonts.empty();
}

void FontCache::clear(void) {
	delete priv;
	priv = NULL;
}

int FontCache::count(void) const {
	return priv ? (int)priv->fonts.size() : -1;
}

FontInfo *FontCache::find(const char *n, int &size) {
	E_RETURN_VAL_IF_FAIL(priv != NULL, NULL);

	std::string face;
	int sz;
	if(!parse_font(n, face, sz)) {
		E_WARNING(E_STRLOC ": Unable to parse '%s' as valid font name\n", n ? n : "");
		return NULL;
	}

	auto it = priv->fonts.find(face);
	if(it == priv->fonts.end()) return NULL;

	size = sz;
	return &it->second;
}

bool FontCache::find(const char *n, Fl_Font &font, int &font_size) {
	int sz = 0;
	FontInfo *fi = find(n, sz);
	E_RETURN_VAL_IF_FAIL(fi != NULL, false);

	if(!have_size(*fi, sz)) {
		E_WARNING(E_STRLOC ": font size '%i' not found\n", sz);
		return false;
	}

	/* load() put every font in FLTK's table; look up its index */
	for(int i = 0; i < priv->fltk_count; i++) {
		const char *f = Fl::get_font((Fl_Font)i);
		if(f && strncmp(f, fi->face, EDELIB_FONT_CACHE_FACE_LEN - 1) == 0) {
			font = (Fl_Font)i;
			font_size = sz;
			return true;
		}
	}

	return false;
}

void FontCache::for_each_font(void (*func) (const char *, FontInfo *, void *), void *data) {
	E_RETURN_IF_FAIL(priv != NULL);
	E_RETURN_IF_FAIL(func != NULL);

	for(auto &f : priv->fonts)
		func(f.first.c_str(), &f.second, data);
}

void FontCache::for_each_font_sorted(void (*func) (const char *, FontInfo *, void *), void *data) {
	/* the map is already sorted by name */
	for_each_font(func, data);
}

bool font_cache_find(const char *face, Fl_Font &f, int &s, Fl_Font df, int ds) {
	FontCache fc;

	if(fc.load() && fc.find(face, f, s))
		return true;

	f = df;
	s = ds;
	return false;
}

}
