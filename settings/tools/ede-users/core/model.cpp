// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "model.h"

#include <crypt.h>

#include <cstring>
#include <memory>
#include <sstream>

namespace users {

namespace {

template <typename T>
T get(const Properties &p, const char *key, T fallback) {
	const auto found = p.find(key);
	if (found == p.end()) return fallback;
	try {
		return found->second.get<T>();
	} catch (const sdbus::Error &) {
		return fallback;
	}
}

// bytes of the UTF-8 character at text[at], or 0 if it is not one
std::size_t utf8_length(const std::string &text, std::size_t at) {
	const auto first = static_cast<unsigned char>(text[at]);
	std::size_t n = 0;
	std::uint32_t c = 0, min = 0;
	if (first < 0x80) return 1;
	if ((first & 0xE0) == 0xC0) n = 2, c = first & 0x1F, min = 0x80;
	else if ((first & 0xF0) == 0xE0) n = 3, c = first & 0x0F, min = 0x800;
	else if ((first & 0xF8) == 0xF0) n = 4, c = first & 0x07, min = 0x10000;
	else return 0;
	if (at + n > text.size()) return 0;
	for (std::size_t i = 1; i < n; ++i) {
		const auto next = static_cast<unsigned char>(text[at + i]);
		if ((next & 0xC0) != 0x80) return 0;
		c = (c << 6) | (next & 0x3F);
	}
	if (c < min || c > 0x10FFFF || (c >= 0xD800 && c <= 0xDFFF) || (c >= 0x80 && c < 0xA0)) return 0;
	return n;
}

bool lower(char c) { return c >= 'a' && c <= 'z'; }
bool digit(char c) { return c >= '0' && c <= '9'; }

}  // namespace

User read_user(const std::string &path, const Properties &p) {
	User u;
	u.path = path;
	u.uid = get<std::uint64_t>(p, "Uid", 0);
	u.name = get<std::string>(p, "UserName", {});
	u.real_name = get<std::string>(p, "RealName", {});
	u.home = get<std::string>(p, "HomeDirectory", {});
	u.shell = get<std::string>(p, "Shell", {});
	u.account_type = get<std::int32_t>(p, "AccountType", ACCOUNT_STANDARD);
	u.password_mode = get<std::int32_t>(p, "PasswordMode", PASSWORD_REGULAR);
	u.login_time = get<std::int64_t>(p, "LoginTime", 0);
	u.locked = get<bool>(p, "Locked", false);
	u.system = get<bool>(p, "SystemAccount", false);
	u.local = get<bool>(p, "LocalAccount", true);
	return u;
}

bool last_admin(const std::vector<User> &all, const User &user) {
	if (!user.admin() || user.locked) return false;
	for (const auto &u : all)
		if (u.uid != user.uid && u.admin() && !u.locked) return false;
	return true;
}

Allowed allowed(const std::vector<User> &all, const User &user, std::uint64_t me) {
	Allowed a;
	// accounts of a network directory are managed there; root is never touched
	if (!user.local || user.system || user.uid == 0) return a;
	const bool self = user.uid == me;
	const bool last = last_admin(all, user);
	a.rename = a.password = true;
	a.remove = !self && !user.logged_in && !last;
	a.make_admin = !user.admin();
	a.make_standard = user.admin() && !last;
	a.lock = !user.locked && !self && !last;
	a.unlock = user.locked;
	return a;
}

bool same_account(const User &shown, const User &now) {
	return shown.path == now.path && shown.uid == now.uid && shown.name == now.name;
}

NameError check_login(const std::string &name) {
	if (name.empty()) return NameError::Empty;
	if (name.size() > 32) return NameError::TooLong;
	if (!lower(name[0]) && name[0] != '_') return NameError::BadStart;
	for (char c : name)
		if (!lower(c) && !digit(c) && c != '_' && c != '-') return NameError::BadCharacter;
	return NameError::None;
}

bool valid_real_name(const std::string &name) {
	if (name.size() > 128) return false;
	for (std::size_t i = 0; i < name.size();) {
		const auto c = static_cast<unsigned char>(name[i]);
		if (c < 0x20 || c == 0x7F || c == ':' || c == ',') return false;
		const std::size_t n = utf8_length(name, i);
		if (!n) return false;
		i += n;
	}
	return true;
}

std::string suggest_login(const std::string &real_name) {
	// the first word, in small letters; accented Latin-1 letters lose their accent
	static const char *const plain = "aaaaaaaceeeeiiiidnooooo ouuuuy  ";
	std::string out;
	for (std::size_t i = 0; i < real_name.size() && out.size() < 32;) {
		const std::size_t n = utf8_length(real_name, i);
		char c = 0;
		if (n == 1) c = real_name[i];
		else if (n == 2 && static_cast<unsigned char>(real_name[i]) == 0xC3)
			c = plain[static_cast<unsigned char>(real_name[i + 1]) & 0x1F];
		i += n ? n : 1;
		if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
		if (lower(c) || (!out.empty() && (digit(c) || c == '-' || c == '_'))) out += c;
		else if (c == ' ' && !out.empty()) break;
	}
	return out;
}

std::optional<std::string> hash_password(const std::string &password) {
	if (password.empty() || password.size() > MAX_PASSWORD || password.find('\0') != std::string::npos)
		return std::nullopt;
	char setting[CRYPT_GENSALT_OUTPUT_SIZE];
	// no prefix and no cost: the best method of the system's libcrypt, with its own salt
	if (!crypt_gensalt_rn(nullptr, 0, nullptr, 0, setting, sizeof(setting))) return std::nullopt;
	auto data = std::make_unique<crypt_data>();
	const char *hash = crypt_rn(password.c_str(), setting, data.get(), sizeof(crypt_data));
	std::optional<std::string> result;
	if (hash && hash[0] != '*') result = hash;
	explicit_bzero(data.get(), sizeof(crypt_data));
	return result;
}

void wipe(std::string &secret) {
	explicit_bzero(secret.data(), secret.size());
	secret.clear();
}

std::pair<std::uint64_t, std::uint64_t> uid_range(const std::string &login_defs) {
	std::pair<std::uint64_t, std::uint64_t> range{1000, 60000};
	std::istringstream lines(login_defs);
	for (std::string line; std::getline(lines, line);) {
		std::istringstream words(line);
		std::string key;
		std::uint64_t value = 0;
		if (!(words >> key >> value)) continue;
		if (key == "UID_MIN") range.first = value;
		else if (key == "UID_MAX") range.second = value;
	}
	return range;
}

std::string printable(const std::string &text) {
	std::string out;
	for (std::size_t i = 0; i < text.size();) {
		const auto c = static_cast<unsigned char>(text[i]);
		const std::size_t n = utf8_length(text, i);
		if (!n || c < 0x20 || c == 0x7F) {
			out += ' ';
			++i;
			continue;
		}
		out.append(text, i, n);
		i += n;
	}
	return out;
}

}  // namespace users
