// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "secret.h"

#include <memory>

#ifdef EDE_MAIL_WITH_SECRET
#include <libsecret/secret.h>
#endif

namespace mail {

#ifdef EDE_MAIL_WITH_SECRET
namespace {
const SecretSchema *schema() {
	static const SecretSchema s = {
	    "org.equinoxproject.ede.Mail",
	    SECRET_SCHEMA_NONE,
	    {{"user", SECRET_SCHEMA_ATTRIBUTE_STRING}, {"server", SECRET_SCHEMA_ATTRIBUTE_STRING}, {nullptr, SecretSchemaAttributeType(0)}},
	    0, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};
	return &s;
}
}  // namespace

bool keyring_built_in() { return true; }

bool load_password(const std::string &user, const std::string &host, std::string &password) {
	// a failure is just "no password": the error is not wanted
	const std::unique_ptr<gchar, void (*)(gchar *)> p(
	    secret_password_lookup_sync(schema(), nullptr, nullptr, "user", user.c_str(), "server", host.c_str(), nullptr),
	    secret_password_free);
	if (!p) return false;
	password = p.get();
	return true;
}

bool store_password(const std::string &user, const std::string &host, const std::string &password) {
	return secret_password_store_sync(schema(), SECRET_COLLECTION_DEFAULT, "EDE Mail", password.c_str(), nullptr,
	                                  nullptr, "user", user.c_str(), "server", host.c_str(), nullptr);
}

void forget_password(const std::string &user, const std::string &host) {
	secret_password_clear_sync(schema(), nullptr, nullptr, "user", user.c_str(), "server", host.c_str(), nullptr);
}
#else
bool keyring_built_in() { return false; }
bool load_password(const std::string &, const std::string &, std::string &) { return false; }
bool store_password(const std::string &, const std::string &, const std::string &) { return false; }
void forget_password(const std::string &, const std::string &) {}
#endif

}  // namespace mail
