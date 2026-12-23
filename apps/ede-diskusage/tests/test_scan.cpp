// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// The scan on a real folder made for the test.

#include "scan.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

namespace fs = std::filesystem;
using namespace diskusage;

static int failures = 0;
#define CHECK(what) \
	do { \
		if (!(what)) { \
			std::printf("%s:%d: %s\n", __FILE__, __LINE__, #what); \
			failures++; \
		} \
	} while (0)

static void write(const fs::path &file, std::size_t bytes) {
	std::ofstream out(file, std::ios::binary);
	out << std::string(bytes, 'x');
}

static const Node *child(const Node &node, const std::string &name) {
	for (const auto &c : node.children)
		if (c->name == name) return c.get();
	return nullptr;
}

static std::uint64_t used(const fs::path &path) {
	struct stat st;
	return lstat(path.c_str(), &st) == 0 ? std::uint64_t(st.st_blocks) * 512 : 0;
}

int main() {
	char pattern[] = "/tmp/ede-diskusage-test.XXXXXX";
	const char *made = mkdtemp(pattern);
	if (!made) return 1;
	const fs::path top = made;
	fs::create_directories(top / "big" / "inner");
	fs::create_directory(top / "small");
	fs::create_directory(top / "many");
	write(top / "big" / "inner" / "data", 300000);
	write(top / "small" / "note", 10);
	write(top / "file", 50000);
	fs::create_hard_link(top / "file", top / "again");
	fs::create_directory_symlink(top / "big", top / "link");
	for (int i = 0; i < 10; i++) write(top / "many" / ("f" + std::to_string(i)), 5000);

	{
		Progress progress;
		const Result r = scan(top.string(), progress);
		CHECK(r.root && r.error == 0 && r.unreadable == 0);
		const Node &root = *r.root;
		// every folder and file once: the second name takes nothing and the link is not followed
		std::uint64_t expected = used(top);
		std::uint64_t linked = 0;
		for (const auto &e : fs::recursive_directory_iterator(top)) {
			if (e.path().filename() == "file" || e.path().filename() == "again") linked = used(e.path());
			else expected += used(e.path());
		}
		CHECK(root.size == expected + linked);
		CHECK(root.files == 15);
		CHECK(progress.bytes == root.size - used(top));
		CHECK(!root.children.empty() && root.children.front()->name == "big");  // the largest first
		const Node *link = child(root, "link");
		CHECK(link && link->kind == Kind::File && link->children.empty());
		const Node *file = child(root, "file"), *again = child(root, "again");
		CHECK(file && again && file->size + again->size == linked);
		const Node *inner = child(*child(root, "big"), "inner");
		CHECK(inner && path_of(*inner->children.front()) == (top / "big" / "inner" / "data").string());
	}
	{
		Progress progress;
		Limits limits;
		limits.files_per_folder = 3;
		const Result r = scan(top.string(), progress, limits);
		const Node *many = child(*r.root, "many");
		CHECK(many && many->children.size() == 4 && many->files == 10);
		std::uint64_t sum = used(top / "many");
		bool rest = false;
		for (const auto &c : many->children) {
			sum += c->size;
			if (c->kind == Kind::SmallFiles) {
				rest = c->files == 7 && path_of(*c) == (top / "many").string();
			}
		}
		CHECK(rest && sum == many->size);
	}
	{
		Progress progress;
		Limits limits;
		limits.depth = 1;
		const Result r = scan(top.string(), progress, limits);
		CHECK(r.unreadable == 1 && child(*child(*r.root, "big"), "inner")->unreadable);
	}
	if (geteuid() != 0) {
		chmod((top / "small").c_str(), 0);
		Progress progress;
		const Result r = scan(top.string(), progress);
		CHECK(r.root && r.unreadable == 1 && child(*r.root, "small")->unreadable);
		chmod((top / "small").c_str(), 0755);
	}
	{
		Progress progress;
		progress.cancel = true;
		CHECK(!scan(top.string(), progress).root);
		Progress other;
		const Result r = scan((top / "missing").string(), other);
		CHECK(!r.root && r.error != 0);
		CHECK(!scan((top / "file").string(), other).root);
	}

	CHECK(printable("a\nb") == "a?b");
	CHECK(printable("\xc3\xb1 \xff \xc0\xaf") == "\xc3\xb1 ? ??");

	std::error_code error;
	fs::remove_all(top, error);
	if (failures) std::printf("%d failures\n", failures);
	return failures ? 1 : 0;
}
