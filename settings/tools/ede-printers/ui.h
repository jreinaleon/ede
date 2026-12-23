// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// What the windows of ede-printers share

#pragma once

#include "worker.h"

#include <FL/Fl_Choice.H>

#include <string>
#include <vector>

// FLTK reads '@' in a label as the start of a symbol
std::string literal(const std::string &text);
// The message of a refused request, for a status line
std::string refusal(const printers::Status &status);
// Adds an entry to a choice with a text that may hold anything
void add_entry(Fl_Choice *choice, const std::string &text);

// The window that adds a printer; `added` gets the name of the new queue
void open_add_dialog(const std::vector<std::string> &names, std::function<void(const std::string &)> added);
// The window of the options of a printer
void open_options_dialog(const std::string &printer, std::vector<printers::Option> options,
			 std::function<void(std::vector<printers::Option>)> save);
