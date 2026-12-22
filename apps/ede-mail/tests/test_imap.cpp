// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Against a real IMAP server and a small SMTP one, both started by run-imap-test.sh.
// usage: test_imap IMAP_PORT IMAPS_PORT SMTP_PORT OAUTH_PORT

#include "imap.h"
#include "message.h"
#include "oauth.h"
#include "smtp.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>

#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>

using namespace mail;

static int failed = 0;
#define CHECK(c) \
	do { \
		if (!(c)) { \
			std::printf("FAIL line %d: %s\n", __LINE__, #c); \
			failed++; \
		} \
	} while (0)

// What the browser does when the provider sends it back
static void come_back(const std::string &url, const std::string &query_before_state) {
	const std::size_t r = url.find("redirect_uri=http%3A%2F%2F127.0.0.1%3A"), s = url.find("&state=");
	const int port = std::atoi(url.c_str() + r + std::string("redirect_uri=http%3A%2F%2F127.0.0.1%3A").size());
	const std::string state = url.substr(s + 7, url.find('&', s + 7) - s - 7);
	for (const std::string &target : {std::string("/favicon.ico"), "/?" + query_before_state + "&state=" + state}) {
		const int fd = socket(AF_INET, SOCK_STREAM, 0);
		sockaddr_in a{};
		a.sin_family = AF_INET;
		a.sin_port = htons(static_cast<uint16_t>(port));
		inet_pton(AF_INET, "127.0.0.1", &a.sin_addr);
		const std::string request = "GET " + target + " HTTP/1.1\r\nHost: x\r\n\r\n";
		if (connect(fd, reinterpret_cast<sockaddr *>(&a), sizeof a) == 0 && write(fd, request.data(), request.size()) > 0) {
			char buf[512];
			while (read(fd, buf, sizeof buf) > 0) {}
		}
		close(fd);
	}
}

static void test_oauth(int imap_port, int smtp_port, int oauth_port) {
	const std::string base = "http://127.0.0.1:" + std::to_string(oauth_port);
	const Provider provider{base + "/authorize", base + "/token", "mail", "127.0.0.1", ""};
	const Client client{"my id", ""};
	std::atomic<bool> cancel{false};
	std::string error;
	Tokens tokens;
	SignIn sign_in;
	std::string url = sign_in.start(provider, client, "ana");
	CHECK(!url.empty() && url.find("client_id=my%20id") != std::string::npos);
	std::thread browser(come_back, url, "code=the%20code");
	CHECK(sign_in.finish(tokens, cancel, 10, error));
	browser.join();
	CHECK(tokens.access == "good-access" && tokens.refresh == "good-refresh" && tokens.expires > 0);

	url = sign_in.start(provider, client, "");
	std::thread refusal(come_back, url, "error=access_denied");
	CHECK(!sign_in.finish(tokens, cancel, 10, error) && error == "access_denied");
	refusal.join();
	cancel = true;
	sign_in.start(provider, client, "");
	CHECK(!sign_in.finish(tokens, cancel, 10, error) && !error.empty());

	Tokens again{{}, "good-refresh", 0};
	CHECK(refresh_tokens(provider, client, again, error) && again.access == "good-access" && again.refresh == "good-refresh");
	again.refresh = "bad";
	CHECK(!refresh_tokens(provider, client, again, error) && error == "no such grant");
	CHECK(!refresh_tokens({"", "http://example.invalid/token", "", "", ""}, client, again, error));

	Imap imap;
	Server s{"localhost", "ana", imap_port, Security::None, true};
	const bool ok = imap.connect(s, "good-access");
	CHECK(ok);
	if (!ok) std::printf("%s\n", imap.error().c_str());
	unsigned long exists = 0;
	CHECK(imap.select("INBOX", exists));
	CHECK(!imap.connect(s, "expired") && !imap.error().empty());
	const Server smtp{"localhost", "ana", smtp_port, Security::None, true};
	CHECK(send_message(smtp, "good-access", "ana@example.org", {"bea@example.org"}, "Subject: oauth\r\n\r\nx\r\n", error));
}

int main(int argc, char **argv) {
	if (argc != 5) return 2;
	init_messages();
	const int imap_port = std::atoi(argv[1]), imaps_port = std::atoi(argv[2]), smtp_port = std::atoi(argv[3]);
	const std::string password = "p\"a ss\\w\xc3\xb6rd";

	Imap imap;
	Server s{"localhost", "ana", imaps_port, Security::Tls};
	CHECK(!imap.connect(s, "wrong") && !imap.error().empty());
	for (const Security sec : {Security::Tls, Security::StartTls, Security::None}) {
		s.security = sec;
		s.port = sec == Security::Tls ? imaps_port : imap_port;
		const bool ok = imap.connect(s, password);
		CHECK(ok);
		if (!ok) std::printf("%s\n", imap.error().c_str());
	}
	// the certificate is for localhost and 127.0.0.1 only
	Imap other;
	CHECK(!other.connect({"127.0.0.2", "ana", imaps_port, Security::Tls}, password));
	CHECK(!other.connect({"example.invalid", "ana", imap_port, Security::None}, password));

	std::vector<Folder> folders;
	CHECK(imap.list(folders) && !folders.empty() && folders[0].name == "INBOX");
	std::string sent, trash;
	for (const Folder &f : folders) {
		if (f.sent) sent = f.name;
		if (f.trash) trash = f.name;
	}
	CHECK(!sent.empty() && !trash.empty());

	Draft d;
	d.from_address = "ana@example.org";
	d.to = "bea@example.org";
	std::string text = "first line\n.\n";
	for (int i = 0; i < 3000; i++) text += "a long body with {braces} (and parentheses) \"quotes\" \xc3\xb1\n";
	d.text = text;
	unsigned long exists = 99;
	CHECK(imap.select("INBOX", exists) && exists == 0);
	for (const char *subject : {"one (1)", "two {2}", "three \"3\""}) {
		d.subject = subject;
		CHECK(imap.append("INBOX", compose_message(d)));
	}
	CHECK(imap.select("INBOX", exists) && exists == 3);
	std::vector<Header> headers;
	CHECK(imap.headers(exists, 2, headers) && headers.size() == 2);
	CHECK(imap.headers(exists, 200, headers) && headers.size() == 3);
	if (headers.size() == 3) {
		CHECK(parse_message(headers[0].fields).subject == "one (1)");
		CHECK(parse_message(headers[2].fields).subject == "three \"3\"");
		std::string raw;
		CHECK(imap.message(headers[1].uid, raw));
		const Message m = parse_message(raw);
		CHECK(m.subject == "two {2}" && m.text.rfind("first line\n.\n", 0) == 0 && m.text.size() >= text.size() - 1);
		CHECK(imap.mark_seen(headers[1].uid));
		CHECK(imap.remove(headers[0].uid, trash));
		CHECK(imap.select("INBOX", exists) && exists == 2);
		CHECK(imap.select(trash, exists) && exists == 1);
		CHECK(imap.headers(exists, 10, headers) && headers.size() == 1);
		if (headers.size() == 1) CHECK(imap.remove(headers[0].uid, ""));
		CHECK(imap.select(trash, exists) && exists == 0);
		CHECK(!imap.message(12345, raw));
	}
	CHECK(!imap.select("no such folder", exists) && imap.connected());
	CHECK(imap.alive());

	std::string error;
	const Server smtp{"localhost", "ana", smtp_port, Security::None};
	CHECK(send_message(smtp, password, "ana@example.org", {"bea@example.org", "c@example.org"}, compose_message(d), error));
	if (!error.empty()) std::printf("%s\n", error.c_str());
	CHECK(!send_message({"example.invalid", "ana", 25, Security::None}, password, "a@b", {"c@d"}, "x", error));

	test_oauth(imap_port, smtp_port, std::atoi(argv[4]));

	std::printf("%s\n", failed ? "FAILED" : "OK");
	return failed != 0;
}
