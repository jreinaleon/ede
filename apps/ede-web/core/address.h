// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// What the user types in the address bar: an address, a file or words to search for.
#pragma once

#include <string>
#include <string_view>

namespace web {

// Text with %XX for every byte that is not unreserved (RFC 3986)
std::string percent_encode(std::string_view text);

// The URI to load for the typed text. search is the search address with one %s for the
// words (empty: no search, the text is taken as an address). Empty result: nothing to load.
std::string address_of(std::string_view typed, std::string_view search);

// True if a page may send the browser to this URI: web pages and the pages of the engine.
// A web page must not be able to open local files or start programs through us.
bool web_scheme(std::string_view uri);

}  // namespace web
