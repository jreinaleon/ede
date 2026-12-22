// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Messages, folder names, addresses and the address book, without any server.

#include "contacts.h"
#include "imap.h"
#include "message.h"
#include "oauth.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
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

static bool has(const std::string &s, const char *part) { return s.find(part) != std::string::npos; }

int main() {
	init_messages();

	CHECK(decode_folder_name("INBOX") == "INBOX");
	CHECK(decode_folder_name("Env&AO0-os &- m&AOE-s") == "Env\xc3\xados & m\xc3\xa1s");
	CHECK(decode_folder_name("broken&AA") == "broken&AA");

	// encoded headers, another charset, alternative bodies and an attachment with a path
	const Message m = parse_message(
	    "From: =?iso-8859-1?q?Jos=E9?= <jose@example.org>\r\nTo: a@example.org, Bea <b@example.org>\r\n"
	    "Subject: =?utf-8?b?UmV1bmnDs24=?=\r\nDate: Tue, 22 Dec 2026 10:00:00 +0100\r\nMessage-ID: <1@example.org>\r\n"
	    "MIME-Version: 1.0\r\nContent-Type: multipart/mixed; boundary=x\r\n\r\n"
	    "--x\r\nContent-Type: multipart/alternative; boundary=y\r\n\r\n"
	    "--y\r\nContent-Type: text/plain; charset=iso-8859-1\r\nContent-Transfer-Encoding: quoted-printable\r\n\r\n"
	    "Ma=F1ana a las 10\r\n--y\r\nContent-Type: text/html\r\n\r\n<p>html</p>\r\n--y--\r\n"
	    "--x\r\nContent-Type: application/octet-stream\r\nContent-Disposition: attachment; filename=\"../../.bashrc\"\r\n"
	    "Content-Transfer-Encoding: base64\r\n\r\naG9sYQ==\r\n--x--\r\n");
	CHECK(has(m.from, "Jos\xc3\xa9") && has(m.to, "b@example.org"));
	CHECK(m.subject == "Reuni\xc3\xb3n" && m.message_id == "1@example.org");
	CHECK(m.date == 1797930000);
	CHECK(m.text == "Ma\xc3\xb1""ana a las 10");
	CHECK(m.attachments.size() == 1 && m.attachments[0].data == "hola");
	CHECK(safe_file_name(m.attachments[0].name) == "bashrc");
	CHECK(safe_file_name("..") == "attachment" && safe_file_name("a\nb") == "ab");

	// only HTML
	const Message h = parse_message("Content-Type: text/html; charset=utf-8\r\n\r\n<html><head><style>p{}</style></head>"
	                                "<body><p>One &amp; two</p><script>bad()</script><ul><li>x</li><li>y&#33;</li></ul></body>");
	CHECK(h.text == "One & two\n\n- x\n- y!");
	CHECK(parse_message("").subject.empty());
	CHECK(parse_message("garbage without headers").attachments.empty());

	Draft d;
	d.from_name = "Jos\xc3\xa9";
	d.from_address = "jose@example.org";
	d.to = "Ana <ana@example.org>";
	d.cc = "b@example.org";
	d.bcc = "hidden@example.org";
	d.subject = "Hola\r\nBcc: injected@example.org";
	d.text = "L\xc3\xadnea uno\n.\nfin\n";
	d.in_reply_to = "1@example.org";
	d.attachments.push_back({"notas \xc3\xb1.txt", "", std::string("\0\1\2", 3)});
	const std::string raw = compose_message(d);
	CHECK(!has(raw, "hidden@example.org") && !has(raw, "\r\nBcc:") && has(raw, "In-Reply-To: <1@example.org>\r\n"));
	const Message back = parse_message(raw);
	CHECK(back.text == "L\xc3\xadnea uno\n.\nfin\n" || back.text == "L\xc3\xadnea uno\n.\nfin");
	CHECK(back.attachments.size() == 1 && back.attachments[0].data.size() == 3);
	CHECK(back.attachments[0].name == "notas \xc3\xb1.txt" && has(back.to, "ana@example.org"));

	const auto a = addresses("Ana <ana@example.org>, bad, grupo: c@example.org, d@example.org;");
	CHECK(a.size() == 3 && a[0] == "ana@example.org");
	for (const auto &one : addresses("x@y\r\nRCPT TO:<z@w>")) CHECK(one.find_first_of("\r\n <>") == std::string::npos);
	CHECK(quoted("a\n> b\n") == "> a\n>> b\n");

	char dir[] = "/tmp/ede-mail-test.XXXXXX";
	CHECK(mkdtemp(dir));
	const std::string book = std::string(dir) + "/sub/contacts.csv";
	CHECK(load_contacts(book).empty());
	CHECK(remember_contacts(book, {{"Ana, la de Lugo", "ana@example.org"}}));
	CHECK(remember_contacts(book, {{"", "ANA@example.org"}, {"Bea", "b@example.org"}}));
	const auto c = load_contacts(book);
	CHECK(c.size() == 2 && c[0].name == "Ana, la de Lugo" && c[1].address == "b@example.org");
	std::remove(book.c_str());
	rmdir((std::string(dir) + "/sub").c_str());
	rmdir(dir);

	// the example of Microsoft's documentation and the one of RFC 7636
	CHECK(mail::xoauth2("test@contoso.onmicrosoft.com", "EwBAAl3BAAUFFpUAo7J3Ve0bjLBWZWCclRC3EoAA") ==
	      "dXNlcj10ZXN0QGNvbnRvc28ub25taWNyb3NvZnQuY29tAWF1dGg9QmVhcmVyIEV3QkFBbDNCQUFVRkZwVUFvN0ozVmUwYmpMQldaV0NjbFJD"
	      "M0VvQUEBAQ==");
	CHECK(mail::challenge_of("dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk") == "E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM");

	std::printf("%s\n", failed ? "FAILED" : "OK");
	return failed != 0;
}
