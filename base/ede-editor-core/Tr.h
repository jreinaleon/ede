// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// _() for the editor library. It is used by programs with a text domain of their own, so its
// messages are looked up in the one of this component. Private header.
#pragma once

#include <libintl.h>

namespace glimmer {

inline const char *translate(const char *text) {
    static const bool bound = bindtextdomain("ede-editor-core", EDE_EDITOR_LOCALE_DIR) &&
                              bind_textdomain_codeset("ede-editor-core", "UTF-8");
    return bound ? dgettext("ede-editor-core", text) : text;
}

}  // namespace glimmer

#define _(s) glimmer::translate(s)
