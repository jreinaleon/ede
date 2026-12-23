// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "menuedit.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <filesystem>

#include <edelib/DesktopFile.h>
#include <edelib/Util.h>

namespace fs = std::filesystem;

namespace menuedit {
namespace {

constexpr const char *SECTION = "Desktop Entry";

std::string value(edelib::DesktopFile &file, const char *key) {
	char buf[4096];
	return file.get(SECTION, key, buf, sizeof(buf)) ? std::string(buf) : std::string();
}

// a value is one line of the file
std::string one_line(std::string text) {
	std::erase_if(text, [](char c) { return c == '\n' || c == '\r'; });
	return text;
}

std::string locale_name() {
	for (const char *var : {"LC_ALL", "LC_MESSAGES", "LANG"}) {
		const char *v = std::getenv(var);
		if (v && *v) return v;
	}
	return {};
}

// the untranslated key and the ones of the language in use, or the old text would still be shown
void set_translated(edelib::DesktopFile &file, const std::string &key, const std::string &text) {
	const std::string v = one_line(text);
	file.set(SECTION, key.c_str(), v.c_str());

	std::string lang = locale_name();
	lang = lang.substr(0, lang.find_first_of(".@"));
	if (lang.empty() || lang == "C" || lang == "POSIX" || lang == "en_US") return;

	const std::string shortest = key + "[" + lang.substr(0, lang.find('_')) + "]";
	file.set(SECTION, shortest.c_str(), v.c_str());
	const std::string full = key + "[" + lang + "]";
	if (file.key_exist(SECTION, full.c_str())) file.set(SECTION, full.c_str(), v.c_str());
}

std::string first_word(const std::string &command) {
	const size_t start = command.find_first_not_of(" \t");
	if (start == std::string::npos) return {};
	const size_t end = command.find_first_of(" \t", start);
	return command.substr(start, end == std::string::npos ? end : end - start);
}

bool inside(const std::string &path, const std::string &dir) {
	return !dir.empty() && path.starts_with(dir + "/");
}

// the id of a file of an applications directory: its path there with '-' for '/'
bool has_id(const std::string &dir, const std::string &id) {
	std::error_code ec;
	for (fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end;
	     !ec && it != end; it.increment(ec)) {
		std::string rel = it->path().string().substr(dir.size() + 1);
		std::replace(rel.begin(), rel.end(), '/', '-');
		if (rel == id) return true;
	}
	return false;
}

std::string target(const Store &store, const std::string &id, const std::string &path) {
	return inside(path, store.user) ? path : store.user + "/" + id;
}

bool write(edelib::DesktopFile &file, const std::string &path) {
	std::error_code ec;
	fs::create_directories(fs::path(path).parent_path(), ec);
	return file.save(path.c_str());
}

}  // namespace

Store default_store() {
	Store store;
	store.user = edelib::user_data_dir() + "/applications";

	std::list<std::string> dirs;
	edelib::system_data_dirs(dirs);
	for (const std::string &dir : dirs) store.system.push_back(dir + "/applications");
	return store;
}

Origin origin(const Store &store, const std::string &id, const std::string &path) {
	if (!inside(path, store.user)) return Origin::SYSTEM;
	for (const std::string &dir : store.system)
		if (dir != store.user && has_id(dir, id)) return Origin::CHANGED;
	return Origin::OWN;
}

bool read(const std::string &path, Fields &fields) {
	edelib::DesktopFile file;
	if (!file.load(path.c_str())) return false;

	char buf[4096];
	fields = {};
	if (file.name(buf, sizeof(buf))) fields.name = buf;
	if (file.comment(buf, sizeof(buf))) fields.comment = buf;
	fields.command = value(file, "Exec");
	fields.icon = value(file, "Icon");
	fields.terminal = file.terminal();
	return true;
}

bool command_found(const std::string &command) {
	const std::string program = first_word(command);
	if (program.empty() || program.find('=') != std::string::npos) return false;
	return !edelib::file_path(program.c_str()).empty();
}

bool save(const Store &store, const std::string &id, const std::string &path, const Fields &before,
          const Fields &after, const std::string *categories) {
	edelib::DesktopFile file;
	if (!file.load(path.c_str())) return false;

	if (after.name != before.name) set_translated(file, "Name", after.name);
	if (after.comment != before.comment) set_translated(file, "Comment", after.comment);
	if (after.command != before.command) {
		file.set(SECTION, "Exec", one_line(after.command).c_str());
		// they would still point at the old program
		if (file.key_exist(SECTION, "TryExec"))
			file.set(SECTION, "TryExec", first_word(after.command).c_str());
		if (file.key_exist(SECTION, "DBusActivatable")) file.set(SECTION, "DBusActivatable", "false");
	}
	if (after.icon != before.icon) file.set(SECTION, "Icon", one_line(after.icon).c_str());
	// "true" and "false": set(bool) writes 1 and 0, which the specification does not allow
	if (after.terminal != before.terminal) file.set(SECTION, "Terminal", after.terminal ? "true" : "false");
	if (categories) file.set(SECTION, "Categories", categories->c_str());

	return write(file, target(store, id, path));
}

bool set_hidden(const Store &store, const std::string &id, const std::string &path, bool hidden) {
	edelib::DesktopFile file;
	if (!file.load(path.c_str())) return false;

	file.set(SECTION, "NoDisplay", hidden ? "true" : "false");
	if (!hidden && file.key_exist(SECTION, "Hidden")) file.set(SECTION, "Hidden", "false");
	return write(file, target(store, id, path));
}

bool remove(const Store &store, const std::string &, const std::string &path) {
	if (!inside(path, store.user)) return false;
	std::error_code ec;
	return fs::remove(path, ec);
}

std::string create(const Store &store, const Fields &fields, const std::string &categories) {
	std::string slug;
	for (unsigned char c : fields.name)
		if (std::isalnum(c) && c < 128) slug += static_cast<char>(std::tolower(c));
		else if (!slug.empty() && slug.back() != '-') slug += '-';
	slug = slug.substr(0, 40);
	while (!slug.empty() && slug.back() == '-') slug.pop_back();
	if (slug.empty()) slug = "program";

	// an id that nobody has, or the new file would hide an installed program
	std::string id;
	for (int n = 1; id.empty(); n++) {
		id = "userapp-" + slug + (n > 1 ? "-" + std::to_string(n) : "") + ".desktop";
		bool taken = has_id(store.user, id);
		for (const std::string &dir : store.system) taken = taken || has_id(dir, id);
		if (taken) id.clear();
	}

	edelib::DesktopFile file;
	file.create_new(edelib::DESK_FILE_TYPE_APPLICATION);
	file.set(SECTION, "Name", one_line(fields.name).c_str());
	file.set(SECTION, "Comment", one_line(fields.comment).c_str());
	file.set(SECTION, "Exec", one_line(fields.command).c_str());
	file.set(SECTION, "Icon", one_line(fields.icon).c_str());
	file.set(SECTION, "Terminal", fields.terminal ? "true" : "false");
	file.set(SECTION, "Categories", categories.c_str());
	return write(file, store.user + "/" + id) ? id : std::string();
}

std::string categories_of(const std::string &path) {
	edelib::DesktopFile file;
	return file.load(path.c_str()) ? value(file, "Categories") : std::string();
}

std::string moved_categories(const std::string &current, const std::vector<std::string> &all,
                             const std::string &add) {
	std::string ret;
	if (!add.empty()) ret = add + ";";
	for (size_t start = 0; start < current.size();) {
		size_t end = current.find(';', start);
		if (end == std::string::npos) end = current.size();
		const std::string one = current.substr(start, end - start);
		if (!one.empty() && one != add && std::find(all.begin(), all.end(), one) == all.end())
			ret += one + ";";
		start = end + 1;
	}
	return ret;
}

}  // namespace menuedit
