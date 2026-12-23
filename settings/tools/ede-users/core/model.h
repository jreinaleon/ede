// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// The accounts as ede-users shows them, what may be done with each, the checks on what the
// user writes and the password hash. No D-Bus calls and no user texts here (tested by itself).

#ifndef EDE_USERS_MODEL_H
#define EDE_USERS_MODEL_H

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <sdbus-c++/sdbus-c++.h>

namespace users {

// the reply of Properties.GetAll on org.freedesktop.Accounts.User
using Properties = std::map<std::string, sdbus::Variant>;

constexpr int ACCOUNT_STANDARD = 0, ACCOUNT_ADMIN = 1;
constexpr int PASSWORD_REGULAR = 0, PASSWORD_AT_LOGIN = 1, PASSWORD_NONE = 2;

struct User {
	std::string path;  // object of the account
	std::uint64_t uid = 0;
	std::string name, real_name, home, shell;
	int account_type = ACCOUNT_STANDARD;
	int password_mode = PASSWORD_REGULAR;
	std::int64_t login_time = 0;  // last login; 0: never or unknown
	bool locked = false;
	bool system = false;
	bool local = true;  // in /etc/passwd of this computer
	bool logged_in = false;

	bool admin() const { return account_type == ACCOUNT_ADMIN; }
};

User read_user(const std::string &path, const Properties &properties);

struct Allowed {
	bool remove = false, rename = false, password = false, make_admin = false, make_standard = false;
	bool lock = false, unlock = false;
};

// \p all: every account shown; \p me: the uid of who runs the program
Allowed allowed(const std::vector<User> &all, const User &user, std::uint64_t me);

// the only administrator able to log in
bool last_admin(const std::vector<User> &all, const User &user);

// false if what is there now is not the account the user was shown
bool same_account(const User &shown, const User &now);

enum class NameError { None, Empty, TooLong, BadStart, BadCharacter };
NameError check_login(const std::string &name);

// a full name: valid UTF-8 without control characters, ':' or ',' (both split /etc/passwd)
bool valid_real_name(const std::string &name);

// a login name proposed from a full name; empty if nothing usable is in it
std::string suggest_login(const std::string &real_name);

constexpr std::size_t MAX_PASSWORD = 256;

// the hash that goes to /etc/shadow, in the system's best method
std::optional<std::string> hash_password(const std::string &password);

// overwrites a secret before the string goes
void wipe(std::string &secret);

// the range of the uids of people, from the text of /etc/login.defs
std::pair<std::uint64_t, std::uint64_t> uid_range(const std::string &login_defs);

// text from the account database as one safe line of UTF-8
std::string printable(const std::string &text);

}  // namespace users
#endif
