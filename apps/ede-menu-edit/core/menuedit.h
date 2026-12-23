// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The changes of the menu editor, with no window. Nothing of the system is touched: a change is
// a copy of the .desktop file, with the same id, in the applications directory of the user.
#pragma once

#include <string>
#include <vector>

namespace menuedit {

// what the editor changes in a .desktop file
struct Fields {
	std::string name, comment, command, icon;
	bool terminal = false;
};

enum class Origin {
	SYSTEM,   // installed, as it came
	CHANGED,  // installed, with a copy of the user over it
	OWN,      // only the user has it
};

struct Store {
	std::string user;                 // applications directory of the user
	std::vector<std::string> system;  // the others
};

Store default_store();

Origin origin(const Store &store, const std::string &id, const std::string &path);

// false if the file cannot be read
bool read(const std::string &path, Fields &fields);

// The program of a command line can be run
bool command_found(const std::string &command);

// Write what differs between 'before' and 'after'; 'categories', if given, replaces that key.
bool save(const Store &store, const std::string &id, const std::string &path, const Fields &before,
          const Fields &after, const std::string *categories = nullptr);

bool set_hidden(const Store &store, const std::string &id, const std::string &path, bool hidden);

// Delete the file of the user: a changed entry is as installed again, an own one is gone.
bool remove(const Store &store, const std::string &id, const std::string &path);

// A new entry of the user; returns its id, empty if it could not be written.
std::string create(const Store &store, const Fields &fields, const std::string &categories);

// The Categories value of a file
std::string categories_of(const std::string &path);

// 'current' without the categories in 'all' (the ones of every menu), plus 'add' (may be empty)
std::string moved_categories(const std::string &current, const std::vector<std::string> &all,
                             const std::string &add);

}  // namespace menuedit
