// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// _() for the libraries and edesheet-eval. The libraries are used by programs with a text domain
// of their own, so the messages are looked up in the one of this component. Private header.
#ifndef EDE_OFFICE_TR_H
#define EDE_OFFICE_TR_H

#include <libintl.h>

namespace ede {

inline const char *translate(const char *text) {
  static const bool bound = bindtextdomain("ede-office-core", EDE_OFFICE_LOCALE_DIR) &&
                            bind_textdomain_codeset("ede-office-core", "UTF-8");
  return bound ? dgettext("ede-office-core", text) : text;
}

} // namespace ede

#define _(s) ede::translate(s)

#endif
