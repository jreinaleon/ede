// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// OAuth 2.0 for a desktop program (RFC 8252): the user signs in with the browser, which comes
// back to a port of this computer, with PKCE. The client ID is the user's own.
#ifndef EDE_MAIL_OAUTH_H
#define EDE_MAIL_OAUTH_H

#include <atomic>
#include <ctime>
#include <string>

namespace mail {

struct Provider {
	std::string authorize_url, token_url, scope;
	std::string redirect_host;  // as the provider wants the address of this computer
	std::string extra;          // added to the address opened in the browser
};

Provider google_provider();
Provider microsoft_provider();

struct Client {
	std::string id, secret;  // the secret only if the provider gave one
};

struct Tokens {
	std::string access, refresh;
	std::time_t expires = 0;
};

std::string base64(const std::string &data);
// The text of SASL XOAUTH2, encoded
std::string xoauth2(const std::string &user, const std::string &access_token);
// The PKCE challenge of a verifier (S256)
std::string challenge_of(const std::string &verifier);

// One sign-in: listens on a port of this computer for the browser to come back
class SignIn {
public:
	SignIn() = default;
	~SignIn();
	SignIn(const SignIn &) = delete;
	SignIn &operator=(const SignIn &) = delete;

	// Opens the port and returns the address for the browser; empty on error
	std::string start(const Provider &provider, const Client &client, const std::string &login_hint);
	// Blocks until the browser comes back (or cancel, or the time limit) and gets the tokens
	bool finish(Tokens &out, const std::atomic<bool> &cancel, int seconds, std::string &error);

private:
	Provider provider_;
	Client client_;
	std::string verifier_, state_, redirect_;
	int fd_ = -1;
};

// A new access token. \p tokens keeps the refresh token unless the provider sends another.
bool refresh_tokens(const Provider &provider, const Client &client, Tokens &tokens, std::string &error);

}  // namespace mail

#endif
