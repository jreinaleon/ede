// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Translations for the games that do not use ede-core: _() looks the text up in the game's
// catalogue, N_() only marks a text of a static table for xgettext.

#pragma once

#include <clocale>
#include <libintl.h>

#define _(text) gettext(text)
#define N_(text) (text)

inline void ede_games_nls(const char *domain, const char *directory)
{
    std::setlocale(LC_ALL, "");
    bindtextdomain(domain, directory);
    bind_textdomain_codeset(domain, "UTF-8");
    textdomain(domain);
}
