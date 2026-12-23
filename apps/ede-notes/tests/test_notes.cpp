// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "notes.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sys/stat.h>

namespace fs = std::filesystem;
using notes::Draft;
using notes::Saved;

static int failed = 0;
#define CHECK(x)                                                        \
	do {                                                            \
		if (!(x)) {                                             \
			std::printf("line %d: %s\n", __LINE__, #x);     \
			failed++;                                       \
		}                                                       \
	} while (0)

static void put(const fs::path &file, const std::string &text) { std::ofstream(file, std::ios::binary) << text; }

int main() {
	CHECK(notes::title("") == "");
	CHECK(notes::title("\n\n  Shopping\tlist  \r\nmilk") == "Shopping list");
	CHECK(notes::title(std::string(100, 'a')) == std::string(60, 'a') + "...");
	std::string accents;
	for (int i = 0; i < 61; i++) accents += "\xC3\xB1";
	CHECK(notes::title(accents) == accents.substr(0, 120) + "...");

	CHECK(notes::matches("Cami\xC3\xB3n de la ma\xC3\xB1" "ana", "camion MANANA"));
	CHECK(!notes::matches("one two", "one three"));
	CHECK(notes::matches("anything", "  "));

	CHECK(notes::is_text("a\xC3\xB1\xE2\x82\xAC\xF0\x9F\x98\x80"));
	CHECK(!notes::is_text(std::string("a\0b", 3)));
	CHECK(!notes::is_text("\xC3"));
	CHECK(!notes::is_text("\xC0\xAF"));
	CHECK(!notes::is_text("\xED\xA0\x80"));
	CHECK(!notes::is_text("\xFF"));

	char templ[] = "/tmp/ede-notes-test.XXXXXX";
	if (!mkdtemp(templ)) return 1;
	const fs::path root = templ;
	const notes::Store store(root / "a" / "notes");
	std::string error;

	CHECK(store.load().empty());
	Draft d{store.new_id(), {}};
	CHECK(store.save(d, "  \n", error) == Saved::Unchanged);
	CHECK(!fs::exists(store.dir()));
	CHECK(store.save(d, "first", error) == Saved::Written);
	CHECK(store.save(d, "first", error) == Saved::Unchanged);
	struct stat st{};
	CHECK(stat((store.dir() / (d.id + ".txt")).c_str(), &st) == 0 && (st.st_mode & 0777) == 0600);
	CHECK(stat(store.dir().c_str(), &st) == 0 && (st.st_mode & 0777) == 0700);
	CHECK(store.new_id() != d.id);

	// another program changed it: both texts are kept
	const std::string old = d.id;
	put(store.dir() / (old + ".txt"), "theirs");
	CHECK(store.save(d, "mine", error) == Saved::Copied);
	CHECK(d.id != old);
	CHECK(store.read(old)->text == "theirs");
	CHECK(store.read(d.id)->text == "mine");

	// emptied: no file, unless somebody else wrote in it
	Draft theirs{old, std::string("stale")};
	CHECK(store.save(theirs, "", error) == Saved::Removed);
	CHECK(store.read(old)->text == "theirs");
	CHECK(theirs.id != old);
	CHECK(store.save(d, "", error) == Saved::Removed);
	CHECK(!store.read(d.id));

	// deleted by another program while being edited: written again
	CHECK(store.save(d, "back", error) == Saved::Written);
	CHECK(store.remove(d.id, error));
	CHECK(store.save(d, "back again", error) == Saved::Written);
	CHECK(store.read(d.id)->text == "back again");

	// what is not a note is left alone
	put(store.dir() / "binary.txt", std::string("a\0", 2));
	put(store.dir() / "huge.txt", std::string(notes::MAX_SIZE + 1, 'x'));
	put(store.dir() / ".hidden.txt", "no");
	put(store.dir() / "other.md", "no");
	CHECK(mkfifo((store.dir() / "pipe.txt").c_str(), 0600) == 0);
	std::size_t skipped = 0;
	CHECK(store.load(&skipped).size() == 2);
	CHECK(skipped == 3);

	// a directory that cannot be made
	put(root / "file", "x");
	const notes::Store bad(root / "file" / "notes");
	Draft b{"n", {}};
	CHECK(bad.save(b, "text", error) == Saved::Failed);
	CHECK(!error.empty() && !b.known);

	fs::remove_all(root);
	return failed ? 1 : 0;
}
