// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// _() for the menu library. It is used by programs with a text domain of their own, so its
// messages are looked up in the one of this component. Private header, included after the rest.
#pragma once

#include <libintl.h>

namespace edemenu {

inline const char *translate(const char *text) {
	static const bool bound = bindtextdomain("ede-menu-core", EDE_MENU_LOCALE_DIR) &&
	                          bind_textdomain_codeset("ede-menu-core", "UTF-8");
	return bound ? dgettext("ede-menu-core", text) : text;
}

}  // namespace edemenu

#undef _
#define _(s) edemenu::translate(s)
