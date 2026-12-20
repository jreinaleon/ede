// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: LGPL-2.0-or-later

/*
 * Fonts by name. The desktop keeps a font in the database as "face size" (a font number is
 * only valid in the process that listed the fonts); this turns it back into an FLTK font.
 */

#ifndef __EDELIB_FONTFIND_H__
#define __EDELIB_FONTFIND_H__

#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <string>

#include <FL/Fl.H>
#include <FL/Enumerations.H>

namespace edelib {

/*
 * Find the font of "face size" ("Sans 12"; without a size, 12): the face is compared with no
 * regard to case, plain before bold or italic. Returns false when no installed font has
 * that face, and leaves font and size untouched.
 */
inline bool font_find(const char *name, Fl_Font &font, int &size) {
	if(!name) return false;

	std::string s(name);
	size_t b = s.find_first_not_of(" \t"), e = s.find_last_not_of(" \t");
	if(b == std::string::npos) return false;
	s = s.substr(b, e - b + 1);

	int sz = 12;
	size_t sp = s.find_last_of(" \t");
	if(sp != std::string::npos && strspn(s.c_str() + sp + 1, "0123456789") == strlen(s.c_str() + sp + 1)
	   && s[sp + 1] != '\0') {
		sz = atoi(s.c_str() + sp + 1);
		s = s.substr(0, s.find_last_not_of(" \t", sp) + 1);
	}

	if(s.empty() || sz <= 0) return false;

	/* registers every installed font in FLTK's table; done once */
	static int count = Fl::set_fonts("-*");

	int found = -1;
	for(int i = 0; i < count; i++) {
		int attr = 0;
		const char *f = Fl::get_font_name((Fl_Font)i, &attr);
		if(f && strcasecmp(f, s.c_str()) == 0) {
			if(attr == 0) { found = i; break; }
			if(found < 0) found = i;
		}
	}

	if(found < 0) return false;

	font = (Fl_Font)found;
	size = sz;
	return true;
}

}

#endif
