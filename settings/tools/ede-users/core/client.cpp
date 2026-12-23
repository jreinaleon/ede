// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "client.h"

#include <pwd.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iterator>
#include <set>

namespace users {

namespace {

constexpr const char *MANAGER = "org.freedesktop.Accounts";
constexpr const char *USER = "org.freedesktop.Accounts.User";
// polkit may be waiting for a password, and removing a large home takes long
constexpr auto LONG = std::chrono::minutes(30);
constexpr auto SHORT = std::chrono::seconds(30);

std::optional<Error> convert(const std::optional<sdbus::Error> &e) {
	if (!e) return std::nullopt;
	return Error{e->getName(), e->getMessage()};
}

// one listing under way
struct Listing {
	std::set<std::string> paths;
	std::vector<User> users;
	std::size_t pending = 0;
	std::optional<Error> error;
	std::function<void(std::optional<Error>, std::vector<User>)> reply;
};

}  // namespace

std::vector<std::string> local_people() {
	std::ifstream defs("/etc/login.defs");
	const auto range =
	    uid_range(std::string(std::istreambuf_iterator<char>(defs), std::istreambuf_iterator<char>()));
	std::vector<std::string> names;
	// the file and not getpwent(), which would walk a whole network directory
	std::unique_ptr<FILE, int (*)(FILE *)> file(std::fopen("/etc/passwd", "re"), std::fclose);
	if (!file) return names;
	while (const passwd *p = fgetpwent(file.get()))
		if (p->pw_uid >= range.first && p->pw_uid <= range.second) names.emplace_back(p->pw_name);
	return names;
}

Client::Client(sdbus::IConnection &connection) : connection_(connection) {}

sdbus::IProxy &Client::proxy(const std::string &path) {
	auto &p = proxies_[path];
	if (!p)
		p = sdbus::createProxy(connection_, sdbus::ServiceName{SERVICE}, sdbus::ObjectPath{path});
	return *p;
}

template <typename... Args>
void Client::call(const std::string &path, const char *interface, const char *method, Done done, Args &&...args) {
	try {
		proxy(path).callMethodAsync(method).onInterface(interface).withTimeout(LONG)
		    .withArguments(std::forward<Args>(args)...)
		    .uponReplyInvoke([done](std::optional<sdbus::Error> error) { done(convert(error)); });
	} catch (const sdbus::Error &e) {
		done(Error{e.getName(), e.getMessage()});
	}
}

void Client::list(const std::vector<std::string> &names,
                  std::function<void(std::optional<Error>, std::vector<User>)> reply) {
	auto listing = std::make_shared<Listing>();
	listing->reply = std::move(reply);

	// last step: the properties of every account found
	auto read = [this, listing] {
		if (listing->paths.empty()) {
			listing->reply(listing->error, {});
			return;
		}
		listing->pending = listing->paths.size();
		auto one_done = [listing] {
			if (--listing->pending) return;
			std::sort(listing->users.begin(), listing->users.end(),
			          [](const User &a, const User &b) { return a.uid < b.uid; });
			listing->reply(std::nullopt, std::move(listing->users));
		};
		for (const auto &path : listing->paths) {
			try {
				proxy(path).callMethodAsync("GetAll").onInterface("org.freedesktop.DBus.Properties")
				    .withTimeout(SHORT).withArguments(std::string(USER))
				    .uponReplyInvoke([listing, path, one_done](std::optional<sdbus::Error> error,
				                                               const Properties &properties) {
					    if (!error) {
						    User u = read_user(path, properties);
						    if (!u.system && u.uid != 0 && !u.name.empty()) {
							    u.logged_in = access(("/run/systemd/users/" + std::to_string(u.uid)).c_str(), F_OK) == 0;
							    listing->users.push_back(std::move(u));
						    }
					    }
					    one_done();
				    });
			} catch (const sdbus::Error &) {
				one_done();
			}
		}
	};

	// each answer adds its account; the last one goes on
	auto found = [listing, read](const sdbus::ObjectPath *path) {
		if (path) listing->paths.insert(*path);
		if (--listing->pending == 0) read();
	};

	try {
		proxy(MANAGER_PATH).callMethodAsync("ListCachedUsers").onInterface(MANAGER).withTimeout(SHORT)
		    .uponReplyInvoke([this, listing, names, read, found](std::optional<sdbus::Error> error,
		                                                         const std::vector<sdbus::ObjectPath> &paths) {
			    if (error) {
				    listing->reply(convert(error), {});
				    return;
			    }
			    listing->paths.insert(paths.begin(), paths.end());
			    if (names.empty()) {
				    read();
				    return;
			    }
			    listing->pending = names.size();
			    for (const auto &name : names) {
				    try {
					    proxy(MANAGER_PATH).callMethodAsync("FindUserByName").onInterface(MANAGER)
					        .withTimeout(SHORT).withArguments(name)
					        .uponReplyInvoke([found](std::optional<sdbus::Error> e, const sdbus::ObjectPath &p) {
						        found(e ? nullptr : &p);
					        });
				    } catch (const sdbus::Error &) {
					    found(nullptr);
				    }
			    }
		    });
	} catch (const sdbus::Error &e) {
		listing->reply(Error{e.getName(), e.getMessage()}, {});
	}
}

void Client::create(const std::string &name, const std::string &real_name, bool admin, const std::string &hash,
                    std::function<void(std::optional<Error>, bool created)> done) {
	try {
		proxy(MANAGER_PATH).callMethodAsync("CreateUser").onInterface(MANAGER).withTimeout(LONG)
		    .withArguments(name, real_name, std::int32_t{admin ? ACCOUNT_ADMIN : ACCOUNT_STANDARD})
		    .uponReplyInvoke([this, hash, done](std::optional<sdbus::Error> error, const sdbus::ObjectPath &path) {
			    if (error) {
				    done(convert(error), false);
				    return;
			    }
			    set_password(path, hash, [done](std::optional<Error> e) { done(std::move(e), true); });
		    });
	} catch (const sdbus::Error &e) {
		done(Error{e.getName(), e.getMessage()}, false);
	}
}

void Client::remove(std::uint64_t uid, bool files, Done done) {
	call(MANAGER_PATH, MANAGER, "DeleteUser", std::move(done), static_cast<std::int64_t>(uid), files);
}

void Client::set_real_name(const std::string &path, const std::string &name, Done done) {
	call(path, USER, "SetRealName", std::move(done), name);
}

void Client::set_admin(const std::string &path, bool admin, Done done) {
	call(path, USER, "SetAccountType", std::move(done), std::int32_t{admin ? ACCOUNT_ADMIN : ACCOUNT_STANDARD});
}

void Client::set_password(const std::string &path, const std::string &hash, Done done) {
	call(path, USER, "SetPassword", std::move(done), hash, std::string());
}

void Client::set_locked(const std::string &path, bool locked, Done done) {
	call(path, USER, "SetLocked", std::move(done), locked);
}

}  // namespace users
