// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// The rules of ede-users with accounts made up here.

#include "model.h"

#include <crypt.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace users;

namespace {

#define CHECK(x)                                                              \
	do {                                                                      \
		if (!(x)) {                                                           \
			std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #x);        \
			std::exit(1);                                                     \
		}                                                                     \
	} while (0)

User user(std::uint64_t uid, const char *name, bool admin) {
	User u;
	u.uid = uid;
	u.name = name;
	u.path = "/org/freedesktop/Accounts/User" + std::to_string(uid);
	u.account_type = admin ? ACCOUNT_ADMIN : ACCOUNT_STANDARD;
	return u;
}

void reading() {
	Properties p;
	p["Uid"] = sdbus::Variant{std::uint64_t{1001}};
	p["UserName"] = sdbus::Variant{std::string("ana")};
	p["RealName"] = sdbus::Variant{std::string("Ana")};
	p["AccountType"] = sdbus::Variant{std::int32_t{1}};
	p["Locked"] = sdbus::Variant{true};
	p["SystemAccount"] = sdbus::Variant{false};
	p["LoginTime"] = sdbus::Variant{std::string("wrong type")};
	const User u = read_user("/x", p);
	CHECK(u.uid == 1001 && u.name == "ana" && u.admin() && u.locked && u.local && !u.system);
	CHECK(u.login_time == 0 && u.path == "/x");
}

void safeguards() {
	std::vector<User> all{user(1000, "jose", true), user(1001, "ana", false)};
	// oneself, the only administrator
	Allowed a = allowed(all, all[0], 1000);
	CHECK(a.rename && a.password && !a.remove && !a.lock && !a.make_standard && !a.make_admin && !a.unlock);
	a = allowed(all, all[1], 1000);
	CHECK(a.rename && a.password && a.remove && a.lock && a.make_admin && !a.make_standard);
	// the only administrator, seen by somebody else
	a = allowed(all, all[0], 1001);
	CHECK(!a.remove && !a.lock && !a.make_standard);

	all[1].logged_in = true;
	CHECK(!allowed(all, all[1], 1000).remove);
	all[1].logged_in = false;

	// a second administrator frees the first, unless it is locked
	all[1].account_type = ACCOUNT_ADMIN;
	a = allowed(all, all[0], 1001);
	CHECK(a.remove && a.lock && a.make_standard);
	a = allowed(all, all[0], 1000);
	CHECK(!a.remove && !a.lock && a.make_standard);
	all[1].locked = true;
	CHECK(last_admin(all, all[0]) && !last_admin(all, all[1]));
	a = allowed(all, all[1], 1000);
	CHECK(a.unlock && !a.lock && a.make_standard && a.remove);

	User network = user(1002, "eve", false);
	network.local = false;
	a = allowed(all, network, 1000);
	CHECK(!a.remove && !a.rename && !a.password && !a.lock && !a.make_admin);
	CHECK(!allowed(all, user(0, "root", true), 1000).password);

	CHECK(same_account(all[0], all[0]));
	User other = all[0];
	other.name = "another";
	CHECK(!same_account(all[0], other));
}

void names() {
	CHECK(check_login("ana") == NameError::None);
	CHECK(check_login("_a-1_") == NameError::None);
	CHECK(check_login("") == NameError::Empty);
	CHECK(check_login(std::string(33, 'a')) == NameError::TooLong);
	CHECK(check_login("1ana") == NameError::BadStart);
	CHECK(check_login("-ana") == NameError::BadStart);
	CHECK(check_login("Ana") == NameError::BadStart);
	CHECK(check_login("an a") == NameError::BadCharacter);
	CHECK(check_login("ana:x") == NameError::BadCharacter);
	CHECK(check_login("an\xc3\xa1") == NameError::BadCharacter);

	CHECK(valid_real_name(""));
	CHECK(valid_real_name("Jos\xc3\xa9 P\xc3\xa9rez"));
	CHECK(!valid_real_name("a:b"));
	CHECK(!valid_real_name("a,b"));
	CHECK(!valid_real_name("a\nb"));
	CHECK(!valid_real_name("a\xc3"));
	CHECK(!valid_real_name("\xc0\xaf"));
	CHECK(!valid_real_name(std::string(129, 'a')));

	CHECK(suggest_login("Jos\xc3\xa9 Reina") == "jose");
	CHECK(suggest_login("\xc3\x81ngela") == "angela");
	CHECK(suggest_login("  Mu\xc3\xb1oz") == "munoz");
	CHECK(suggest_login("123") == "");
	CHECK(suggest_login("R2 D2") == "r2");
	CHECK(check_login(suggest_login(std::string(60, 'a'))) == NameError::None);

	CHECK(printable("a\tb\x01" "c\xff") == "a b c ");
}

void passwords() {
	const auto hash = hash_password("secret pass \xc3\xb1");
	CHECK(hash && hash->size() > 20 && (*hash)[0] == '$' && hash->find(':') == std::string::npos);
	crypt_data data{};
	const char *again = crypt_r("secret pass \xc3\xb1", hash->c_str(), &data);
	CHECK(again && *hash == again);
	const char *wrong = crypt_r("secret pass", hash->c_str(), &data);
	CHECK(!wrong || *hash != wrong);
	// a salt of its own each time
	CHECK(*hash_password("x") != *hash_password("x"));
	CHECK(!hash_password(""));
	CHECK(!hash_password(std::string(MAX_PASSWORD + 1, 'a')));

	std::string secret = "abc";
	wipe(secret);
	CHECK(secret.empty());
}

void ranges() {
	auto r = uid_range("");
	CHECK(r.first == 1000 && r.second == 60000);
	r = uid_range("# UID_MIN 5\nUID_MIN\t\t 500\nUID_MAX 700\nUID_MIN_X 1\n");
	CHECK(r.first == 500 && r.second == 700);
}

}  // namespace

int main() {
	reading();
	safeguards();
	names();
	passwords();
	ranges();
	std::printf("ok\n");
}
