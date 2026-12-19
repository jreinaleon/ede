/*
 *
 * List of the fonts known to FLTK
 * Copyright (c) 2005-2011 edelib authors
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

#ifndef __EDELIB_FONTCACHE_H__
#define __EDELIB_FONTCACHE_H__

#include "edelib-global.h"
#include <FL/Enumerations.H>

namespace edelib {

struct FontCache_P;

/**
 * \def EDELIB_FONT_CACHE_FACE_LEN
 * Maximum number of bytes allowed in font face name.
 */
#define EDELIB_FONT_CACHE_FACE_LEN 64

/**
 * \ingroup widgets
 * \class FontInfo
 * \brief Base structure for storing font information; used by FontCache
 *
 * One font as FLTK knows it; the key is the lowercase font name.
 */
struct EDELIB_API FontInfo {
	/** Face name with encoded style; usable only for FLTK. */
	char face[EDELIB_FONT_CACHE_FACE_LEN];
	/** All available sizes for this font. */
	int sizes[64];
	/** Actual number of sizes in <em>sizes</em> array. */
	int nsizes;
	/** Type of font; coresponds to FLTK nomenclature (FL_NORMAL, FL_BOLD, FL_ITALIC and FL_BOLD_ITALIC). */
	int type;
};

/**
 * \ingroup widgets
 * \class FontCache
 * \brief The fonts installed in the system, loaded from FLTK on demand
 *
 * It used to be a database on disk (filled by a separate tool) because listing X11 core
 * fonts was slow; with fontconfig/pango it is fast enough to do it in memory.
 */
class EDELIB_API FontCache {
private:
	FontCache_P *priv;
	E_DISABLE_CLASS_COPY(FontCache)
public:
	/** Constructor. */
	FontCache() : priv(NULL) {}

	/** Destructor. */
	~FontCache() { clear(); }

	/**
	 * Ask FLTK for the fonts installed in the system and keep their list in memory.
	 * Returns false if no fonts were found. Calling it again does nothing.
	 */
	bool load(void);

	/** Forget the loaded fonts. */
	void clear(void);

	/** Number of loaded fonts, or -1 if load() was not called. */
	int count(void) const;

	/**
	 * Find the font named as "face size" (e.g. "sans bold 12"), register it in FLTK when
	 * needed and return its FLTK index and size.
	 */
	bool find(const char *n, Fl_Font &font, int &size);

	/** Find the font named as "face size"; returns NULL if it does not exist. */
	FontInfo *find(const char *n, int &size);

	/** Call the function for every font, in no particular order. */
	void for_each_font(void (*) (const char *n, FontInfo *, void *), void *data = NULL);

	/** Call the function for every font, sorted by name. */
	void for_each_font_sorted(void (*) (const char *n, FontInfo *, void *), void *data = NULL);
};

/**
 * \ingroup widgets
 * Find the font named as "face size"; if it does not exist, set \e f and \e s to \e df and
 * \e ds and return false.
 */
EDELIB_API bool font_cache_find(const char *face, Fl_Font &f, int &s, Fl_Font df = FL_HELVETICA, int ds = 12);

}
#endif

