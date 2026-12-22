// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "address.h"

#include <algorithm>
#include <cctype>

namespace web {
namespace {

std::string lower(std::string_view s) {
	std::string out(s);
	for (char &c : out) c = char(std::tolower(static_cast<unsigned char>(c)));
	return out;
}

// "scheme:" at the start, in lower case; empty if there is none
std::string scheme_of(std::string_view s) {
	const std::size_t colon = s.find(':');
	if (colon == std::string_view::npos || colon == 0 || !std::isalpha(static_cast<unsigned char>(s[0])))
		return {};
	for (std::size_t i = 1; i < colon; i++) {
		const auto c = static_cast<unsigned char>(s[i]);
		if (!std::isalnum(c) && c != '+' && c != '-' && c != '.') return {};
	}
	return lower(s.substr(0, colon));
}

bool all_digits(std::string_view s) {
	return !s.empty() && std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isdigit(c); });
}

// "example.org", "localhost:8080", "192.168.1.1/admin", "[::1]/x"
bool looks_like_host(std::string_view s) {
	const std::string_view host = s.substr(0, s.find_first_of("/?#"));
	if (host.empty()) return false;
	if (host.front() == '[') return host.find(']') != std::string_view::npos;
	std::string_view name = host;
	const std::size_t colon = host.rfind(':');
	if (colon != std::string_view::npos) {
		if (!all_digits(host.substr(colon + 1))) return false;
		name = host.substr(0, colon);
	}
	if (lower(name) == "localhost") return true;
	const std::size_t dot = name.rfind('.');
	// a dot inside, and something after the last one
	return dot != std::string_view::npos && dot > 0 && dot + 1 < name.size();
}

}  // namespace

std::string percent_encode(std::string_view text) {
	static const char hex[] = "0123456789ABCDEF";
	std::string out;
	for (const char ch : text) {
		const auto c = static_cast<unsigned char>(ch);
		if (std::isalnum(c) || c == '-' || c == '.' || c == '_' || c == '~') {
			out += ch;
		} else {
			out += '%';
			out += hex[c >> 4];
			out += hex[c & 15];
		}
	}
	return out;
}

std::string address_of(std::string_view typed, std::string_view search) {
	while (!typed.empty() && std::isspace(static_cast<unsigned char>(typed.front()))) typed.remove_prefix(1);
	while (!typed.empty() && std::isspace(static_cast<unsigned char>(typed.back()))) typed.remove_suffix(1);
	if (typed.empty()) return {};

	const bool has_space = std::any_of(typed.begin(), typed.end(),
	                                   [](unsigned char c) { return std::isspace(c); });
	if (typed.front() == '/') {
		std::string out = "file://";
		for (std::size_t i = 0; i < typed.size();) {
			std::size_t end = typed.find('/', i + 1);
			if (end == std::string_view::npos) end = typed.size();
			out += '/' + percent_encode(typed.substr(i + 1, end - i - 1));
			i = end;
		}
		return out;
	}
	const std::string scheme = scheme_of(typed);
	const bool known = scheme == "http" || scheme == "https" || scheme == "file" || scheme == "about" ||
	                   scheme == "data" || scheme == "webkit" || scheme == "blob";
	if (known) return std::string(typed);
	// "localhost:8080" has the shape of a scheme and is a host
	if (!has_space && looks_like_host(typed)) {
		const std::string_view host = typed.substr(0, typed.find_first_of(":/?#"));
		const bool local = lower(host) == "localhost" || host == "127.0.0.1" || typed.front() == '[';
		return (local ? "http://" : "https://") + std::string(typed);
	}
	const std::size_t at = search.find("%s");
	if (at == std::string_view::npos) return "https://" + std::string(typed);
	return std::string(search.substr(0, at)) + percent_encode(typed) + std::string(search.substr(at + 2));
}

bool web_scheme(std::string_view uri) {
	const std::string scheme = scheme_of(uri);
	return scheme == "http" || scheme == "https" || scheme == "about" || scheme == "data" ||
	       scheme == "blob" || scheme == "webkit";
}

}  // namespace web
