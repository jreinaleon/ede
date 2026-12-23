// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// What ede-passwords asks the user.

#ifndef EDE_PASSWORDS_DIALOGS_H
#define EDE_PASSWORDS_DIALOGS_H

#include <FL/Fl_Input.H>
#include <FL/Fl_Secret_Input.H>

#include <optional>
#include <string>

namespace ui {

// FLTK reads '@' in a label as the start of a symbol
std::string literal(const std::string &text);

// Fl_Input takes F1..F12 for itself on Wayland: give them back to the window's shortcuts
template <class Input> class Field : public Input {
public:
	using Input::Input;
	int handle(int event) override;
};

// false unless the user chose \p action; Enter and Escape are "Cancel"
bool confirm(const std::string &question, const std::string &action);

struct Entry {
	std::string name, user, address, password;
};
// a password to add or to change. \p details: the user and the address can be written.
// \p keep: an empty password means "the one it has".
std::optional<Entry> ask_entry(const char *title, const Entry &now, bool details, bool keep);

std::optional<std::string> ask_name(const char *title, const char *label);

}  // namespace ui
#endif
