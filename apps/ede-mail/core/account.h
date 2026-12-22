// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// What is needed to reach one mail account. The password and the tokens are not part of it.
#ifndef EDE_MAIL_ACCOUNT_H
#define EDE_MAIL_ACCOUNT_H

#include <string>

namespace mail {

enum class Security { Tls, StartTls, None };

struct Server {
	std::string host, user;
	int port = 0;
	Security security = Security::Tls;
	bool bearer = false;  // the secret given to it is an OAuth access token
};

// How the user proves who they are
enum class Auth { Password, Google, Microsoft };

struct Account {
	int id = 0;
	Auth auth = Auth::Password;
	std::string client_id, client_secret;  // OAuth: the user's own registration
	bool save_sent = true;
	std::string name, address;
	Server imap{{}, {}, 993, Security::Tls};
	Server smtp{{}, {}, 465, Security::Tls};
	bool complete() const { return !address.empty() && !imap.host.empty() && !smtp.host.empty(); }
};

// A password never goes unencrypted to another computer
inline bool plain_allowed(const std::string &host) {
	return host == "localhost" || host == "127.0.0.1" || host == "::1";
}

}  // namespace mail

#endif
