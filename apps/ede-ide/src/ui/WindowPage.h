// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// A tab of the main window: a group holding the editor of one document.
// Private to the EditorWindow implementation files.
#pragma once

#include "Document.h"
#include "EditorWidget.h"
#include "EditorWindow.h"

#include <FL/Fl_Group.H>

#include <memory>
#include <string>

namespace glimmer {

struct EditorWindow::Page {
    Fl_Group *group = nullptr;
    EditorWidget *editor = nullptr;
    std::unique_ptr<Document> doc;
    std::string label;

    // Let the editor drop the buffers before the document is destroyed.
    void detach() {
        if (editor) {
            editor->highlight_data(nullptr, nullptr, 0, 0, nullptr, nullptr);
            editor->buffer(nullptr);
            editor->on_cursor_change = nullptr;
            editor->on_files_dropped = nullptr;
        }
    }
};

}  // namespace glimmer
