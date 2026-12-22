// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The part of IMAP (RFC 3501) a mail reader needs, over TLS. Every call blocks, with a time
// limit: the program runs them in a thread of their own.
#ifndef EDE_MAIL_IMAP_H
#define EDE_MAIL_IMAP_H

#include "account.h"

#include <cstddef>
#include <set>
#include <string>
#include <vector>

struct ssl_st;
struct ssl_ctx_st;

namespace mail {

struct Folder {
	std::string name;     // as the server writes it
	std::string display;  // decoded, UTF-8
	bool selectable = true;
	bool sent = false, trash = false;
};

struct Header {
	unsigned long uid = 0;
	bool seen = false, answered = false;
	std::string fields;  // the From, To, Subject and Date lines
};

// A value of an answer: an atom or a string (text), or a list
struct Value {
	bool list = false;
	std::string text;
	std::vector<Value> items;
};

// Decodes the modified UTF-7 of mailbox names
std::string decode_folder_name(const std::string &name);

class Imap {
public:
	Imap() = default;
	~Imap() { close(); }
	Imap(const Imap &) = delete;
	Imap &operator=(const Imap &) = delete;

	bool connect(const Server &server, const std::string &password);
	void close();
	bool connected() const { return fd_ >= 0; }
	bool alive();  // asks the server

	bool list(std::vector<Folder> &out);
	bool select(const std::string &folder, unsigned long &exists);
	// The headers of the last \p count messages of the selected folder, oldest first
	bool headers(unsigned long exists, unsigned long count, std::vector<Header> &out);
	bool message(unsigned long uid, std::string &raw);
	bool mark_seen(unsigned long uid);
	// Moves to the trash folder; with no trash (or from it) the message is removed
	bool remove(unsigned long uid, const std::string &trash);
	bool append(const std::string &folder, const std::string &message);

	const std::string &error() const { return error_; }

private:
	struct Response {
		std::string tag;
		std::vector<Value> items;  // of an untagged answer
		std::string status, text;  // OK, NO or BAD of a tagged one
	};
	bool fail(const std::string &what);
	bool starttls();
	bool secure(const std::string &host);
	bool write_all(const std::string &data);
	bool fill();
	bool get(char &c);
	bool peek(char &c);
	bool read_response(Response &r);
	bool read_values(std::vector<Value> &out, bool in_list, int depth);
	bool read_line(std::string &line);
	// Sends a command; text parts marked as strings are quoted or sent as literals
	struct Part {
		std::string text;
		bool string;
	};
	bool command(const std::vector<Part> &parts, std::vector<Response> *untagged = nullptr);
	bool fetched(const Response &r, std::vector<Value> *&items);

	int fd_ = -1;
	ssl_st *ssl_ = nullptr;
	ssl_ctx_st *ctx_ = nullptr;
	std::string buffer_, error_;
	std::size_t pos_ = 0, received_ = 0;
	unsigned tag_ = 0;
	std::set<std::string> capabilities_;
};

}  // namespace mail

#endif
