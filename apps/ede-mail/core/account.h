// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// What is needed to reach one mail account. The password is not part of it.
#ifndef EDE_MAIL_ACCOUNT_H
#define EDE_MAIL_ACCOUNT_H

#include <string>

namespace mail {

enum class Security { Tls, StartTls, None };

struct Server {
	std::string host, user;
	int port = 0;
	Security security = Security::Tls;
};

struct Account {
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
