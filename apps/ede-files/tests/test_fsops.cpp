// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "fsops.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

#define CHECK(x) \
	do { if (!(x)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); return 1; } } while (0)

static void write(const std::string& path) { std::ofstream(path) << "x"; }

static bool has(const std::vector<std::string>& list, const std::string& path) {
	return std::find(list.begin(), list.end(), path) != list.end();
}

int main() {
	char pattern[] = "/tmp/ede-fsops-XXXXXX";
	CHECK(mkdtemp(pattern));
	const std::string root = std::string(pattern) + '/';
	const std::string keep = root + "keep/", tree = root + "tree/";
	fs::create_directories(keep);
	fs::create_directories(tree + "sub");
	write(keep + "precious");
	write(tree + "sub/file");
	fs::create_directory_symlink(keep, tree + "sub/link");
	fs::create_directory_symlink(keep, root + "shortcut");

	const auto remove = [](const std::vector<std::string>& list) {
		int errors = 0;
		remove_listed(list, [&](const std::string&, bool, int) { errors++; });
		return errors;
	};

	// copying follows the link
	std::vector<std::string> list;
	Walk copy;
	copy.follow_links = true;
	CHECK(list_tree(tree, copy, list));
	CHECK(has(list, tree + "sub/link/") && has(list, tree + "sub/link/precious"));

	// a directory taken whole is not entered
	list.clear();
	Walk whole;
	whole.whole = [](const std::string&) { return true; };
	CHECK(list_tree(tree, whole, list));
	CHECK(list.size() == 1 && list[0] == tree);

	// stopping
	list.clear();
	Walk stop;
	stop.go_on = [] { return false; };
	CHECK(!list_tree(tree, stop, list));

	// deleting a directory removes the link, not what it points to
	list.clear();
	CHECK(list_tree(tree, Walk(), list));
	CHECK(has(list, tree + "sub/link") && !has(list, tree + "sub/link/precious"));
	CHECK(remove(list) == 0);
	CHECK(!fs::exists(tree));
	CHECK(fs::exists(keep + "precious"));

	// the same for a selected link, which the view names with a final '/'
	list.clear();
	CHECK(list_tree(root + "shortcut/", Walk(), list));
	CHECK(list.size() == 1 && list[0] == root + "shortcut");
	CHECK(remove(list) == 0);
	CHECK(!fs::is_symlink(root + "shortcut"));
	CHECK(fs::exists(keep + "precious"));

	// copying a folder that holds a link back to it ends, and takes the link as a link
	const std::string loop = root + "loop/";
	fs::create_directories(loop + "sub");
	fs::create_directory_symlink(loop, loop + "sub/back");
	list.clear();
	CHECK(list_tree(loop, copy, list));
	CHECK(list.size() == 3 && has(list, loop + "sub/back"));

	CHECK(same_filesystem(root, keep));
	CHECK(!same_filesystem("/proc/", keep));

	fs::remove_all(root);
	return 0;
}
