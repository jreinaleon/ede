// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "contacts.h"

#include <csv.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <strings.h>
#include <sys/stat.h>

namespace mail {
namespace {

constexpr std::size_t kMaxFile = 4u * 1024 * 1024;  // safeguard

ede::Table read_table(const std::string &path, bool &ok) {
	ok = true;
	std::error_code ec;
	if (!std::filesystem::exists(path, ec)) return {};
	ok = std::filesystem::is_regular_file(path, ec) && std::filesystem::file_size(path, ec) <= kMaxFile;
	if (!ok) return {};
	std::ifstream in(path, std::ios::binary);
	std::ostringstream text;
	text << in.rdbuf();
	ok = bool(in);
	return ede::csv_parse(text.str());
}

}  // namespace

std::vector<Contact> load_contacts(const std::string &path) {
	bool ok;
	std::vector<Contact> out;
	for (const auto &row : read_table(path, ok))
		if (row.size() >= 2 && row[1].find('@') != std::string::npos) out.push_back({row[0], row[1]});
	return out;
}

bool remember_contacts(const std::string &path, const std::vector<Contact> &contacts) {
	bool ok;
	ede::Table table = read_table(path, ok);
	if (!ok) return false;
	bool changed = false;
	for (const Contact &c : contacts) {
		const bool known = std::any_of(table.begin(), table.end(), [&](const auto &row) {
			return row.size() >= 2 && strcasecmp(row[1].c_str(), c.address.c_str()) == 0;
		});
		if (known) continue;
		table.push_back({c.name, c.address});
		changed = true;
	}
	if (!changed) return true;
	std::error_code ec;
	std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
	const std::string tmp = path + ".new";
	{
		std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
		chmod(tmp.c_str(), 0600);
		out << ede::csv_write(table);
		if (!out.flush()) return false;
	}
	return std::rename(tmp.c_str(), path.c_str()) == 0;
}

}  // namespace mail
