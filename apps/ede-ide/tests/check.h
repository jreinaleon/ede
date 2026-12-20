// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Minimal test helpers: CHECK and CHECK_EQ record failures and go on.
#pragma once

#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace check {

inline int &failures() {
    static int n = 0;
    return n;
}

struct Test {
    const char *name;
    std::function<void()> fn;
};

inline std::vector<Test> &tests() {
    static std::vector<Test> t;
    return t;
}

struct Register {
    Register(const char *name, std::function<void()> fn) { tests().push_back({name, std::move(fn)}); }
};

template <typename A, typename B>
void check_eq(const A &a, const B &b, const char *ea, const char *eb, const char *file, int line) {
    if (!(a == b)) {
        std::ostringstream ss;
        ss << file << ":" << line << ": CHECK_EQ(" << ea << ", " << eb << ") failed: ["
           << a << "] != [" << b << "]";
        std::cerr << ss.str() << "\n";
        failures()++;
    }
}

inline int run_all(int argc, char **argv) {
    for (const auto &t : tests()) {
        if (argc > 1 && std::string(argv[1]) != t.name)
            continue;
        int before = failures();
        t.fn();
        std::cout << (failures() == before ? "ok   " : "FAIL ") << t.name << "\n";
    }
    std::cout << failures() << " failure(s)\n";
    return failures() == 0 ? 0 : 1;
}

}  // namespace check

#define TEST(name)                                              \
    static void test_##name();                                  \
    static check::Register reg_##name(#name, test_##name);      \
    static void test_##name()

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::cerr << __FILE__ << ":" << __LINE__ << ": CHECK(" #cond ") failed\n"; \
            check::failures()++;                                                 \
        }                                                                        \
    } while (0)

#define CHECK_EQ(a, b) check::check_eq((a), (b), #a, #b, __FILE__, __LINE__)
