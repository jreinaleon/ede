// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Message dialogs centred on the active editor window.
//
// FLTK puts fl_choice() and friends under the mouse pointer by default;
// these wrappers place the next dialog over the window instead.
#pragma once

#include <FL/fl_ask.H>

namespace glimmer {

// Centre the next FLTK message dialog over the active window.
void center_next_dialog();

template <typename... A>
int ask_choice(const char *fmt, const char *b0, const char *b1, const char *b2, A... args) {
    center_next_dialog();
    if constexpr (sizeof...(A) == 0)
        return fl_choice("%s", b0, b1, b2, fmt);
    else
        return fl_choice(fmt, b0, b1, b2, args...);
}

template <typename... A>
void ask_alert(const char *fmt, A... args) {
    center_next_dialog();
    if constexpr (sizeof...(A) == 0)
        fl_alert("%s", fmt);
    else
        fl_alert(fmt, args...);
}

template <typename... A>
void ask_message(const char *fmt, A... args) {
    center_next_dialog();
    if constexpr (sizeof...(A) == 0)
        fl_message("%s", fmt);
    else
        fl_message(fmt, args...);
}

template <typename... A>
const char *ask_input(const char *fmt, const char *defstr, A... args) {
    center_next_dialog();
    if constexpr (sizeof...(A) == 0)
        return fl_input("%s", defstr, fmt);
    else
        return fl_input(fmt, defstr, args...);
}

}  // namespace glimmer
