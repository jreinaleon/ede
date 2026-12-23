// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Creates, lists and extracts real archives with the tools installed; what needs a tool that is
// missing is skipped with a message.

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>

#include <unistd.h>

#include "archive.h"
#include "job.h"

namespace fs = std::filesystem;

static int failures = 0;
#define CHECK(x) \
	do { \
		if (!(x)) { \
			std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); \
			failures++; \
		} \
	} while (0)

static void write_file(const fs::path &p, const std::string &text) { std::ofstream(p) << text; }
static std::string read_file(const fs::path &p) {
	std::ifstream in(p);
	return {std::istreambuf_iterator<char>(in), {}};
}

static std::map<std::string, arc::Entry> by_path(const std::vector<arc::Entry> &list) {
	std::map<std::string, arc::Entry> ret;
	for (const arc::Entry &e : list) ret[e.path] = e;
	return ret;
}

// the names that make trouble: spaces, patterns, options, list files, a tab, accents, a link
static const char *const names[] = {"a b.txt", "st*r", "[x]", "-dash", "@at", "t\tab", "n\xC3\xB1", "back\\slash"};

static void round_trip(const arc::Tools &tools, const fs::path &top, const std::string &ext,
                       const std::string &password) {
	const fs::path src = top / "src", out = top / ("a" + ext), to = top / ("x" + ext + (password.empty() ? "" : "p"));
	fs::remove(out);
	fs::create_directories(to);
	arc::Command c;
	std::vector<std::string> sources = {(src / "folder").string(), (src / "-top").string(), (src / "@top").string()};
	CHECK(arc::create_command(tools, ext, out.string(), sources, password, c) == arc::CreateError::NONE);
	const arc::Result made = arc::run(c);
	CHECK(made.ok);
	if (!made.ok) {
		std::printf("%s: %s\n", ext.c_str(), made.errors.c_str());
		return;
	}
	const bool seven = arc::prefers_sevenzip(out.string()) && !tools.sevenzip.empty();
	const arc::Tool tool = seven ? arc::Tool::SEVENZIP : arc::Tool::BSDTAR;
	if (!password.empty()) {
		// a wrong password must end, not ask again for ever
		const arc::Result bad =
			arc::run(arc::extract_command(tools, arc::Tool::SEVENZIP, out.string(), to.string(), {}, "wrong"));
		CHECK(!bad.ok && bad.needs_password);
		fs::remove_all(to);
		fs::create_directories(to);
		if (!tools.bsdtar.empty() && ext == ".zip") {
			const arc::Result asked =
				arc::run(arc::extract_command(tools, arc::Tool::BSDTAR, out.string(), to.string(), {}, ""));
			CHECK(!asked.ok && asked.needs_password);
			fs::remove_all(to);
			fs::create_directories(to);
		}
	}
	if (!password.empty() && ext == ".7z") {
		// the names are encrypted too: listing without the password must ask for it
		const arc::Result hidden = arc::run(arc::list_command(tools, tool, out.string(), ""));
		CHECK(!hidden.ok && hidden.needs_password);
	}
	const arc::Result listed = arc::run(arc::list_command(tools, tool, out.string(), password));
	CHECK(listed.ok);
	auto entries = by_path(seven ? arc::parse_sevenzip(listed.output) : arc::parse_bsdtar(listed.output));
	for (const char *name : names) {
		const std::string path = std::string("folder/") + name;
		CHECK(entries.count(path) == 1);
		if (!entries.count(path)) std::printf("%s: missing %s\n", ext.c_str(), name);
		else CHECK(entries[path].size == 4 && !entries[path].folder && !entries[path].is_link);
	}
	CHECK(entries.count("folder") && entries["folder"].folder);
	CHECK(entries.count("folder/link") && entries["folder/link"].is_link);
	CHECK(entries.count("-top") && entries.count("@top"));
	// all of it
	// 7z is told to leave links out, as the window does
	std::string left_out;
	if (seven) {
		left_out = (top / "left-out").string();
		write_file(left_out, entries["folder/link"].stored + "\n");
	}
	const arc::Result all =
		arc::run(arc::extract_command(tools, tool, out.string(), to.string(), {}, password, left_out));
	CHECK(all.ok);
	for (const char *name : names) CHECK(read_file(to / "folder" / name) == "data");
	// one by one: a name with pattern characters takes that file and no other
	fs::remove_all(to);
	fs::create_directories(to);
	const std::vector<std::string> members = {entries["folder/st*r"].stored, entries["folder/[x]"].stored,
	                                          entries["-top"].stored};
	CHECK(arc::run(arc::extract_command(tools, tool, out.string(), to.string(), members, password)).ok);
	CHECK(read_file(to / "folder/st*r") == "data" && read_file(to / "folder/[x]") == "data");
	CHECK(fs::exists(to / "-top") && !fs::exists(to / "folder/a b.txt"));
}

int main() {
	char pattern[] = "/tmp/ede-archive-test-XXXXXX";
	if (!mkdtemp(pattern)) return 1;
	const fs::path top = pattern;

	CHECK(arc::safe_path("a/b") && arc::safe_path("a..b/c"));
	CHECK(!arc::safe_path("/etc/passwd") && !arc::safe_path("../x") && !arc::safe_path("a/../../x") &&
	      !arc::safe_path(""));
	CHECK(arc::stem("a.tar.gz") == "a" && arc::stem("b.ZIP") == "b" && arc::stem(".zip") == ".zip");
	CHECK(arc::printable("a\tb\xff") == "a?b?");
	const auto tar = arc::parse_bsdtar("lrwxrwxrwx  0 0      0           0 Dec 23  2020 ./l -> /etc/passwd\n"
	                                   "-rw-r--r--  0 0      0          12 Dec 23 09:04 a\\ttab\nnonsense\n");
	CHECK(tar.size() == 2 && tar[0].path == "l" && tar[0].link == "/etc/passwd" && tar[0].is_link);
	CHECK(tar.size() == 2 && tar[1].path == "a\ttab" && tar[1].size == 12);

	const fs::path src = top / "src";
	fs::create_directories(src / "folder");
	for (const char *name : names) write_file(src / "folder" / name, "data");
	fs::create_symlink("/etc/passwd", src / "folder/link");
	write_file(src / "-top", "data");
	write_file(src / "@top", "data");

	const arc::Tools tools = arc::find_tools(std::getenv("PATH"));
	CHECK(!tools.bsdtar.empty() || !tools.sevenzip.empty());
	arc::Command c;
	CHECK(arc::create_command(tools, ".zip", (src / "folder/in.zip").string(), {(src / "folder").string()}, "", c) ==
	      arc::CreateError::INSIDE_ITSELF);
	CHECK(arc::create_command(tools, ".zip", (top / "s.zip").string(), {"/a/x", "/b/x"}, "", c) ==
	      arc::CreateError::SAME_NAME);
	CHECK(arc::create_command(tools, ".zip", (top / "s.zip").string(), {}, "", c) == arc::CreateError::NOTHING);
	for (const arc::Format &f : arc::writable_formats(tools)) {
		round_trip(tools, top, f.extension, "");
		if (f.password) round_trip(tools, top, f.extension, "s3cret pass");
	}
	if (tools.sevenzip.empty()) std::printf("SKIP: 7z is not installed\n");

	// an archive that tries to write outside the folder where it is extracted
	if (!tools.bsdtar.empty()) {
		const fs::path bad = top / "bad", out = bad / "out", victim = top / "victim";
		fs::create_directories(out);
		fs::create_directories(victim);
		write_file(top / "evil", "data");
		const std::string slip = (top / "slip.tar").string(), through = (top / "through.tar").string();
		CHECK(arc::run({{tools.bsdtar, "-cf", slip, "-s", ",^,../,", "-C", top.string(), "evil"}, {}, {}}).ok);
		CHECK(!arc::run(arc::extract_command(tools, arc::Tool::BSDTAR, slip, out.string(), {}, "")).ok);
		CHECK(!fs::exists(bad / "evil"));
		// a link to another folder, then a file through it
		fs::create_directories(top / "one");
		fs::create_directories(top / "two/door");
		fs::create_directory_symlink(victim, top / "one/door");
		write_file(top / "two/door/evil", "data");
		CHECK(arc::run({{tools.bsdtar, "-cf", through, "-C", (top / "one").string(), "door", "-C",
		                 (top / "two").string(), "door/evil"}, {}, {}}).ok);
		arc::run(arc::extract_command(tools, arc::Tool::BSDTAR, through, out.string(), {}, ""));
		CHECK(!fs::exists(victim / "evil"));
	}

	// moving into place: nothing is lost and no link of the destination is followed
	const fs::path from = top / "from", to = top / "to", elsewhere = top / "elsewhere";
	fs::create_directories(from / "d");
	fs::create_directories(from / "trap");
	fs::create_directories(to / "d");
	fs::create_directories(elsewhere);
	write_file(from / "f.txt", "new");
	write_file(to / "f.txt", "old");
	write_file(from / "d/g", "g");
	write_file(from / "trap/h", "h");
	fs::create_directory_symlink(elsewhere, to / "trap");
	CHECK(arc::conflicts(from.string(), to.string()).size() == 2);
	CHECK(arc::merge(from.string(), to.string(), arc::Existing::KEEP_BOTH).empty());
	CHECK(read_file(to / "f.txt") == "old" && read_file(to / "f (2).txt") == "new");
	CHECK(read_file(to / "d/g") == "g" && fs::is_empty(elsewhere) && read_file(to / "trap (2)/h") == "h");
	write_file(from / "f.txt", "newer");
	CHECK(arc::merge(from.string(), to.string(), arc::Existing::REPLACE).empty());
	CHECK(read_file(to / "f.txt") == "newer");

	arc::remove_tree(top.string());
	CHECK(!fs::exists(top));
	std::printf(failures ? "%d checks failed\n" : "all passed\n", failures);
	return failures ? 1 : 0;
}
