// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// The programs chosen with "Open with" are still there in the next run, and the path of a
// file is one argument. The test runs itself again to read what it wrote.

#include "mailcap.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <unistd.h>

namespace fs = std::filesystem;

#define CHECK(x) \
	do { if (!(x)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); return 1; } } while (0)

static std::string command_for(const char* type, const std::string& path) {
	const char* opener = mailcap_opener(type);
	return opener ? mailcap_command(opener, path) : "";
}

int main(int argc, char** argv) {
	if (argc > 1 && !std::strcmp(argv[1], "again")) {
		CHECK(command_for("image/png", "/a b/it's.png") == "gimp '/a b/it'\\''s.png'");
		CHECK(command_for("text/plain", "/x") == "ede-ide '/x'");
		CHECK(command_for("audio/ogg", "/x") == "mpv --quiet '/x'");
		CHECK(command_for("video/webm", "/x").empty());
		// in a terminal, the file is an argument of the shell, not part of the script
		CHECK(command_for("text/x-log", "/a \"b\"") == "ede-terminal -e sh -c \"tail \\\"$1\\\" | less\" sh '/a \"b\"'");
		return 0;
	}

	char pattern[] = "/tmp/ede-mailcap-XXXXXX";
	CHECK(mkdtemp(pattern));
	const std::string home = pattern;
	fs::create_directories(home + "/.config/ede");
	setenv("HOME", home.c_str(), 1);
	setenv("XDG_CONFIG_HOME", (home + "/.config").c_str(), 1);
	// the user's own list, with the quotes some programs write
	std::ofstream(home + "/.mailcap") << "text/plain; ede-ide \"%s\"\n# a comment\naudio/*; mpv --quiet %s\ntext/x-log; tail %s; copiousoutput\n";

	CHECK(command_for("text/plain", "/x") == "ede-ide '/x'");
	mailcap_add_type("image/png", "gimp");
	CHECK(command_for("image/png", "/a b") == "gimp '/a b'");

	const int status = std::system((std::string(argv[0]) + " again").c_str());
	fs::remove_all(home);
	return status == 0 ? 0 : 1;
}
