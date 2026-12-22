// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Ask.h"

#include <FL/Fl_Window.H>

#include <utility>

namespace glimmer {

namespace {
std::function<Fl_Window *()> g_window;
}

void set_dialog_window(std::function<Fl_Window *()> window) { g_window = std::move(window); }

void center_next_dialog() {
    Fl_Window *w = g_window ? g_window() : nullptr;
    if (w && w->shown() && w->visible())
        fl_message_position(w);
}

}  // namespace glimmer
