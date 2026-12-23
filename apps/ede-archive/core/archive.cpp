// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "archive.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <set>
#include <string_view>

#include <unistd.h>

namespace fs = std::filesystem;

namespace arc {
namespace {

constexpr size_t MAX_ENTRIES = 200000;  // a safeguard for the list

std::string lower(std::string s) {
	for (char &c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	return s;
}

std::vector<std::string_view> lines(const std::string &text) {
	std::vector<std::string_view> ret;
	std::string_view rest = text;
	while (!rest.empty()) {
		const size_t end = rest.find('\n');
		std::string_view line = rest.substr(0, end);
		if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
		ret.push_back(line);
		if (end == std::string_view::npos) break;
		rest.remove_prefix(end + 1);
	}
	return ret;
}

// bsdtar writes control characters and backslashes of a name as C escapes
std::string unescape(std::string_view s) {
	std::string ret;
	for (size_t i = 0; i < s.size(); i++) {
		if (s[i] != '\\' || i + 1 >= s.size()) {
			ret += s[i];
			continue;
		}
		const char c = s[++i];
		if (c >= '0' && c <= '7' && i + 2 < s.size()) {
			ret += static_cast<char>((c - '0') * 64 + (s[i + 1] - '0') * 8 + (s[i + 2] - '0'));
			i += 2;
			continue;
		}
		const char *from = "abfnrtv\\", *to = "\a\b\f\n\r\t\v\\";
		const char *found = std::strchr(from, c);
		if (found && c) ret += to[found - from];
		else {
			ret += '\\';
			ret += c;
		}
	}
	return ret;
}

std::string shown_path(std::string p) {
	for (;;) {
		if (p.rfind("./", 0) == 0) p.erase(0, 2);
		else if (!p.empty() && p.front() == '/') p.erase(0, 1);
		else break;
	}
	while (!p.empty() && p.back() == '/') p.pop_back();
	return p == "." ? std::string() : p;
}

// bsdtar takes the names to extract as patterns
std::string pattern(const std::string &name) {
	std::string ret;
	for (char c : name) {
		if (c == '*' || c == '?' || c == '[' || c == ']' || c == '\\') ret += '\\';
		ret += c;
	}
	while (ret.size() > 1 && ret.back() == '/') ret.pop_back();
	return ret;
}

bool ends(const std::string &text, const char *end) { return lower(text).ends_with(end); }

const char *const extensions[] = {".tar.gz", ".tar.xz", ".tar.zst", ".tar.bz2", ".tgz", ".txz", ".tbz2", ".tar",
                                  ".zip",    ".7z",     ".rar",     ".iso",     ".jar", ".cab", ".deb",  ".rpm",
                                  ".cpio",   ".gz",     ".xz",      ".bz2",     ".zst"};

}  // namespace

Tools find_tools(const char *path_variable) {
	Tools tools;
	const std::string path = path_variable ? path_variable : "/usr/bin:/bin";
	auto find = [&path](const char *name) -> std::string {
		size_t start = 0;
		while (start <= path.size()) {
			size_t end = path.find(':', start);
			if (end == std::string::npos) end = path.size();
			// relative folders of PATH are not looked at
			if (end > start && path[start] == '/') {
				const std::string full = path.substr(start, end - start) + "/" + name;
				if (access(full.c_str(), X_OK) == 0) return full;
			}
			start = end + 1;
		}
		return {};
	};
	tools.bsdtar = find("bsdtar");
	tools.sevenzip = find("7zz");
	if (tools.sevenzip.empty()) tools.sevenzip = find("7z");
	return tools;
}

bool prefers_sevenzip(const std::string &file) { return ends(file, ".7z") || ends(file, ".zip") || ends(file, ".rar"); }

Command list_command(const Tools &tools, Tool tool, const std::string &file, const std::string &password) {
	if (tool == Tool::BSDTAR) return {{tools.bsdtar, "--numeric-owner", "-tvf", file}, {}, {}};
	return {{tools.sevenzip, "l", "-slt", "-spd", "--", file}, password + "\n", {}};
}

std::vector<Entry> parse_bsdtar(const std::string &output) {
	std::vector<Entry> ret;
	for (std::string_view line : lines(output)) {
		if (ret.size() >= MAX_ENTRIES) break;
		// mode links uid gid size month day time-or-year name
		std::string_view field[8];
		size_t pos = 0;
		int n = 0;
		while (n < 8) {
			while (pos < line.size() && line[pos] == ' ') pos++;
			const size_t end = line.find(' ', pos);
			if (end == std::string_view::npos) break;
			field[n++] = line.substr(pos, end - pos);
			pos = end;
		}
		if (n < 8 || field[0].size() < 10) continue;
		pos++;  // the one space before the name
		if (pos >= line.size()) continue;
		std::string_view name = line.substr(pos);
		Entry e;
		const char type = field[0][0];
		e.folder = type == 'd';
		const std::string_view arrow = type == 'l' ? " -> " : type == 'h' ? " link to " : "";
		if (!arrow.empty()) {
			const size_t at = name.find(arrow);
			if (at != std::string_view::npos) {
				e.link = unescape(name.substr(at + arrow.size()));
				name = name.substr(0, at);
			}
			e.is_link = true;
		}
		e.stored = unescape(name);
		e.path = shown_path(e.stored);
		if (e.path.empty()) continue;
		for (char c : field[4]) {
			if (c < '0' || c > '9') break;
			e.size = e.size * 10 + static_cast<uint64_t>(c - '0');
		}
		e.date = std::string(field[5]) + " " + std::string(field[6]) + " " + std::string(field[7]);
		ret.push_back(std::move(e));
	}
	return ret;
}

std::vector<Entry> parse_sevenzip(const std::string &output) {
	std::vector<Entry> ret;
	bool started = false;
	Entry e;
	auto push = [&] {
		e.path = shown_path(e.stored);
		if (!e.path.empty() && ret.size() < MAX_ENTRIES) ret.push_back(e);
		e = Entry();
	};
	for (std::string_view line : lines(output)) {
		if (!started) {
			started = line == "----------";
			continue;
		}
		const size_t eq = line.find(" = ");
		if (eq == std::string_view::npos) continue;
		const std::string_view key = line.substr(0, eq), value = line.substr(eq + 3);
		if (key == "Path") {
			if (!e.stored.empty()) push();
			e.stored = value;
		} else if (key == "Size") {
			for (char c : value) {
				if (c < '0' || c > '9') break;
				e.size = e.size * 10 + static_cast<uint64_t>(c - '0');
			}
		} else if (key == "Modified") {
			e.date = value.substr(0, 16);
		} else if (key == "Folder") {
			e.folder = e.folder || value == "+";
		} else if (key == "Encrypted") {
			e.encrypted = value == "+";
		} else if (key == "Attributes" || key == "Mode") {
			// "D drwxr-xr-x", " lrwxrwxrwx", "D", "A"
			if (!value.empty() && value.front() == 'D') e.folder = true;
			const size_t space = value.rfind(' ');
			const std::string_view mode = space == std::string_view::npos ? value : value.substr(space + 1);
			if (mode.size() == 10 && mode[0] == 'l') e.is_link = true;
			if (mode.size() == 10 && mode[0] == 'd') e.folder = true;
		} else if ((key == "Symbolic Link" || key == "Hard Link") && !value.empty()) {
			e.is_link = true;
			e.link = value;
		}
	}
	if (!e.stored.empty()) push();
	return ret;
}

bool safe_path(const std::string &path) {
	if (path.empty() || path.front() == '/') return false;
	size_t start = 0;
	while (start <= path.size()) {
		size_t end = path.find('/', start);
		if (end == std::string::npos) end = path.size();
		if (path.compare(start, end - start, "..") == 0) return false;
		start = end + 1;
	}
	return true;
}

Command extract_command(const Tools &tools, Tool tool, const std::string &file, const std::string &destination,
                        const std::vector<std::string> &members, const std::string &password,
                        const std::string &exclude_file) {
	Command c;
	if (tool == Tool::BSDTAR) {
		// without -P bsdtar refuses "..", absolute names and writing through links
		c.argv = {tools.bsdtar, "-x", "--no-same-owner", "--no-same-permissions", "-f", file, "-C", destination, "--"};
		for (const std::string &m : members) c.argv.push_back(pattern(m));
	} else {
		c.argv = {tools.sevenzip, "x", "-y", "-spd", "-o" + destination};
		if (!exclude_file.empty()) c.argv.push_back("-x@" + exclude_file);
		c.argv.push_back("--");  // ends the switches and the list files
		c.argv.push_back(file);
		for (const std::string &m : members) c.argv.push_back(m);
		c.input = password + "\n";
	}
	return c;
}

std::vector<Format> writable_formats(const Tools &tools) {
	std::vector<Format> ret;
	const bool tar = !tools.bsdtar.empty(), seven = !tools.sevenzip.empty();
	if (tar) ret = {{".tar.gz", false, false}, {".tar.xz", false, false}, {".tar.zst", false, false},
	                {".tar.bz2", false, false}, {".tar", false, false}};
	if (tar || seven) {
		ret.push_back({".zip", false, seven});
		ret.push_back({".7z", false, seven});
	}
	return ret;
}

std::string stem(const std::string &name) {
	for (const char *ext : extensions)
		if (name.size() > std::strlen(ext) && ends(name, ext)) return name.substr(0, name.size() - std::strlen(ext));
	return name;
}

CreateError create_command(const Tools &tools, const std::string &extension, const std::string &output,
                           const std::vector<std::string> &sources, const std::string &password, Command &command) {
	if (sources.empty()) return CreateError::NOTHING;
	std::error_code ec;
	std::set<std::string> names;
	std::vector<fs::path> paths;
	const std::string out = fs::weakly_canonical(output, ec).string();
	for (const std::string &s : sources) {
		fs::path p = fs::absolute(s, ec).lexically_normal();
		if (!p.has_filename()) p = p.parent_path();
		if (!p.has_filename()) return CreateError::NOTHING;  // "/" itself
		if (!names.insert(p.filename().string()).second) return CreateError::SAME_NAME;
		const std::string real = fs::weakly_canonical(p, ec).string();
		if (out == real || out.rfind(real + "/", 0) == 0) return CreateError::INSIDE_ITSELF;
		paths.push_back(std::move(p));
	}
	const bool zip = extension == ".zip", seven = extension == ".7z";
	command = Command();
	if ((zip || seven) && !tools.sevenzip.empty()) {
		// 7z keeps the last part of an absolute path as the name in the archive
		command.argv = {tools.sevenzip, "a", seven ? "-t7z" : "-tzip", "-snl", "-spd"};
		if (!password.empty()) {
			command.argv.push_back("-p");  // asks for it on standard input
			command.argv.push_back(seven ? "-mhe=on" : "-mem=AES256");
			command.input = password + "\n" + password + "\n";
		}
		command.argv.push_back("--");
		command.argv.push_back(output);
		for (const fs::path &p : paths) command.argv.push_back(p.string());
		return CreateError::NONE;
	}
	if (tools.bsdtar.empty() || !password.empty()) return CreateError::FORMAT;
	command.argv = {tools.bsdtar, "-c"};
	if (zip) command.argv.insert(command.argv.end(), {"--format", "zip"});
	else if (seven) command.argv.insert(command.argv.end(), {"--format", "7zip"});
	else if (extension == ".tar.gz") command.argv.push_back("-z");
	else if (extension == ".tar.xz") command.argv.push_back("-J");
	else if (extension == ".tar.zst") command.argv.push_back("--zstd");
	else if (extension == ".tar.bz2") command.argv.push_back("-j");
	else if (extension != ".tar") return CreateError::FORMAT;
	command.argv.insert(command.argv.end(), {"-f", output});
	for (const fs::path &p : paths) {
		std::string name = p.filename().string();
		// "@file" means "the contents of that archive" and "-x" is an option
		if (name.front() == '-' || name.front() == '@') name = "./" + name;
		command.argv.insert(command.argv.end(), {"-C", p.parent_path().string(), name});
	}
	return CreateError::NONE;
}

std::string printable(const std::string &text) {
	std::string ret;
	size_t i = 0;
	while (i < text.size()) {
		const unsigned char c = static_cast<unsigned char>(text[i]);
		size_t len = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 && c >= 0xC2 ? 2 : (c & 0xF0) == 0xE0 ? 3
		             : (c & 0xF8) == 0xF0 && c <= 0xF4 ? 4 : 0;
		bool ok = len > 0 && i + len <= text.size();
		for (size_t k = 1; ok && k < len; k++) ok = (static_cast<unsigned char>(text[i + k]) & 0xC0) == 0x80;
		if (!ok || (len == 1 && (c < 0x20 || c == 0x7F))) {
			ret += '?';
			i++;
			continue;
		}
		ret.append(text, i, len);
		i += len;
	}
	return ret;
}

}  // namespace arc
