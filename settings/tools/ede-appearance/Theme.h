// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * Themes of ede-appearance: a folder with a theme.conf, installed in
 * <data dir>/ede/themes/<name>/. See ede-data, themes/README.md for the format.
 */

#ifndef EDE_APPEARANCE_THEME_H
#define EDE_APPEARANCE_THEME_H

#include <map>
#include <string>
#include <vector>

struct Theme {
	std::string id;      /* folder name */
	std::string name;    /* shown in the list; the id when the file has no Name */
	std::map<std::string, std::string> values;   /* "Group/Key" -> value */

	/* the value of "Group/Key", or an empty string */
	const std::string &get(const std::string &key) const;
};

/* parses the text of a theme.conf; returns false if it has no usable line */
bool theme_parse(const std::string &text, Theme &t);

/* "#rrggbb" -> r, g, b; false for anything else */
bool theme_parse_color(const std::string &s, unsigned char &r, unsigned char &g, unsigned char &b);

/*
 * Reads <dir>/<id>/theme.conf of every folder of the given theme directories. When an id is in
 * more than one directory, the first directory wins (put the user's one first). Sorted by name.
 */
std::vector<Theme> theme_find(const std::vector<std::string> &theme_dirs);

#endif
