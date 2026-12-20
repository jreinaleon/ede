// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Regular expressions for syntax highlighting.
//
// The patterns use the ECMAScript syntax produced by RegexConvert. With
// PCRE2 available (HAVE_PCRE2) they run on PCRE2 with its JIT compiler,
// which is many times faster than std::regex; otherwise std::regex is used.
// Copies share the compiled pattern.
#pragma once

#include <memory>
#include <stdexcept>
#include <string>

namespace glimmer {

class RegexError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

class Regex {
public:
    Regex();
    // Throws RegexError for an invalid pattern. "^" and "$" match at line
    // starts and ends.
    explicit Regex(const std::string &pattern, bool icase = false);

    bool valid() const { return impl_ != nullptr; }

    // First match in s at or after pos. The characters before pos are
    // seen by "\b" and lookbehinds. Returns false if there is none.
    bool search(const std::string &s, int pos, int &start, int &end) const;
    bool search(const std::string &s) const {
        int a, b;
        return search(s, 0, a, b);
    }

    // Name of the engine in use: "PCRE2 (JIT)", "PCRE2" or "std::regex".
    static const char *engine();

private:
    struct Impl;
    std::shared_ptr<Impl> impl_;
};

}  // namespace glimmer
