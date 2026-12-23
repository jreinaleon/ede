// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// The questions ede-users asks.

#ifndef EDE_USERS_DIALOGS_H
#define EDE_USERS_DIALOGS_H

#include <optional>
#include <string>

namespace ui {

// FLTK reads '@' in a label as the start of a symbol
std::string literal(const std::string &text);

// false unless the user chose \p action; Enter and Escape are "Cancel"
bool confirm(const std::string &question, const std::string &action);

struct NewUser {
	std::string name, real_name;
	bool admin = false;
	std::string hash;  // of the password
};
std::optional<NewUser> ask_new_user();

// the hash of the new password
std::optional<std::string> ask_password(const std::string &login);

std::optional<std::string> ask_real_name(const std::string &login, const std::string &now);

// nothing: cancelled; else whether the files go too
std::optional<bool> ask_remove(const std::string &question);

}  // namespace ui
#endif
