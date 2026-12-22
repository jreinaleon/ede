// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Find and replace of a FindBar on the current editor.
#pragma once

#include "Search.h"

#include <functional>

namespace glimmer {

class EditorWidget;
class FindBar;

class SearchActions {
public:
    FindBar *bar = nullptr;
    // The editor to work on (may return nullptr).
    std::function<EditorWidget *()> editor;
    // Called with the options of the bar each time they are used.
    std::function<void(const SearchOptions &)> on_options;

    // Show the bar with the selection or the word at the cursor as the
    // text to find. The caller lays out its window afterwards.
    void open(bool replace);
    // incremental: while typing in the search field.
    void find(bool forward, bool incremental);
    void replace();
    void replace_all();

private:
    Searcher searcher_;
    int origin_ = -1;  // cursor when the incremental search started

    bool prepare(bool quiet);
};

}  // namespace glimmer
