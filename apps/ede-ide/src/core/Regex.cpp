// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Tr.h"
#include "Regex.h"

#include "ede-ide-config.h"

#if HAVE_PCRE2
#define PCRE2_CODE_UNIT_WIDTH 8
#include <pcre2.h>
#else
#include <regex>
#endif

namespace glimmer {

#if HAVE_PCRE2

namespace {
bool g_jit_available = true;
}

struct Regex::Impl {
    pcre2_code *code = nullptr;
    pcre2_match_data *data = nullptr;
    bool jit = false;
    ~Impl() {
        if (data)
            pcre2_match_data_free(data);
        if (code)
            pcre2_code_free(code);
    }
};

Regex::Regex() = default;

Regex::Regex(const std::string &pattern, bool icase) {
    int err = 0;
    PCRE2_SIZE off = 0;
    uint32_t opts = PCRE2_MULTILINE | PCRE2_UTF | PCRE2_MATCH_INVALID_UTF;
    if (icase)
        opts |= PCRE2_CASELESS;
    pcre2_code *code = pcre2_compile(reinterpret_cast<PCRE2_SPTR>(pattern.data()), pattern.size(),
                                     opts, &err, &off, nullptr);
    if (!code) {
        PCRE2_UCHAR msg[256];
        pcre2_get_error_message(err, msg, sizeof msg);
        throw RegexError(std::string(reinterpret_cast<char *>(msg)) + _(" at offset ") +
                         std::to_string(off));
    }
    auto impl = std::make_shared<Impl>();
    impl->code = code;
    if (g_jit_available)
        impl->jit = pcre2_jit_compile(code, PCRE2_JIT_COMPLETE) == 0;
    impl->data = pcre2_match_data_create_from_pattern(code, nullptr);
    impl_ = std::move(impl);
}

bool Regex::search(const std::string &s, int pos, int &start, int &end) const {
    if (!impl_ || pos < 0 || pos > int(s.size()))
        return false;
    int rc = pcre2_match(impl_->code, reinterpret_cast<PCRE2_SPTR>(s.data()), s.size(),
                         PCRE2_SIZE(pos), 0, impl_->data, nullptr);
    if (rc < 0)
        return false;
    PCRE2_SIZE *ov = pcre2_get_ovector_pointer(impl_->data);
    start = int(ov[0]);
    end = int(ov[1]);
    return true;
}

const char *Regex::engine() {
    uint32_t jit = 0;
    pcre2_config(PCRE2_CONFIG_JIT, &jit);
    return jit ? "PCRE2 (JIT)" : "PCRE2";
}

#else  // std::regex

struct Regex::Impl {
    std::regex re;
};

Regex::Regex() = default;

Regex::Regex(const std::string &pattern, bool icase) {
    auto impl = std::make_shared<Impl>();
    auto flags = std::regex::ECMAScript | std::regex::multiline;
    if (icase)
        flags |= std::regex::icase;
    try {
        impl->re = std::regex(pattern, flags);
    } catch (const std::regex_error &e) {
        throw RegexError(e.what());
    }
    impl_ = std::move(impl);
}

bool Regex::search(const std::string &s, int pos, int &start, int &end) const {
    if (!impl_ || pos < 0 || pos > int(s.size()))
        return false;
    std::smatch m;
    auto flags = pos > 0 ? std::regex_constants::match_prev_avail
                         : std::regex_constants::match_default;
    try {
        if (!std::regex_search(s.cbegin() + pos, s.cend(), m, impl_->re, flags))
            return false;
    } catch (const std::regex_error &) {
        return false;  // complexity limits
    }
    start = pos + int(m.position(0));
    end = start + int(m.length(0));
    return true;
}

const char *Regex::engine() { return "std::regex"; }

#endif

}  // namespace glimmer
