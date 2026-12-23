// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// The operations of ede-users against a real accountsservice, on an account of its own that
// it adds and deletes. Needs root, accountsservice and polkit on the system bus; skipped (77)
// otherwise, and unless EDE_USERS_TEST_REAL is set. Run it only where accounts may be added.

#include "client.h"

#include <pwd.h>
#include <shadow.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <thread>

using namespace users;

namespace {

constexpr const char *NAME = "edeuserstest";

std::unique_ptr<sdbus::IConnection> bus;
std::unique_ptr<Client> client;

[[noreturn]] void finish(int code) {
	if (code == 1 && getpwnam(NAME) && std::system("userdel -r edeuserstest") != 0)
		std::printf("could not delete %s\n", NAME);
	std::exit(code);
}

#define CHECK(x)                                                              \
	do {                                                                      \
		if (!(x)) {                                                           \
			std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #x);        \
			finish(1);                                                        \
		}                                                                     \
	} while (0)

void wait_for(const bool &ready) {
	const auto end = std::chrono::steady_clock::now() + std::chrono::minutes(2);
	while (!ready && std::chrono::steady_clock::now() < end)
		if (!bus->processPendingEvent()) std::this_thread::sleep_for(std::chrono::milliseconds(5));
	CHECK(ready);
}

void run(const std::function<void(Done)> &operation) {
	bool ready = false;
	operation([&](const std::optional<Error> &e) {
		if (e) {
			std::printf("  %s: %s\n", e->name.c_str(), e->message.c_str());
			finish(1);
		}
		ready = true;
	});
	wait_for(ready);
}

// the test account as the program would list it
User account() {
	bool ready = false;
	User found;
	client->list(local_people(), [&](const std::optional<Error> &error, const std::vector<User> &all) {
		CHECK(!error);
		for (const auto &u : all) {
			CHECK(!u.system && u.uid != 0);
			if (u.name == NAME) found = u;
		}
		ready = true;
	});
	wait_for(ready);
	return found;
}

std::string shadow() {
	const spwd *s = getspnam(NAME);
	return s ? s->sp_pwdp : "";
}

}  // namespace

int main() {
	if (!std::getenv("EDE_USERS_TEST_REAL") || getuid() != 0) return 77;
	try {
		bus = sdbus::createSystemBusConnection();
	} catch (const sdbus::Error &) {
		return 77;
	}
	client = std::make_unique<Client>(*bus);
	if (getpwnam(NAME)) {
		std::printf("the account %s is there already\n", NAME);
		return 77;
	}

	const auto hash = hash_password("first password");
	CHECK(hash);
	bool ready = false;
	client->create(NAME, "Ede Test", false, *hash, [&](const std::optional<Error> &e, bool created) {
		if (e) std::printf("  %s: %s\n", e->name.c_str(), e->message.c_str());
		CHECK(!e && created);
		ready = true;
	});
	wait_for(ready);
	User u = account();
	CHECK(u.name == NAME && u.real_name == "Ede Test" && !u.admin() && !u.locked && u.local);
	CHECK(shadow() == *hash);

	run([&](Done done) { client->set_real_name(u.path, "Otro Nombre", done); });
	run([&](Done done) { client->set_admin(u.path, true, done); });
	const auto second = hash_password("second password");
	CHECK(second);
	run([&](Done done) { client->set_password(u.path, *second, done); });
	CHECK(shadow() == *second);
	run([&](Done done) { client->set_locked(u.path, true, done); });
	u = account();
	CHECK(u.real_name == "Otro Nombre" && u.admin() && u.locked);
	CHECK(shadow().starts_with("!"));
	run([&](Done done) { client->set_locked(u.path, false, done); });
	run([&](Done done) { client->set_admin(u.path, false, done); });
	u = account();
	CHECK(!u.admin() && !u.locked);
	CHECK(shadow() == *second);

	const std::string home = u.home;
	run([&](Done done) { client->remove(u.uid, true, done); });
	CHECK(!getpwnam(NAME));
	CHECK(access(home.c_str(), F_OK) != 0);
	CHECK(account().name.empty());
	std::printf("ok\n");
	finish(0);
}
