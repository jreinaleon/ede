// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Build commands: placeholder expansion and parsing of tool output.
#pragma once

#include <optional>
#include <string>

namespace glimmer {

// Placeholders, as in Glimmer:
//   %f  file name            %p  full path       %d  folder
//   %n  file name without its extension
//   %1  folder  %2 file name  %3 name without extension  (Glimmer 1.x)
//   %term%  the terminal command (see wrap_in_terminal); only at the start
//   %%  a literal percent sign
// Values are inserted as they are: the default commands put them in
// double quotes. Returns the command and sets in_terminal when it started
// with %term%.
std::string expand_command(const std::string &cmd, const std::string &path,
                           bool &in_terminal);

// Command line that runs a shell command in a terminal window that stays
// open until Enter is pressed. args goes between the terminal and the
// command ("-e" for most terminals, nothing for foot).
std::string wrap_in_terminal(const std::string &terminal, const std::string &args,
                             const std::string &command);

// Quote a string for /bin/sh.
std::string shell_quote(const std::string &s);

// A location found in a line of compiler or interpreter output.
struct OutputLocation {
    std::string file;  // as written (may be relative)
    int line = 0;      // 1-based
    int column = 0;    // 1-based, 0 if unknown
    bool is_error = false;
    bool is_warning = false;
};

// Recognizes "file:line:col: ...", "file:line: ...", "file(line): ...",
// Python's 'File "x", line N' and Perl's "at x line N".
std::optional<OutputLocation> parse_output_line(const std::string &line);

}  // namespace glimmer
