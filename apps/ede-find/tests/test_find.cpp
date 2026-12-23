// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "find.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace fs = std::filesystem;
using find::Query;

static int failures = 0;
#define CHECK(c) \
	do { \
		if (!(c)) std::printf("FAIL line %d: %s\n", __LINE__, #c), failures++; \
	} while (0)

static void write(const fs::path &p, const char *text) { std::ofstream(p) << text; }

// the names found, sorted, relative to the folder
static std::string run(const Query &q, const std::string &program) {
	find::Search search;
	std::vector<find::Entry> found;
	if (!search.start(q, program)) return "<not started>";
	while (!search.poll(found)) usleep(2000);
	std::vector<std::string> names;
	for (const auto &e : found) names.push_back(e.path.substr(q.folder.size() + 1));
	std::sort(names.begin(), names.end());
	std::string out;
	for (const auto &n : names) out += n + ";";
	return out;
}

int main() {
	CHECK(find::name_pattern("abc") == "*abc*");
	CHECK(find::name_pattern("*.txt") == "*.txt");
	CHECK(find::name_pattern("a[1]") == "*a\\[1\\]*");
	CHECK(find::printable("a\nb\xff") == "a?b?");
	CHECK(find::printable("a\xc3\xb1o") == "a\xc3\xb1o");

	char pattern[] = "/tmp/ede-find-XXXXXX";
	const fs::path dir = mkdtemp(pattern);
	fs::create_directories(dir / "docs/.hidden");
	fs::create_directory(dir / "Reports");
	write(dir / "docs/report one.txt", "the Secret word\n");
	write(dir / "docs/notes [1].md", "nothing\n");
	write(dir / "docs/.hidden/report.txt", "secret\n");
	write(dir / "Reports/a\xc3\xb1o.txt", "secret\n");
	write(dir / "-exec", "x\n");
	write(dir / "old report", "x\n");
	const timespec old[2] = {{0, 0}, {std::time(nullptr) - 40 * 86400, 0}};
	utimensat(AT_FDCWD, (dir / "old report").c_str(), old, 0);

	Query q;
	q.folder = dir.string();
	q.name = "report";
	CHECK(run(q, "find") == "Reports;docs/report one.txt;old report;");
	q.match_case = true;
	CHECK(run(q, "find") == "docs/report one.txt;old report;");
	q.match_case = false;
	q.hidden = true;
	CHECK(run(q, "find") == "Reports;docs/.hidden/report.txt;docs/report one.txt;old report;");
	q.hidden = false;
	q.type = find::Type::FILES;
	q.days = 30;
	CHECK(run(q, "find") == "docs/report one.txt;");
	q.type = find::Type::FOLDERS;
	CHECK(run(q, "find") == "Reports;");
	q = Query{};
	q.folder = dir.string();
	q.name = "[1]";
	CHECK(run(q, "find") == "docs/notes [1].md;");
	q.name = "A\xc3\x91O";
	CHECK(run(q, "find") == "Reports/a\xc3\xb1o.txt;");
	q.name = "-exec";
	CHECK(run(q, "find") == "-exec;");
	q.name = "";
	q.text = "secret";
	CHECK(run(q, "find") == "Reports/a\xc3\xb1o.txt;docs/report one.txt;");
	q.match_case = true;
	CHECK(run(q, "find") == "Reports/a\xc3\xb1o.txt;");
	q.text = "$(reboot); '";
	CHECK(run(q, "find") == "");
	CHECK(!find::index_can_answer(q));

	// plocate over an index of the test folder
	const std::string db = (dir / "../").lexically_normal().string() + dir.filename().string() + ".db";
	const std::string make = "updatedb -l 0 --prunepaths= --prunefs= -U '" + dir.string() + "' -o '" + db + "' 2>/dev/null";
	if (std::system(make.c_str()) == 0) {
		const std::string script = (dir / ".plocate").string();
		write(script, ("#!/bin/sh\nexec plocate -d '" + db + "' \"$@\"\n").c_str());
		chmod(script.c_str(), 0700);
		Query i;
		i.folder = dir.string();
		i.name = "report";
		i.index = true;
		CHECK(find::index_can_answer(i));
		CHECK(run(i, script) == "Reports;docs/report one.txt;old report;");
		fs::remove(dir / "old report");  // gone since the index was made
		i.name = "*.txt";
		i.days = 30;
		CHECK(run(i, script) == "Reports/a\xc3\xb1o.txt;docs/report one.txt;");
		i.name = "[1]";
		CHECK(run(i, script) == "docs/notes [1].md;");
	} else {
		std::printf("SKIP: no updatedb/plocate, the index is not tested\n");
	}

	// stopping does not wait
	Query all;
	all.folder = "/";
	find::Search search;
	CHECK(search.start(all, "find"));
	search.stop();
	CHECK(!search.running());
	CHECK(!search.start(all, ""));

	fs::remove_all(dir);
	fs::remove(db);
	std::printf("%s\n", failures ? "FAILED" : "OK");
	return failures != 0;
}
