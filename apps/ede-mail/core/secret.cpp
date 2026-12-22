// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "secret.h"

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
	GError *error = nullptr;
	gchar *p = secret_password_lookup_sync(schema(), nullptr, &error, "user", user.c_str(), "server", host.c_str(), nullptr);
	if (error) g_error_free(error);
	if (!p) return false;
	password = p;
	secret_password_free(p);
	return true;
}

bool store_password(const std::string &user, const std::string &host, const std::string &password) {
	GError *error = nullptr;
	const gboolean ok = secret_password_store_sync(schema(), SECRET_COLLECTION_DEFAULT, "EDE Mail", password.c_str(), nullptr,
	                                              &error, "user", user.c_str(), "server", host.c_str(), nullptr);
	if (error) g_error_free(error);
	return ok;
}

void forget_password(const std::string &user, const std::string &host) {
	GError *error = nullptr;
	secret_password_clear_sync(schema(), nullptr, &error, "user", user.c_str(), "server", host.c_str(), nullptr);
	if (error) g_error_free(error);
}
#else
bool keyring_built_in() { return false; }
bool load_password(const std::string &, const std::string &, std::string &) { return false; }
bool store_password(const std::string &, const std::string &, const std::string &) { return false; }
void forget_password(const std::string &, const std::string &) {}
#endif

}  // namespace mail
