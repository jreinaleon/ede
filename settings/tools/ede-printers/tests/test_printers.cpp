// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// The parts of the core that need no server; with CUPS_SERVER pointing to nothing, that it says so

#include "printers.h"

#include <cstdio>
#include <cstdlib>

static int failures;
#define CHECK(x) \
	do { \
		if (!(x)) { \
			std::printf("FAILED line %d: %s\n", __LINE__, #x); \
			failures++; \
		} \
	} while (0)

int main() {
	using namespace printers;
	CHECK(valid_name("HP_LaserJet-200.colour"));
	CHECK(valid_name("Impresi\xc3\xb3n"));
	for (const char *bad : {"", "a b", "a/b", "a#b", "a?b", "a\\b", "a'b", "a\"b", "a\tb"}) CHECK(!valid_name(bad));
	CHECK(!valid_name(std::string(128, 'a')));

	CHECK(suggest_name("HP LaserJet (192.168.1.3)") == "HP_LaserJet_192.168.1.3");
	CHECK(suggest_name("   ") == "printer");
	for (const std::string &from : {std::string(200, 'x'), std::string("a") + std::string(100, '/') + "b'#?"})
		CHECK(valid_name(suggest_name(from)));
	std::string accents;
	for (int i = 0; i < 80; i++) accents += "\xc3\xb1";
	CHECK(valid_name(suggest_name(accents)));

	CHECK(media_label("iso_a4_210x297mm") == "A4 (210 × 297 mm)");
	CHECK(media_label("na_letter_8.5x11in") == "Letter (8.5 × 11 in)");
	CHECK(media_label("na_index-4x6_4x6in") == "Index 4x6 (4 × 6 in)");
	for (const char *odd : {"A4", "a_b", "a_b_c", "iso__mm", ""}) CHECK(media_label(odd) == odd);

	CHECK(driverless_uri("ipp://printer/ipp/print"));
	CHECK(driverless_uri("dnssd://HP._ipp._tcp.local/"));
	CHECK(!driverless_uri("socket://10.0.0.2"));
	CHECK(!driverless_uri("usb://HP/LaserJet"));

	setenv("CUPS_SERVER", "/nonexistent/cups.sock", 1);
	Server server;
	std::vector<Printer> list;
	std::string standard;
	const Status status = server.list(list, standard);
	CHECK(!status && status.error.empty() && list.empty());
	CHECK(!server.cancel(1));
	CHECK(!server.add({"bad name", "ipp://x/", "", "", "everywhere"}));

	std::printf(failures ? "%d failures\n" : "OK\n", failures);
	return failures != 0;
}
