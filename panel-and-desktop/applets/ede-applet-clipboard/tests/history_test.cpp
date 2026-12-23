// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "../History.h"

#include <cassert>
#include <chrono>
#include <cstdio>
#include <string>

using namespace edclip;

int main() {
	const auto list = parse_list("3\thello world\n"
	                             "2\t[[ binary data 12 KiB png 640x480 ]]\n"
	                             "junk\n"
	                             "x\tnot a number\n"
	                             "1\t[[ binary data but this is text\n", 10);
	assert(list.size() == 3);
	assert(list[0].id == "3" && list[0].preview == "hello world" && list[0].image.empty());
	assert(list[1].image == "png" && list[1].size == "12 KiB" && list[1].dimensions == "640x480");
	assert(list[2].image.empty() && list[2].preview == "[[ binary data but this is text");
	assert(parse_list("2\ta\n1\tb\n", 1).size() == 1);
	assert(parse_list("", 5).empty());

	assert(shorten("abc", 3) == "abc");
	assert(shorten("abcd", 3) == "abc\xe2\x80\xa6");
	assert(shorten("\xc3\xb1\xc3\xb1", 1) == "\xc3\xb1\xe2\x80\xa6");
	assert(shorten("a\tb\x01", 9) == "a b ");
	assert(shorten("ab\xc3", 9) == "ab");      /* a character cut in half */
	assert(shorten("\xff" "a\x80", 9) == "a"); /* bytes that are no character */
	assert(escape_label("a&b@c") == "a&&b@@c");

	assert(in_path("sh") && !in_path("ede-no-such-program"));

	std::string out;
	assert(run({"cat"}, "some text", &out) && out == "some text");
	const std::string big(4u << 20, 'x'); /* larger than a pipe, both ways */
	assert(run({"cat"}, big, &out) && out == big);
	assert(run({"true"}, big));            /* does not read its input: no SIGPIPE */
	assert(!run({"false"}));
	assert(!run({"ede-no-such-program"}));
	const auto start = std::chrono::steady_clock::now();
	assert(!run({"sleep", "30"}, {}, &out, std::chrono::milliseconds(200)));
	assert(!run({"sleep", "30"}, {}, nullptr, std::chrono::milliseconds(200)));
	assert(std::chrono::steady_clock::now() - start < std::chrono::seconds(5));

	Child child;
	assert(!child.running());
	assert(child.start({"sleep", "30"}) && child.running());
	child.stop();
	assert(!child.running());

	puts("history: ok");
}
