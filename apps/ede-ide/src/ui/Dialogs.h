// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Dialogs: preferences, document properties and build commands.
#pragma once

#include "TextOps.h"

namespace glimmer {

class Document;
struct LanguageDef;

// Modal preferences dialog; returns true if the user applied changes
// (they are already stored in App::settings()).
bool show_preferences_dialog();

// Language, indentation, line endings and encoding of a document.
// current/auto_indent are the values in effect. Returns true if changed.
bool show_properties_dialog(Document &doc, const IndentSettings &current, bool auto_indent);

// Compile/debug/execute commands of a language (nullptr: other files).
void show_build_commands_dialog(const LanguageDef *lang);

}  // namespace glimmer
