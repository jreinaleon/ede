// SPDX-License-Identifier: GPL-2.0-or-later
// Translation helpers shared by all exBill sources.

#ifndef EXBILL_I18N_H
#define EXBILL_I18N_H

#include <libintl.h>
#include <cstddef>
#include <cstdio>

#define _(text) gettext(text)

// Formats a translated text. The format comes from the translation catalogue,
// so it is not a string literal here; the arguments are checked by the callers.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-nonliteral"
#pragma GCC diagnostic ignored "-Wformat-security"
template <typename... Args>
void format_into(char *buf, std::size_t size, const char *format, Args... args)
{
    std::snprintf(buf, size, format, args...);
}
#pragma GCC diagnostic pop

#endif
