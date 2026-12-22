// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "oauth.h"

#include <curl/curl.h>
#include <nlohmann/json.hpp>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/sha.h>

#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace mail {
namespace {

constexpr std::size_t kMaxReply = 256 * 1024;

std::string url_encode(const std::string &s) {
	static const char hex[] = "0123456789ABCDEF";
	std::string out;
	for (unsigned char c : s) {
		if (std::isalnum(c) || c == '-' || c == '.' || c == '_' || c == '~') out += char(c);
		else {
			out += '%';
			out += hex[c >> 4];
			out += hex[c & 15];
		}
	}
	return out;
}

std::string url_decode(const std::string &s) {
	std::string out;
	for (std::size_t i = 0; i < s.size(); i++) {
		if (s[i] == '%' && i + 2 < s.size() && std::isxdigit(static_cast<unsigned char>(s[i + 1])) &&
		    std::isxdigit(static_cast<unsigned char>(s[i + 2]))) {
			out += char(std::strtol(s.substr(i + 1, 2).c_str(), nullptr, 16));
			i += 2;
		} else
			out += s[i] == '+' ? ' ' : s[i];
	}
	return out;
}

std::string url_safe(std::string s) {
	for (char &c : s) {
		if (c == '+') c = '-';
		else if (c == '/') c = '_';
	}
	while (!s.empty() && s.back() == '=') s.pop_back();
	return s;
}

std::string random_text(int bytes) {
	std::vector<unsigned char> raw(static_cast<std::size_t>(bytes), 0);
	if (RAND_bytes(raw.data(), bytes) != 1) return {};
	return url_safe(base64(std::string(raw.begin(), raw.end())));
}

std::size_t write_cb(char *data, std::size_t size, std::size_t items, void *arg) {
	std::string &out = *static_cast<std::string *>(arg);
	if (out.size() + size * items > kMaxReply) return 0;
	out.append(data, size * items);
	return size * items;
}

// Secrets only travel encrypted, or stay in this computer
bool safe_url(const std::string &url) {
	return url.starts_with("https://") || url.starts_with("http://127.0.0.1:") || url.starts_with("http://localhost:");
}

bool token_request(const Provider &provider, const std::string &body, Tokens &tokens, std::string &error) {
	if (!safe_url(provider.token_url)) {
		error = "unsafe token address";
		return false;
	}
	CURL *curl = curl_easy_init();
	if (!curl) {
		error = "libcurl";
		return false;
	}
	std::string reply;
	char why[CURL_ERROR_SIZE] = "";
	curl_easy_setopt(curl, CURLOPT_URL, provider.token_url.c_str());
	curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "https,http");
	curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
	curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body.c_str());
	curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_cb);
	curl_easy_setopt(curl, CURLOPT_WRITEDATA, &reply);
	curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 30L);
	curl_easy_setopt(curl, CURLOPT_TIMEOUT, 60L);
	curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, why);
	const CURLcode rc = curl_easy_perform(curl);
	curl_easy_cleanup(curl);
	if (rc != CURLE_OK) {
		error = why[0] ? why : curl_easy_strerror(rc);
		return false;
	}
	const nlohmann::json j = nlohmann::json::parse(reply, nullptr, false);
	auto text = [&j](const char *key) {
		return j.is_object() && j.contains(key) && j[key].is_string() ? j[key].get<std::string>() : std::string();
	};
	if (text("access_token").empty()) {
		error = text("error_description");
		if (error.empty()) error = text("error");
		if (error.empty()) error = "the provider sent no token";
		return false;
	}
	tokens.access = text("access_token");
	if (!text("refresh_token").empty()) tokens.refresh = text("refresh_token");
	long seconds = 3600;
	if (j.contains("expires_in") && j["expires_in"].is_number()) seconds = j["expires_in"].get<long>();
	tokens.expires = std::time(nullptr) + seconds;
	return true;
}

std::string client_fields(const Client &client) {
	std::string s = "client_id=" + url_encode(client.id);
	if (!client.secret.empty()) s += "&client_secret=" + url_encode(client.secret);
	return s;
}

// The value of \p name in "a=1&b=2"
std::string parameter(const std::string &query, const std::string &name) {
	std::size_t at = 0;
	while (at < query.size()) {
		std::size_t end = query.find('&', at);
		if (end == std::string::npos) end = query.size();
		const std::string item = query.substr(at, end - at);
		if (item.starts_with(name + "=")) return url_decode(item.substr(name.size() + 1));
		at = end + 1;
	}
	return {};
}

}  // namespace

Provider google_provider() {
	return {"https://accounts.google.com/o/oauth2/v2/auth", "https://oauth2.googleapis.com/token",
	        "https://mail.google.com/", "127.0.0.1", "&access_type=offline&prompt=consent"};
}

Provider microsoft_provider() {
	return {"https://login.microsoftonline.com/common/oauth2/v2.0/authorize",
	        "https://login.microsoftonline.com/common/oauth2/v2.0/token",
	        "https://outlook.office.com/IMAP.AccessAsUser.All https://outlook.office.com/SMTP.Send offline_access",
	        "localhost", "&prompt=select_account"};
}

std::string base64(const std::string &data) {
	std::string out(4 * ((data.size() + 2) / 3) + 1, '\0');
	const int n = EVP_EncodeBlock(reinterpret_cast<unsigned char *>(out.data()),
	                              reinterpret_cast<const unsigned char *>(data.data()), int(data.size()));
	out.resize(static_cast<std::size_t>(n));
	return out;
}

std::string xoauth2(const std::string &user, const std::string &access_token) {
	return base64("user=" + user + "\001auth=Bearer " + access_token + "\001\001");
}

std::string challenge_of(const std::string &verifier) {
	unsigned char hash[SHA256_DIGEST_LENGTH];
	SHA256(reinterpret_cast<const unsigned char *>(verifier.data()), verifier.size(), hash);
	return url_safe(base64(std::string(reinterpret_cast<char *>(hash), sizeof hash)));
}

SignIn::~SignIn() {
	if (fd_ >= 0) close(fd_);
}

std::string SignIn::start(const Provider &provider, const Client &client, const std::string &login_hint) {
	provider_ = provider;
	client_ = client;
	verifier_ = random_text(48);
	state_ = random_text(24);
	if (client.id.empty() || verifier_.empty() || state_.empty()) return {};
	if (fd_ >= 0) close(fd_);
	fd_ = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
	if (fd_ < 0) return {};
	sockaddr_in a{};
	a.sin_family = AF_INET;
	a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);  // never seen from another computer
	socklen_t n = sizeof a;
	if (bind(fd_, reinterpret_cast<sockaddr *>(&a), sizeof a) != 0 || listen(fd_, 4) != 0 ||
	    getsockname(fd_, reinterpret_cast<sockaddr *>(&a), &n) != 0)
		return {};
	redirect_ = "http://" + provider.redirect_host + ":" + std::to_string(ntohs(a.sin_port));
	std::string url = provider.authorize_url + "?response_type=code&client_id=" + url_encode(client.id) +
	                  "&redirect_uri=" + url_encode(redirect_) + "&scope=" + url_encode(provider.scope) +
	                  "&state=" + state_ + "&code_challenge=" + challenge_of(verifier_) +
	                  "&code_challenge_method=S256" + provider.extra;
	if (!login_hint.empty()) url += "&login_hint=" + url_encode(login_hint);
	return url;
}

bool SignIn::finish(Tokens &out, const std::atomic<bool> &cancel, int seconds, std::string &error) {
	const std::time_t limit = std::time(nullptr) + seconds;
	while (!cancel && std::time(nullptr) < limit) {
		pollfd p{fd_, POLLIN, 0};
		if (poll(&p, 1, 200) <= 0) continue;
		const int c = accept4(fd_, nullptr, nullptr, SOCK_CLOEXEC);
		if (c < 0) continue;
		std::string request;
		char buf[2048];
		pollfd in{c, POLLIN, 0};
		while (request.find('\n') == std::string::npos && request.size() < 16384 && poll(&in, 1, 2000) > 0) {
			const ssize_t got = read(c, buf, sizeof buf);
			if (got <= 0) break;
			request.append(buf, static_cast<std::size_t>(got));
		}
		// "GET /?code=...&state=... HTTP/1.1"
		const std::size_t q = request.find('?'), end = request.find(' ', q == std::string::npos ? 0 : q);
		const std::string query = q == std::string::npos || end == std::string::npos ? "" : request.substr(q + 1, end - q - 1);
		const bool ours = parameter(query, "state") == state_;
		const std::string body = ours ? "<!doctype html><meta charset=utf-8><title>EDE Mail</title>"
		                                "<p>You can close this page and go back to the mail program."
		                              : "Not found";
		const std::string answer = std::string(ours ? "HTTP/1.1 200 OK" : "HTTP/1.1 404 Not Found") +
		                           "\r\nContent-Type: text/html\r\nConnection: close\r\nContent-Length: " +
		                           std::to_string(body.size()) + "\r\n\r\n" + body;
		[[maybe_unused]] const ssize_t sent = send(c, answer.data(), answer.size(), MSG_NOSIGNAL);
		close(c);
		if (!ours) continue;  // something else on this computer
		const std::string code = parameter(query, "code");
		if (code.empty()) {
			error = parameter(query, "error");
			if (error.empty()) error = "no code";
			return false;
		}
		return token_request(provider_,
		                     "grant_type=authorization_code&" + client_fields(client_) + "&code=" + url_encode(code) +
		                         "&redirect_uri=" + url_encode(redirect_) + "&code_verifier=" + verifier_,
		                     out, error);
	}
	error = std::strerror(cancel ? ECANCELED : ETIMEDOUT);
	return false;
}

bool refresh_tokens(const Provider &provider, const Client &client, Tokens &tokens, std::string &error) {
	return token_request(provider,
	                     "grant_type=refresh_token&" + client_fields(client) + "&refresh_token=" + url_encode(tokens.refresh),
	                     tokens, error);
}

}  // namespace mail
