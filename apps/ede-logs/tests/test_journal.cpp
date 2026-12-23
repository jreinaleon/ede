// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "journal.h"

#include <algorithm>
#include <clocale>
#include <cstdio>
#include <poll.h>

using namespace logs;

namespace {

int failures = 0;

#define CHECK(x)                                                 \
	do {                                                         \
		if (!(x)) {                                              \
			std::printf("line %d: failed: %s\n", __LINE__, #x);  \
			failures++;                                          \
		}                                                        \
	} while (0)

bool has(const std::vector<std::string> &args, const std::string &one) {
	return std::find(args.begin(), args.end(), one) != args.end();
}

void test_arguments() {
	Query q;
	auto a = arguments(q);
	CHECK(has(a, "--output=json") && has(a, "--boot=0") && has(a, "--lines=5000"));
	CHECK(!has(a, "--follow") && !has(a, "--priority=7") && !has(a, "--system"));

	q.boot = Boot::Previous;
	q.priority = 3;
	q.source = Source::Kernel;
	q.program = "sshd";
	q.search = "a.b (c)";
	a = arguments(q);
	CHECK(has(a, "--boot=-1") && has(a, "--priority=3") && has(a, "_TRANSPORT=kernel"));
	CHECK(has(a, "SYSLOG_IDENTIFIER=sshd") && has(a, "--grep=a\\.b\\ \\(c\\)"));

	q = Query();
	q.boot = Boot::All;
	a = arguments(q);
	CHECK(std::none_of(a.begin(), a.end(), [](const std::string &s) { return s.starts_with("--boot"); }));
	q.follow = true;
	a = arguments(q);
	CHECK(has(a, "--follow") && has(a, "--boot=all"));
}

void test_search() {
	CHECK(matches("Error Mounting a.b", "mounting A.B") && matches("x", ""));
	CHECK(!matches("abc", "a.c"));
	if (std::setlocale(LC_CTYPE, "C.UTF-8")) CHECK(matches("CONEXI\xc3\x93N", "conexi\xc3\xb3n"));
	Query q;
	q.follow = true;
	q.search = "x";
	q.since = 1700000000000123;
	const auto a = arguments(q);
	CHECK(has(a, "--lines=all") && has(a, "--since=@1700000000.000123") && has(a, "--follow"));
	CHECK(std::none_of(a.begin(), a.end(), [](const std::string &s) { return s.starts_with("--grep"); }));
}

void test_parse() {
	auto e = parse_entry(R"({"__REALTIME_TIMESTAMP":"1700000000123456","PRIORITY":"3",)"
	                     R"("SYSLOG_IDENTIFIER":"sshd","MESSAGE":"no \u001b[31mway\u001b[0m\u0007"})");
	CHECK(e && e->time == 1700000000123456 && e->priority == 3 && e->program == "sshd" && e->message == "no way");
	// bytes that are not UTF-8, and no identifier
	e = parse_entry(R"({"_COMM":"x","PRIORITY":"99","MESSAGE":[72,105,255]})");
	CHECK(e && e->program == "x" && e->identifier.empty() && e->priority == 6 && e->message == "Hi\xef\xbf\xbd");
	// a field given twice, and one too large
	e = parse_entry(R"({"MESSAGE":["one","two"]})");
	CHECK(e && e->message == "one\ntwo");
	e = parse_entry(R"({"MESSAGE":null})");
	CHECK(e && e->message.empty());
	CHECK(!parse_entry("-- No entries --") && !parse_entry("{broken") && !parse_entry(""));
	const auto f = fields(R"({"B":"2","A":"1"})");
	CHECK(f.size() == 2 && f[0].first == "A" && f[1].second == "2");
	CHECK(printable("\xc0\xaf") == "\xef\xbf\xbd\xef\xbf\xbd" && printable("a\tb\nc\r") == "a\tb\nc");
}

std::vector<std::string> run(Reader &reader) {
	std::vector<std::string> lines;
	for (;;) {
		pollfd p{reader.out(), POLLIN, 0};
		if (poll(&p, 1, 5000) <= 0 || !reader.read_lines(lines)) return lines;
		reader.errors();
	}
}

void test_reader() {
	Reader reader;
	CHECK(reader.start("sh", {"-c", "printf 'one\\ntw'; sleep 0.2; printf 'o\\nrest'; echo bad >&2; exit 3"}));
	auto lines = run(reader);
	CHECK(lines.size() == 2 && lines[0] == "one" && lines[1] == "two");
	CHECK(reader.errors() == "bad\n");
	CHECK(reader.finish() == 3);

	// a line too long is left out, the next one is read
	CHECK(reader.start("sh", {"-c", "head -c 3000000 /dev/zero | tr '\\0' a; echo; echo after"}));
	lines = run(reader);
	CHECK(lines.size() == 1 && lines[0] == "after");
	CHECK(reader.finish() == 0);

	CHECK(!reader.start("/nonexistent/journalctl", {}));
	// one that never ends is stopped
	CHECK(reader.start("sleep", {"60"}));
	reader.stop();
	CHECK(reader.out() == -1);
}

}  // namespace

int main() {
	test_arguments();
	test_search();
	test_parse();
	test_reader();
	std::printf("%d failures\n", failures);
	return failures ? 1 : 0;
}
