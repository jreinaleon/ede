// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "connection.h"

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <fcntl.h>
#include <filesystem>
#include <system_error>
#include <unistd.h>

namespace remote {

namespace {

// Safeguards
constexpr std::size_t MAX_FIELD = 256;
constexpr std::size_t MAX_FILE = 1024 * 1024;

bool parse_port(std::string_view text, int &out) {
	const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), out);
	return error == std::errc() && end == text.data() + text.size() && out >= 0 && out <= 65535;
}

}

bool clean(std::string_view text) {
	return text.size() <= MAX_FIELD && std::ranges::none_of(text, [](unsigned char c) { return c < 32 || c == 127; });
}

bool parse_address(std::string_view address, Protocol protocol, Target &out) {
	const bool vnc = protocol == Protocol::VNC;
	if (address.empty() || !clean(address) || address.find(' ') != std::string_view::npos) return false;
	std::string_view host = address, rest;
	if (address.front() == '[') {
		const auto end = address.find(']');
		if (end == std::string_view::npos) return false;
		host = address.substr(1, end - 1);
		rest = address.substr(end + 1);
		if (!rest.empty() && rest.front() != ':') return false;
	} else if (const auto colon = address.find(':'); colon != std::string_view::npos) {
		// more than one ':' that is not "::port" is a bare IPv6 address
		const bool double_colon = address.substr(colon).starts_with("::") &&
		                          address.find(':', colon + 2) == std::string_view::npos && colon > 0 && vnc;
		if (double_colon || address.find(':', colon + 1) == std::string_view::npos) {
			host = address.substr(0, colon);
			rest = address.substr(colon);
		}
	}
	if (host.empty() || host.front() == '-' || host.front() == '/') return false;
	int port = vnc ? 5900 : 3389;
	if (!rest.empty()) {
		const bool literal = rest.starts_with("::");
		if (!parse_port(rest.substr(literal ? 2 : 1), port)) return false;
		if (vnc && !literal && port < 100) port += 5900;
		if (port == 0) return false;
	}
	out.host = std::string(host);
	out.port = port;
	return true;
}

bool parse_url(std::string_view url, Connection &out) {
	Connection c;
	if (url.starts_with("vnc://")) c.protocol = Protocol::VNC;
	else if (url.starts_with("rdp://")) c.protocol = Protocol::RDP;
	else return false;
	url.remove_prefix(6);
	if (const auto slash = url.find('/'); slash != std::string_view::npos) url = url.substr(0, slash);
	if (const auto at = url.rfind('@'); at != std::string_view::npos) {
		std::string_view user = url.substr(0, at);
		user = user.substr(0, user.find(':'));  // never a password
		c.user = std::string(user);
		url.remove_prefix(at + 1);
	}
	c.address = std::string(url);
	// in a URL the number after ':' is a port
	if (c.protocol == Protocol::VNC) {
		const auto colon = c.address.rfind(':');
		const auto bracket = c.address.rfind(']');
		if (colon != std::string::npos && (bracket == std::string::npos ? c.address.find(':') == colon : colon > bracket))
			c.address.insert(colon, ":");
	}
	c.name = c.address;
	if (!valid(c)) return false;
	out = c;
	return true;
}

bool valid(const Connection &c) {
	Target t;
	return !c.name.empty() && clean(c.name) && clean(c.user) && clean(c.domain) &&
	       parse_address(c.address, c.protocol, t);
}

std::string write_connections(const std::vector<Connection> &list) {
	std::string out;
	for (const Connection &c : list) {
		if (!valid(c)) continue;
		out += "[connection]\n";
		out += "name=" + c.name + "\n";
		out += std::string("protocol=") + (c.protocol == Protocol::VNC ? "vnc" : "rdp") + "\n";
		out += "address=" + c.address + "\n";
		out += "user=" + c.user + "\n";
		out += "domain=" + c.domain + "\n";
		const auto flag = [&out](const char *key, bool value) { out += std::string(key) + (value ? "=1\n" : "=0\n"); };
		flag("full_screen", c.full_screen);
		flag("clipboard", c.clipboard);
		flag("share_home", c.share_home);
		flag("sound", c.sound);
		flag("view_only", c.view_only);
	}
	return out;
}

std::vector<Connection> read_connections(std::string_view text) {
	std::vector<Connection> list;
	Connection c;
	bool open = false;
	const auto finish = [&] {
		if (open && valid(c)) list.push_back(c);
		c = Connection();
	};
	while (!text.empty()) {
		const auto end = text.find('\n');
		const std::string_view line = text.substr(0, end);
		text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
		if (line == "[connection]") {
			finish();
			open = true;
			continue;
		}
		const auto eq = line.find('=');
		if (!open || eq == std::string_view::npos) continue;
		const std::string_view key = line.substr(0, eq);
		const std::string value(line.substr(eq + 1));
		if (key == "name") c.name = value;
		else if (key == "protocol") c.protocol = value == "vnc" ? Protocol::VNC : Protocol::RDP;
		else if (key == "address") c.address = value;
		else if (key == "user") c.user = value;
		else if (key == "domain") c.domain = value;
		else if (key == "full_screen") c.full_screen = value == "1";
		else if (key == "clipboard") c.clipboard = value == "1";
		else if (key == "share_home") c.share_home = value == "1";
		else if (key == "sound") c.sound = value == "1";
		else if (key == "view_only") c.view_only = value == "1";
	}
	finish();
	return list;
}

bool save_file(const std::string &path, const std::vector<Connection> &list) {
	std::error_code error;
	std::filesystem::create_directories(std::filesystem::path(path).parent_path(), error);
	const std::string text = write_connections(list), aside = path + ".new";
	unlink(aside.c_str());
	const int fd = open(aside.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
	if (fd < 0) return false;
	bool ok = write(fd, text.data(), text.size()) == ssize_t(text.size());
	ok = fsync(fd) == 0 && ok;
	ok = close(fd) == 0 && ok;
	if (ok && std::rename(aside.c_str(), path.c_str()) == 0) return true;
	unlink(aside.c_str());
	return false;
}

std::vector<Connection> load_file(const std::string &path) {
	const int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
	if (fd < 0) return {};
	std::string text;
	char buf[4096];
	ssize_t n;
	while (text.size() < MAX_FILE && (n = read(fd, buf, sizeof(buf))) > 0) text.append(buf, std::size_t(n));
	close(fd);
	return read_connections(text);
}

std::string rdp_arguments(const Connection &c, const std::string &password, const std::string &home, int width,
                          int height) {
	Target t;
	if (c.protocol != Protocol::RDP || !valid(c) || !clean(password) || !clean(home) ||
	    !parse_address(c.address, c.protocol, t))
		return {};
	const std::string host = t.host.find(':') != std::string::npos ? "[" + t.host + "]" : t.host;
	std::string out = "/v:" + host + ":" + std::to_string(t.port) + "\n";
	if (!c.user.empty()) out += "/u:" + c.user + "\n";
	if (!c.domain.empty()) out += "/d:" + c.domain + "\n";
	out += "/p:" + password + "\n";
	// the certificate is kept the first time; a different one later is refused
	out += "/cert:tofu\n";
	out += c.full_screen ? "/f\n" : "/size:" + std::to_string(width) + "x" + std::to_string(height) + "\n";
	out += "/dynamic-resolution\n";
	out += c.clipboard ? "+clipboard\n" : "-clipboard\n";
	if (c.sound) out += "/sound\n";
	// ',' separates the fields of /drive
	if (c.share_home && !home.empty() && home.find(',') == std::string::npos) out += "/drive:home," + home + "\n";
	return out;
}

RdpError rdp_error(std::string_view output) {
	const auto has = [output](std::string_view word) { return output.find(word) != std::string_view::npos; };
	// the user closed the window while it was connecting
	if (has("ERRCONNECT_CONNECT_CANCELLED")) return RdpError::NONE;
	// only a certificate that is not the one kept gets refused
	if (has("certificate not trusted")) return RdpError::CERTIFICATE;
	if (has("ERRCONNECT_LOGON_FAILURE") || has("ERRCONNECT_AUTHENTICATION_FAILED") ||
	    has("ERRCONNECT_WRONG_PASSWORD") || has("ERRCONNECT_PASSWORD_") || has("ERRCONNECT_ACCOUNT_") ||
	    has("STATUS_LOGON_FAILURE"))
		return RdpError::LOGON;
	if (has("ERRCONNECT_DNS_") || has("ERRCONNECT_CONNECT_FAILED") || has("ERRCONNECT_CONNECT_TRANSPORT_FAILED"))
		return RdpError::UNREACHABLE;
	if (has("ERRCONNECT_")) return RdpError::OTHER;
	return RdpError::NONE;
}

}
