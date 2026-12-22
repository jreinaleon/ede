// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The password in the keyring of the user (Secret Service), when there is one. Without it the
// password is asked for and only kept while the program runs.
#ifndef EDE_MAIL_SECRET_H
#define EDE_MAIL_SECRET_H

#include <string>

namespace mail {

bool keyring_built_in();
bool load_password(const std::string &user, const std::string &host, std::string &password);
bool store_password(const std::string &user, const std::string &host, const std::string &password);
void forget_password(const std::string &user, const std::string &host);

}  // namespace mail

#endif
