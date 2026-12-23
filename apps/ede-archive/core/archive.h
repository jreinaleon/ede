// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// What ede-archive knows about archives, with no window: the formats, what bsdtar and 7z
// print, and the commands that are given to them. Nothing here goes through a shell.

#ifndef EDE_ARCHIVE_ARCHIVE_H
#define EDE_ARCHIVE_ARCHIVE_H

#include <cstdint>
#include <string>
#include <vector>

namespace arc {

struct Tools {
	std::string bsdtar, sevenzip;  // full path, empty when not installed
};

Tools find_tools(const char *path_variable);

enum class Tool { BSDTAR, SEVENZIP };

struct Entry {
	std::string stored;  // the name exactly as the archive holds it (what the tools are given)
	std::string path;    // to show: without "./" and "/" at the ends
	std::string link;    // target of a link, empty for the rest
	std::string date;    // as the tool prints it
	uint64_t size = 0;
	bool folder = false, is_link = false, encrypted = false;
};

struct Command {
	std::vector<std::string> argv;
	std::string input;      // written to its standard input (a password, never an argument)
	std::string directory;  // where it runs, empty for the current one
};

// 7z reads these better than bsdtar (encryption); the rest belong to bsdtar.
bool prefers_sevenzip(const std::string &file);

Command list_command(const Tools &tools, Tool tool, const std::string &file, const std::string &password);

// What 'bsdtar --numeric-owner -tvf' prints with LC_ALL=C.UTF-8
std::vector<Entry> parse_bsdtar(const std::string &output);
// What '7z l -slt' prints
std::vector<Entry> parse_sevenzip(const std::string &output);

// A name that stays inside the folder where it is extracted
bool safe_path(const std::string &path);

// Extract 'members' (stored names; empty: all) into 'destination'. 'exclude_file' is a file with
// one stored name per line that 7z must leave out.
Command extract_command(const Tools &tools, Tool tool, const std::string &file, const std::string &destination,
                        const std::vector<std::string> &members, const std::string &password,
                        const std::string &exclude_file = {});

struct Format {
	const char *extension;  // with the dot
	bool sevenzip_only, password;
};

// The formats that can be written with what is installed
std::vector<Format> writable_formats(const Tools &tools);
// Name without the extension of an archive ("a.tar.gz" gives "a")
std::string stem(const std::string &name);

// Create 'output' (of the format of 'extension') with 'sources' (absolute paths). Returns false,
// with a reason that is not translated, when they can't go together.
enum class CreateError { NONE, NOTHING, SAME_NAME, INSIDE_ITSELF, FORMAT };
CreateError create_command(const Tools &tools, const std::string &extension, const std::string &output,
                           const std::vector<std::string> &sources, const std::string &password, Command &command);

// Text from outside made safe to show: valid UTF-8 without control characters
std::string printable(const std::string &text);

}  // namespace arc

#endif
