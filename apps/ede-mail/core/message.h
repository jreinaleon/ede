// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Reading and writing messages (MIME), with GMime. All texts are UTF-8.
#ifndef EDE_MAIL_MESSAGE_H
#define EDE_MAIL_MESSAGE_H

#include <ctime>
#include <string>
#include <vector>

namespace mail {

struct Attachment {
	std::string name, type, data;
};

struct Message {
	std::string from, to, cc, reply_to, subject, message_id, references;
	std::time_t date = 0;
	std::string text;  // plain text; taken from the HTML if there is no other
	std::vector<Attachment> attachments;
};

struct Draft {
	std::string from_name, from_address;
	std::string to, cc, bcc, subject, text;
	std::string in_reply_to, references;
	std::vector<Attachment> attachments;
};

// Once, before anything else of this file
void init_messages();
Message parse_message(const std::string &raw);
// The whole message as it is sent, with CRLF line ends; Bcc is not in it
std::string compose_message(const Draft &draft);
// The bare addresses of a list such as "Ann <ann@example.org>, bob@example.org"
std::vector<std::string> addresses(const std::string &list);
std::string html_to_text(const std::string &html);
// A name of an attachment that is safe to create in a folder
std::string safe_file_name(const std::string &name);
// "> " before every line
std::string quoted(const std::string &text);

}  // namespace mail

#endif
