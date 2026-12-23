// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// What ede-users asks accountsservice. Every call is asynchronous: the answer arrives while
// the connection is processed (the FLTK loop in the program). polkit, on the other side, asks
// for the password when it is needed. No user texts here.

#ifndef EDE_USERS_CLIENT_H
#define EDE_USERS_CLIENT_H

#include "model.h"

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace users {

inline constexpr const char *SERVICE = "org.freedesktop.Accounts";
inline constexpr const char *MANAGER_PATH = "/org/freedesktop/Accounts";

struct Error {
	std::string name;  // D-Bus error name
	std::string message;
};

using Done = std::function<void(std::optional<Error>)>;

// the login names of the people in /etc/passwd (uids of the range of /etc/login.defs)
std::vector<std::string> local_people();

class Client {
public:
	explicit Client(sdbus::IConnection &connection);

	// the accounts of people: the ones the service remembers and \p names
	void list(const std::vector<std::string> &names,
	          std::function<void(std::optional<Error>, std::vector<User>)> reply);

	// a new account with its password (\p hash); \p done_path says if the account was made
	void create(const std::string &name, const std::string &real_name, bool admin, const std::string &hash,
	            std::function<void(std::optional<Error>, bool created)> done);
	void remove(std::uint64_t uid, bool files, Done done);
	void set_real_name(const std::string &path, const std::string &name, Done done);
	void set_admin(const std::string &path, bool admin, Done done);
	void set_password(const std::string &path, const std::string &hash, Done done);
	void set_locked(const std::string &path, bool locked, Done done);

private:
	sdbus::IProxy &proxy(const std::string &path);
	template <typename... Args>
	void call(const std::string &path, const char *interface, const char *method, Done done, Args &&...args);

	sdbus::IConnection &connection_;
	std::map<std::string, std::unique_ptr<sdbus::IProxy>> proxies_;
};

}  // namespace users
#endif
