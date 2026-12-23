// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "connection.h"
#include "vnc.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

using namespace remote;

static int failures = 0;
#define CHECK(x)                                               \
	do {                                                       \
		if (!(x)) {                                            \
			std::printf("line %d: %s\n", __LINE__, #x);        \
			++failures;                                        \
		}                                                      \
	} while (0)

static std::string parsed(const char *address, Protocol p) {
	Target t;
	return parse_address(address, p, t) ? t.host + " " + std::to_string(t.port) : "-";
}

int main() {
	const Protocol rdp = Protocol::RDP, vnc = Protocol::VNC;
	CHECK(parsed("office", rdp) == "office 3389");
	CHECK(parsed("office:13389", rdp) == "office 13389");
	CHECK(parsed("office", vnc) == "office 5900");
	CHECK(parsed("office:1", vnc) == "office 5901");
	CHECK(parsed("office::1", vnc) == "office 1");
	CHECK(parsed("office:5905", vnc) == "office 5905");
	CHECK(parsed("fe80::1", rdp) == "fe80::1 3389");
	CHECK(parsed("[fe80::1]:4000", rdp) == "fe80::1 4000");
	for (const char *bad : {"", " ", "a b", "-x", "/v:evil", "host:", "host:99999", "host:x", "host:-1", "[::1",
	                        "host\n/p:x", ":5900"})
		CHECK(parsed(bad, rdp) == "-");

	Connection c;
	CHECK(parse_url("rdp://ana:secret@office:3390/", c));
	CHECK(c.user == "ana" && c.address == "office:3390" && c.protocol == rdp);
	CHECK(parse_url("vnc://office:5901", c) && c.address == "office::5901");
	CHECK(parse_url("vnc://[::1]:7", c) && parsed(c.address.c_str(), vnc) == "::1 7");
	CHECK(!parse_url("http://office", c) && !parse_url("vnc://", c));

	Connection a;
	a.name = "Office = [1]";
	a.address = "office";
	a.user = "ana";
	a.full_screen = true;
	a.clipboard = false;
	Connection bad = a;
	bad.user = "x\ny=1";
	CHECK(!valid(bad));
	const auto back = read_connections(write_connections({a, bad}));
	CHECK(back.size() == 1 && back[0].name == a.name && back[0].user == "ana" && back[0].full_screen &&
	      !back[0].clipboard && back[0].sound);
	CHECK(read_connections("garbage\n[connection]\nname=x\n").empty());

	char dir[] = "/tmp/ede-remote-test-XXXXXX";
	CHECK(mkdtemp(dir));
	const std::string path = std::string(dir) + "/sub/list";
	CHECK(save_file(path, {a}));
	struct stat st {};
	CHECK(stat(path.c_str(), &st) == 0 && (st.st_mode & 0777) == 0600);
	CHECK(load_file(path).size() == 1);
	CHECK(load_file(std::string(dir) + "/none").empty());
	unlink(path.c_str());
	rmdir((std::string(dir) + "/sub").c_str());
	rmdir(dir);

	a.share_home = true;
	const std::string args = rdp_arguments(a, "p w,d", "/home/ana", 800, 600);
	CHECK(args.find("/v:office:3389\n/u:ana\n/p:p w,d\n/cert:tofu\n/f\n") == 0);
	CHECK(args.find("-clipboard\n/sound\n/drive:home,/home/ana\n") != std::string::npos);
	CHECK(rdp_arguments(a, "two\nlines", "/home/ana", 800, 600).empty());
	CHECK(rdp_arguments(a, "p", "/home/a,b", 800, 600).find("/drive") == std::string::npos);

	a.full_screen = false;
	CHECK(rdp_arguments(a, "p", "/h", 800, 600).find("/size:800x600\n") != std::string::npos);

	CHECK(rdp_error("x ERRCONNECT_LOGON_FAILURE [0x00020014]") == RdpError::LOGON);
	CHECK(rdp_error("ERRCONNECT_DNS_NAME_NOT_FOUND") == RdpError::UNREACHABLE);
	CHECK(rdp_error("ERRCONNECT_CONNECT_CANCELLED") == RdpError::NONE);
	CHECK(rdp_error("x - [freerdp_tls_handshake]: certificate not trusted, aborting.\nERRCONNECT_TLS_CONNECT_FAILED") ==
	      RdpError::CERTIFICATE);
	CHECK(rdp_error("all fine") == RdpError::NONE);

	CHECK(keysym_of_char('a') == 'a' && keysym_of_char(0xf1) == 0xf1 && keysym_of_char(0x20ac) == 0x010020ac);
	CHECK(keysym_of_char('\r') == 0xff0d);
	CHECK(latin1_from_utf8("a\xc3\xb1\xe2\x82\xac!") == "a\xf1?!");
	CHECK(utf8_from_latin1("a\xf1") == "a\xc3\xb1");
	CHECK(latin1_from_utf8("\xc3") == "?");

	return failures ? 1 : 0;
}
