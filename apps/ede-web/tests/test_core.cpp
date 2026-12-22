// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "address.h"
#include "library.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <unistd.h>

static int failures = 0;
#define CHECK(x) \
	do { \
		if (!(x)) { \
			std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); \
			failures++; \
		} \
	} while (0)

int main() {
	using web::address_of;
	const std::string s = "https://search.example/?q=%s&x=1";
	CHECK(address_of("example.org", s) == "https://example.org");
	CHECK(address_of("  example.org/a?b=c ", s) == "https://example.org/a?b=c");
	CHECK(address_of("http://a.b", s) == "http://a.b");
	CHECK(address_of("HTTPS://A.B", s) == "HTTPS://A.B");
	CHECK(address_of("localhost:8080/x", s) == "http://localhost:8080/x");
	CHECK(address_of("127.0.0.1", s) == "http://127.0.0.1");
	CHECK(address_of("[::1]:80", s) == "http://[::1]:80");
	CHECK(address_of("about:blank", s) == "about:blank");
	CHECK(address_of("/tmp/a file#1.html", s) == "file:///tmp/a%20file%231.html");
	CHECK(address_of("two words", s) == "https://search.example/?q=two%20words&x=1");
	CHECK(address_of("wayland", s) == "https://search.example/?q=wayland&x=1");
	CHECK(address_of("what is 1.5", s) == "https://search.example/?q=what%20is%201.5&x=1");
	CHECK(address_of("javascript:alert(1)", s).rfind("https://search.example/", 0) == 0);
	CHECK(address_of("word", "") == "https://word");
	CHECK(address_of("   ", s).empty());
	CHECK(web::web_scheme("https://a"));
	CHECK(!web::web_scheme("file:///etc/passwd"));
	CHECK(!web::web_scheme("mailto:a@b"));

	char tmp[] = "/tmp/ede-web-test.XXXXXX";
	if (!mkdtemp(tmp)) return 1;
	const std::filesystem::path dir = tmp;
	{
		web::Bookmarks b(dir / "sub" / "bookmarks.tsv");
		CHECK(b.add("https://a", "A\ttab\nand line"));
		CHECK(b.add("https://b", "B"));
		CHECK(b.add("https://a", "A again"));
		CHECK(!b.add("https://bad\nline", "x"));
		CHECK(b.remove("https://b"));
		CHECK(!b.remove("https://b"));
	}
	{
		web::Bookmarks b(dir / "sub" / "bookmarks.tsv");
		CHECK(b.all().size() == 1 && b.all()[0].title == "A again" && b.has("https://a"));
	}
	{
		web::History h(dir / "history.tsv", 3);
		h.visit("https://1", "", 10);
		h.visit("https://1", "One", 11);
		h.visit("about:blank", "", 12);
		h.visit("https://2", "Two", 13);
		h.visit("https://3", "Three", 14);
		h.visit("https://2", "Two", 15);
		CHECK(h.all().size() == 3 && h.all()[0].uri == "https://2");
		CHECK(h.matching("https://", 10).size() == 2);
		CHECK(h.matching("Two", 10).size() == 1);
		CHECK(h.save());
	}
	{
		std::ofstream(dir / "history.tsv", std::ios::app) << "garbage\nx\ty\tz\n";
		web::History h(dir / "history.tsv", 2);
		CHECK(h.all().size() == 2 && h.all()[1].time == 15);
		h.set_limit(0);
		h.visit("https://4", "", 16);
		CHECK(h.all().empty());
	}
	std::filesystem::remove_all(dir);
	if (!failures) std::printf("all tests passed\n");
	return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
