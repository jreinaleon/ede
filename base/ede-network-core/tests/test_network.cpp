// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

/* The parts that need no NetworkManager: text, validation and the settings of a connection. */

#include "NetworkClient.h"

#include <cstdio>

using namespace ednet;

static int failures = 0;
#define CHECK(x) \
	do { if(!(x)) { std::printf("%s:%d: failed: %s\n", __FILE__, __LINE__, #x); failures++; } } while(0)

int main() {
	CHECK(printable("caf\xc3\xa9") == "caf\xc3\xa9");
	CHECK(printable(std::string("a\0b\n", 4)) == "a?b?");
	CHECK(printable("\xff\xc3") == "??");
	CHECK(printable("\xc0\xaf") == "??");         /* overlong */
	CHECK(printable("\xed\xa0\x80") == "???");    /* surrogate */

	CHECK(valid_ipv4("192.168.1.2"));
	CHECK(!valid_ipv4("192.168.1"));
	CHECK(!valid_ipv4("1.2.3.256"));
	CHECK(!valid_password("short", Security::Password));
	CHECK(valid_password("longenough", Security::Password));
	CHECK(valid_password(std::string(64, 'a'), Security::Password));
	CHECK(!valid_password(std::string(64, 'z'), Security::Password));
	CHECK(valid_password("x", Security::Sae));

	Edit e;
	CHECK(invalid_field(e, Security::Open).empty());
	e.manual = true;
	CHECK(invalid_field(e, Security::Open) == "address");
	e.address = "10.0.0.2";
	e.prefix = 33;
	CHECK(invalid_field(e, Security::Open) == "prefix");
	e.prefix = 24;
	e.gateway = "x";
	CHECK(invalid_field(e, Security::Open) == "gateway");
	e.gateway = "10.0.0.1";
	e.dns = {"1.1.1.1", "nope"};
	CHECK(invalid_field(e, Security::Open) == "dns");
	e.dns = {"1.1.1.1", "9.9.9.9"};
	CHECK(invalid_field(e, Security::Open).empty());

	/* a new Wi-Fi profile, then an edit that round-trips through the settings */
	Settings s = wifi_settings("Home", Security::Password, "secretsecret", true);
	CHECK(s.count("802-11-wireless-security") == 1);
	CHECK(s["802-11-wireless"].count("hidden") == 1);
	CHECK(wifi_settings("Cafe", Security::Open, "", false).count("802-11-wireless-security") == 0);
	e.id = "Home network";
	e.autoconnect = false;
	apply_edit(s, e);
	const Edit r = edit_from_settings(s);
	CHECK(r.id == "Home network" && !r.autoconnect && r.manual);
	CHECK(r.address == "10.0.0.2" && r.prefix == 24 && r.gateway == "10.0.0.1");
	CHECK(r.dns == e.dns);
	CHECK(s["802-11-wireless-security"]["psk"].get<std::string>() == "secretsecret");

	/* a change of name leaves an IPv4 method the dialog does not offer */
	Settings shared;
	shared["ipv4"]["method"] = sdbus::Variant{std::string("shared")};
	Edit rename = edit_from_settings(shared);
	rename.id = "Hotspot";
	apply_edit(shared, rename);
	CHECK(shared["ipv4"]["method"].get<std::string>() == "shared");

	/* back to automatic: no address and no DNS of its own remain */
	Edit automatic = r;
	automatic.manual = false;
	automatic.dns.clear();
	apply_edit(s, automatic);
	CHECK(s["ipv4"]["method"].get<std::string>() == "auto");
	CHECK(s["ipv4"].count("address-data") == 0 && s["ipv4"].count("dns") == 0);

	if(failures) return 1;
	std::printf("ok\n");
	return 0;
}
