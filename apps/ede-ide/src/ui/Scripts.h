// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// User scripts of the Scripts menu.
//
// Glimmer ran Python scripts inside the editor. Here a script is any
// program in a scripts folder: it gets the selection (or the whole
// document) on standard input and information about the document in
// environment variables:
//   GLIMMER_FILE, GLIMMER_LANGUAGE, GLIMMER_LINE, GLIMMER_COLUMN,
//   GLIMMER_SELECTION (1 if the input is a selection), GLIMMER_TAB_WIDTH
// What happens with its standard output is set by a comment line near the
// top of the script:  "# glimmer-output: replace|insert|new|message|none"
// (default: replace the input).
#pragma once

#include <string>
#include <vector>

namespace glimmer {

class Document;

enum class ScriptOutput { Replace, Insert, NewDocument, Message, None };

struct ScriptInfo {
    std::string title;  // file name without extension, "_" as spaces
    std::string path;
    ScriptOutput output = ScriptOutput::Replace;
};

// Scripts of the data folders and of the user folder (the user's ones
// replace those with the same file name), sorted by title.
std::vector<ScriptInfo> list_scripts();
ScriptInfo script_info(const std::string &path);
// ~/.local/share/ede-ide/scripts
std::string user_scripts_dir();
// "env GLIMMER_FILE=... ..." to put before the command.
std::string script_environment(Document &doc, int line, int column, bool selection);

}  // namespace glimmer
