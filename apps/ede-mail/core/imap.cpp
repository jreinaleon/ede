// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "imap.h"
#include "oauth.h"

#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <netdb.h>
#include <openssl/err.h>
#include <openssl/ssl.h>
#include <openssl/x509v3.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <fcntl.h>
#include <unistd.h>

namespace mail {
namespace {

// Safeguards, not settings
constexpr int kTimeoutSeconds = 30;
constexpr std::size_t kMaxResponse = 64u * 1024 * 1024;  // one answer
constexpr int kMaxDepth = 40;

std::string upper(std::string s) {
	for (char &c : s)
		if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
	return s;
}

unsigned long number(const std::string &s) { return std::strtoul(s.c_str(), nullptr, 10); }

void add_utf8(std::string &out, std::uint32_t c) {
	if (c < 0x80) out += char(c);
	else if (c < 0x800) {
		out += char(0xC0 | (c >> 6));
		out += char(0x80 | (c & 0x3F));
	} else if (c < 0x10000) {
		out += char(0xE0 | (c >> 12));
		out += char(0x80 | ((c >> 6) & 0x3F));
		out += char(0x80 | (c & 0x3F));
	} else {
		out += char(0xF0 | (c >> 18));
		out += char(0x80 | ((c >> 12) & 0x3F));
		out += char(0x80 | ((c >> 6) & 0x3F));
		out += char(0x80 | (c & 0x3F));
	}
}

}  // namespace

std::string decode_folder_name(const std::string &name) {
	std::string out;
	for (std::size_t i = 0; i < name.size(); i++) {
		if (name[i] != '&') {
			out += name[i];
			continue;
		}
		const std::size_t end = name.find('-', i + 1);
		if (end == std::string::npos) return name;
		if (end == i + 1) {
			out += '&';
			i = end;
			continue;
		}
		std::uint32_t bits = 0, high = 0;
		int have = 0;
		for (std::size_t k = i + 1; k < end; k++) {
			const char c = name[k];
			int v;
			if (c >= 'A' && c <= 'Z') v = c - 'A';
			else if (c >= 'a' && c <= 'z') v = c - 'a' + 26;
			else if (c >= '0' && c <= '9') v = c - '0' + 52;
			else if (c == '+') v = 62;
			else if (c == ',') v = 63;
			else return name;
			bits = ((bits << 6) | std::uint32_t(v)) & 0xFFFFFF;
			have += 6;
			if (have >= 16) {
				have -= 16;
				const std::uint32_t u = (bits >> have) & 0xFFFF;
				if (u >= 0xD800 && u < 0xDC00) high = u;
				else if (u >= 0xDC00 && u < 0xE000) {
					if (high) add_utf8(out, 0x10000 + ((high - 0xD800) << 10) + (u - 0xDC00));
					high = 0;
				} else
					add_utf8(out, u);
			}
		}
		i = end;
	}
	return out;
}

void Imap::close() {
	if (ssl_) {
		SSL_shutdown(ssl_);
		SSL_free(ssl_);
		ssl_ = nullptr;
	}
	if (ctx_) {
		SSL_CTX_free(ctx_);
		ctx_ = nullptr;
	}
	if (fd_ >= 0) ::close(fd_);
	fd_ = -1;
	buffer_.clear();
	pos_ = 0;
}

bool Imap::fail(const std::string &what) {
	error_ = what;
	if (ssl_) SSL_set_quiet_shutdown(ssl_, 1);
	close();
	return false;
}

bool Imap::secure(const std::string &host) {
	ctx_ = SSL_CTX_new(TLS_client_method());
	if (!ctx_) return fail("TLS");
	SSL_CTX_set_min_proto_version(ctx_, TLS1_2_VERSION);
	SSL_CTX_set_verify(ctx_, SSL_VERIFY_PEER, nullptr);
	SSL_CTX_set_default_verify_paths(ctx_);
	ssl_ = SSL_new(ctx_);
	if (!ssl_) return fail("TLS");
	// the certificate must be of this server
	X509_VERIFY_PARAM *param = SSL_get0_param(ssl_);
	if (!X509_VERIFY_PARAM_set1_ip_asc(param, host.c_str())) {
		SSL_set_tlsext_host_name(ssl_, host.c_str());
		if (!SSL_set1_host(ssl_, host.c_str())) return fail("TLS");
	}
	SSL_set_fd(ssl_, fd_);
	ERR_clear_error();
	if (SSL_connect(ssl_) != 1) {
		const long v = SSL_get_verify_result(ssl_);
		if (v != X509_V_OK) return fail(std::string("TLS: ") + X509_verify_cert_error_string(v));
		const unsigned long e = ERR_get_error();
		return fail(std::string("TLS: ") + (e ? ERR_reason_error_string(e) : "handshake failed"));
	}
	return true;
}

bool Imap::write_all(const std::string &data) {
	for (std::size_t done = 0; done < data.size();) {
		long n;
		if (ssl_) n = SSL_write(ssl_, data.data() + done, int(std::min<std::size_t>(data.size() - done, 1 << 16)));
		else n = send(fd_, data.data() + done, data.size() - done, MSG_NOSIGNAL);
		if (n > 0) done += std::size_t(n);
		else if (!(n < 0 && !ssl_ && errno == EINTR)) return fail(std::strerror(errno ? errno : EPIPE));
	}
	return true;
}

bool Imap::fill() {
	if (fd_ < 0) return false;
	if (pos_ > 0) {
		buffer_.erase(0, pos_);
		pos_ = 0;
	}
	char chunk[16384];
	for (;;) {
		errno = 0;
		const long n = ssl_ ? SSL_read(ssl_, chunk, sizeof chunk) : recv(fd_, chunk, sizeof chunk, 0);
		if (n > 0) {
			received_ += std::size_t(n);
			if (received_ > kMaxResponse) return fail(std::strerror(EMSGSIZE));
			buffer_.append(chunk, std::size_t(n));
			return true;
		}
		if (n < 0 && errno == EINTR) continue;
		return fail(std::strerror(errno == EAGAIN ? ETIMEDOUT : errno ? errno : ECONNRESET));
	}
}

bool Imap::peek(char &c) {
	if (pos_ >= buffer_.size() && !fill()) return false;
	c = buffer_[pos_];
	return true;
}

bool Imap::get(char &c) {
	if (!peek(c)) return false;
	pos_++;
	return true;
}

bool Imap::read_line(std::string &line) {
	line.clear();
	char c;
	while (get(c)) {
		if (c == '\n') {
			if (!line.empty() && line.back() == '\r') line.pop_back();
			return true;
		}
		line += c;
	}
	return false;
}

// Values up to the end of the line, or up to ')' inside a list
bool Imap::read_values(std::vector<Value> &out, bool in_list, int depth) {
	if (depth > kMaxDepth) return fail("bad answer");
	for (;;) {
		char c;
		if (!get(c)) return false;
		if (c == ' ' || c == '\r') continue;
		if (c == '\n') return in_list ? fail("bad answer") : true;
		if (c == ')') return in_list ? true : fail("bad answer");
		Value v;
		if (c == '(') {
			v.list = true;
			if (!read_values(v.items, true, depth + 1)) return false;
		} else if (c == '"') {
			for (;;) {
				if (!get(c)) return false;
				if (c == '"') break;
				if (c == '\\' && !get(c)) return false;
				if (c == '\n') return fail("bad answer");
				v.text += c;
			}
		} else if (c == '{') {
			std::string rest;
			if (!read_line(rest) || rest.empty() || rest.back() != '}') return fail("bad answer");
			const unsigned long size = number(rest);
			if (size > kMaxResponse) return fail(std::strerror(EMSGSIZE));
			v.text.reserve(size);
			while (v.text.size() < size) {
				if (pos_ >= buffer_.size() && !fill()) return false;
				const std::size_t take = std::min<std::size_t>(size - v.text.size(), buffer_.size() - pos_);
				v.text.append(buffer_, pos_, take);
				pos_ += take;
			}
		} else {
			// an atom; a [section] belongs to it, spaces and parentheses included
			int bracket = 0;
			v.text += c;
			if (c == '[') bracket++;
			for (;;) {
				if (!peek(c)) return false;
				if (c == '\r' || c == '\n' || (!bracket && (c == ' ' || c == '(' || c == ')'))) break;
				pos_++;
				if (c == '[') bracket++;
				if (c == ']') bracket--;
				v.text += c;
			}
		}
		out.push_back(std::move(v));
	}
}

bool Imap::read_response(Response &r) {
	r = Response{};
	received_ = 0;
	char c = 0;
	while (get(c) && c != ' ' && c != '\n') r.tag += c;
	if (fd_ < 0) return false;
	if (r.tag == "+" ) return read_line(r.text);
	std::string word;
	while (get(c) && c != ' ' && c != '\n' && c != '\r') word += c;
	if (fd_ < 0) return false;
	const std::string w = upper(word);
	if (w == "OK" || w == "NO" || w == "BAD" || w == "BYE" || w == "PREAUTH") {
		// free text to the end of the line
		r.status = w;
		if (c == '\n') return true;
		return read_line(r.text);
	}
	Value first;
	first.text = word;
	r.items.push_back(std::move(first));
	if (c == '\n') return true;
	return read_values(r.items, false, 0);
}

bool Imap::command(const std::vector<Part> &parts, std::vector<Response> *untagged) {
	if (untagged) untagged->clear();
	if (fd_ < 0) return false;
	error_.clear();
	char tag[16];
	std::snprintf(tag, sizeof tag, "a%04u", ++tag_);
	std::string line = tag;
	std::size_t total = 0;
	Response r;
	auto collect = [&](Response &answer) {
		total += received_;
		if (total > 2 * kMaxResponse) return fail(std::strerror(EMSGSIZE));
		if (untagged && answer.tag == "*") untagged->push_back(std::move(answer));
		return true;
	};
	for (const Part &p : parts) {
		line += ' ';
		if (!p.string) {
			line += p.text;
			continue;
		}
		const bool literal = p.text.size() > 1000 || std::any_of(p.text.begin(), p.text.end(), [](char ch) {
			                     return ch == '\r' || ch == '\n' || ch == '\0' || (static_cast<unsigned char>(ch) & 0x80);
		                     });
		if (!literal) {
			line += '"';
			for (char ch : p.text) {
				if (ch == '"' || ch == '\\') line += '\\';
				line += ch;
			}
			line += '"';
			continue;
		}
		line += "{" + std::to_string(p.text.size()) + "}\r\n";
		if (!write_all(line)) return false;
		for (;;) {  // the server says when to send the literal
			if (!read_response(r)) return false;
			if (r.tag == "+") break;
			if (r.tag == tag) {
				error_ = r.text;
				return false;
			}
			if (!collect(r)) return false;
		}
		line = p.text;
	}
	line += "\r\n";
	if (!write_all(line)) return false;
	while (read_response(r)) {
		if (r.tag == tag) {
			if (r.status == "OK") return true;
			error_ = r.text.empty() ? r.status : r.text;
			return false;
		}
		if (r.tag == "+") {
			// XOAUTH2 explains a refusal this way and waits for an empty line
			if (parts.empty() || parts.front().text != "AUTHENTICATE" || !write_all("\r\n")) return fail("bad answer");
			continue;
		}
		if (!collect(r)) return false;
	}
	return false;
}

bool Imap::connect(const Server &server, const std::string &password) {
	close();
	error_.clear();
	if (server.security == Security::None && !plain_allowed(server.host))
		return fail("unencrypted connections are only allowed to this computer");
	addrinfo hints{}, *list = nullptr;
	hints.ai_socktype = SOCK_STREAM;
	const int rc = getaddrinfo(server.host.c_str(), std::to_string(server.port).c_str(), &hints, &list);
	if (rc != 0) return fail(gai_strerror(rc));
	int why = ECONNREFUSED;
	for (addrinfo *a = list; a && fd_ < 0; a = a->ai_next) {
		const int fd = socket(a->ai_family, a->ai_socktype | SOCK_CLOEXEC | SOCK_NONBLOCK, a->ai_protocol);
		if (fd < 0) continue;
		int err = 0;
		if (::connect(fd, a->ai_addr, a->ai_addrlen) != 0) {
			err = errno;
			pollfd p{fd, POLLOUT, 0};
			if (err == EINPROGRESS) {
				socklen_t n = sizeof err;
				if (poll(&p, 1, kTimeoutSeconds * 1000) > 0) getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &n);
				else err = ETIMEDOUT;
			}
		}
		if (err) {
			why = err;
			::close(fd);
			continue;
		}
		fcntl(fd, F_SETFL, 0);
		const timeval limit{kTimeoutSeconds, 0};
		setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof limit);
		setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &limit, sizeof limit);
		fd_ = fd;
	}
	freeaddrinfo(list);
	if (fd_ < 0) return fail(std::strerror(why));
	if (server.security == Security::Tls && !secure(server.host)) return false;

	Response r;
	if (!read_response(r)) return false;
	if (r.status != "OK" && r.status != "PREAUTH") return fail(r.text);
	if (server.security == Security::StartTls) {
		if (!command({{"STARTTLS", false}})) return fail(error_.empty() ? "STARTTLS" : error_);
		// anything that came before the encryption is not to be trusted
		if (pos_ != buffer_.size()) return fail("bad answer");
		if (!secure(server.host)) return false;
	}
	if (r.status != "PREAUTH") {
		const bool ok = server.bearer ? command({{"AUTHENTICATE", false}, {"XOAUTH2", false}, {xoauth2(server.user, password), false}})
		                              : command({{"LOGIN", false}, {server.user, true}, {password, true}});
		if (!ok) return fail(error_);
	}
	std::vector<Response> answers;
	capabilities_.clear();
	if (!command({{"CAPABILITY", false}}, &answers)) return fail(error_);
	for (const Response &a : answers)
		if (!a.items.empty() && upper(a.items[0].text) == "CAPABILITY")
			for (const Value &v : a.items) capabilities_.insert(upper(v.text));
	return true;
}

bool Imap::alive() { return command({{"NOOP", false}}); }

bool Imap::list(std::vector<Folder> &out) {
	out.clear();
	std::vector<Response> answers;
	if (!command({{"LIST", false}, {"", true}, {"*", true}}, &answers)) return false;
	for (const Response &a : answers) {
		// * LIST (flags) "delimiter" name
		if (a.items.size() < 4 || upper(a.items[0].text) != "LIST" || !a.items[1].list) continue;
		Folder f;
		f.name = a.items[3].text;
		f.display = decode_folder_name(f.name);
		for (const Value &flag : a.items[1].items) {
			const std::string u = upper(flag.text);
			if (u == "\\NOSELECT" || u == "\\NONEXISTENT") f.selectable = false;
			if (u == "\\SENT") f.sent = true;
			if (u == "\\TRASH") f.trash = true;
		}
		out.push_back(std::move(f));
	}
	// servers without special-use flags: the usual names
	auto guess = [&](bool Folder::*kind, std::initializer_list<const char *> names) {
		if (std::any_of(out.begin(), out.end(), [&](const Folder &f) { return f.*kind; })) return;
		for (const char *n : names)
			for (Folder &f : out)
				if (upper(f.name) == n || upper(f.name) == std::string("INBOX.") + n) {
					f.*kind = true;
					return;
				}
	};
	guess(&Folder::sent, {"SENT", "SENT ITEMS", "SENT MESSAGES", "ENVIADOS"});
	guess(&Folder::trash, {"TRASH", "DELETED ITEMS", "DELETED MESSAGES", "PAPELERA"});
	std::stable_sort(out.begin(), out.end(), [](const Folder &a, const Folder &b) {
		const bool x = upper(a.name) == "INBOX", y = upper(b.name) == "INBOX";
		return x != y ? x : upper(a.display) < upper(b.display);
	});
	return true;
}

bool Imap::select(const std::string &folder, unsigned long &exists) {
	exists = 0;
	std::vector<Response> answers;
	if (!command({{"SELECT", false}, {folder, true}}, &answers)) return false;
	for (const Response &a : answers)
		if (a.items.size() >= 2 && upper(a.items[1].text) == "EXISTS") exists = number(a.items[0].text);
	return true;
}

// * n FETCH (name value ...)
bool Imap::fetched(const Response &r, std::vector<Value> *&items) {
	if (r.items.size() < 3 || upper(r.items[1].text) != "FETCH" || !r.items[2].list) return false;
	items = const_cast<std::vector<Value> *>(&r.items[2].items);
	return true;
}

bool Imap::headers(unsigned long exists, unsigned long count, std::vector<Header> &out) {
	out.clear();
	if (exists == 0 || count == 0) return true;
	const unsigned long first = exists > count ? exists - count + 1 : 1;
	std::vector<Response> answers;
	if (!command({{"FETCH " + std::to_string(first) + ":" + std::to_string(exists) +
	                   " (UID FLAGS BODY.PEEK[HEADER.FIELDS (FROM TO SUBJECT DATE)])",
	               false}},
	             &answers))
		return false;
	for (const Response &a : answers) {
		std::vector<Value> *items = nullptr;
		if (!fetched(a, items)) continue;
		Header h;
		bool deleted = false;
		for (std::size_t i = 0; i + 1 < items->size(); i += 2) {
			const std::string name = upper((*items)[i].text);
			Value &v = (*items)[i + 1];
			if (name == "UID") h.uid = number(v.text);
			else if (name == "FLAGS") {
				for (const Value &flag : v.items) {
					const std::string u = upper(flag.text);
					if (u == "\\SEEN") h.seen = true;
					if (u == "\\ANSWERED") h.answered = true;
					if (u == "\\DELETED") deleted = true;
				}
			} else if (name.rfind("BODY[", 0) == 0)
				h.fields = std::move(v.text);
		}
		if (h.uid && !deleted) out.push_back(std::move(h));
	}
	std::sort(out.begin(), out.end(), [](const Header &a, const Header &b) { return a.uid < b.uid; });
	return true;
}

bool Imap::message(unsigned long uid, std::string &raw) {
	raw.clear();
	std::vector<Response> answers;
	if (!command({{"UID FETCH " + std::to_string(uid) + " BODY.PEEK[]", false}}, &answers)) return false;
	for (const Response &a : answers) {
		std::vector<Value> *items = nullptr;
		if (!fetched(a, items)) continue;
		for (std::size_t i = 0; i + 1 < items->size(); i += 2)
			if (upper((*items)[i].text) == "BODY[]") raw = std::move((*items)[i + 1].text);
	}
	if (raw.empty()) {
		error_ = "the message is no longer there";
		return false;
	}
	return true;
}

bool Imap::mark_seen(unsigned long uid) {
	return command({{"UID STORE " + std::to_string(uid) + " +FLAGS.SILENT (\\Seen)", false}});
}

bool Imap::remove(unsigned long uid, const std::string &trash) {
	const std::string id = std::to_string(uid);
	if (!trash.empty()) {
		if (capabilities_.count("MOVE")) return command({{"UID MOVE " + id, false}, {trash, true}});
		if (!command({{"UID COPY " + id, false}, {trash, true}})) return false;
	}
	if (!command({{"UID STORE " + id + " +FLAGS.SILENT (\\Deleted)", false}})) return false;
	// without UIDPLUS a plain EXPUNGE would also remove what another program marked
	if (capabilities_.count("UIDPLUS")) return command({{"UID EXPUNGE " + id, false}});
	return true;
}

bool Imap::append(const std::string &folder, const std::string &message) {
	// the message is always sent as a literal
	if (fd_ < 0) return false;
	std::string padded = message;
	if (padded.find('\n') == std::string::npos) padded += "\r\n";
	return command({{"APPEND", false}, {folder, true}, {"(\\Seen)", false}, {padded, true}});
}

}  // namespace mail
