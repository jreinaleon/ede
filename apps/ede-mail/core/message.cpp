// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "message.h"

#include <gmime/gmime.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <memory>

namespace mail {
namespace {

constexpr std::size_t kMaxText = 4u * 1024 * 1024;  // shown, a safeguard

struct Unref {
	void operator()(void *p) const { g_object_unref(p); }
};
template <class T> using Ref = std::unique_ptr<T, Unref>;

std::string take(char *s) {
	const std::unique_ptr<char, void (*)(void *)> owned(s, g_free);
	return owned ? owned.get() : "";
}

std::string str(const char *s) { return s ? s : ""; }

std::string address_text(InternetAddressList *list) {
	if (!list || internet_address_list_length(list) == 0) return {};
	return take(internet_address_list_to_string(list, nullptr, FALSE));
}

std::string bytes(GMimeStream *stream) {
	GByteArray *a = g_mime_stream_mem_get_byte_array(GMIME_STREAM_MEM(stream));
	return a && a->len ? std::string(reinterpret_cast<const char *>(a->data), a->len) : std::string();
}

struct Parts {
	std::string plain, html;
	std::vector<Attachment> attachments;
};

void collect(GMimeObject *, GMimeObject *part, gpointer data) {
	Parts &out = *static_cast<Parts *>(data);
	if (GMIME_IS_MESSAGE_PART(part)) {
		GMimeMessage *inner = g_mime_message_part_get_message(GMIME_MESSAGE_PART(part));
		if (!inner) return;
		Attachment a;
		a.name = "message.eml";
		a.type = "message/rfc822";
		a.data = take(g_mime_object_to_string(GMIME_OBJECT(inner), nullptr));
		out.attachments.push_back(std::move(a));
		return;
	}
	if (!GMIME_IS_PART(part)) return;
	GMimeContentType *type = g_mime_object_get_content_type(part);
	const bool attached = g_mime_part_is_attachment(GMIME_PART(part));
	const char *name = g_mime_part_get_filename(GMIME_PART(part));
	if (!attached && GMIME_IS_TEXT_PART(part) &&
	    (g_mime_content_type_is_type(type, "text", "plain") || g_mime_content_type_is_type(type, "text", "html"))) {
		std::string &to = g_mime_content_type_is_type(type, "text", "html") ? out.html : out.plain;
		if (to.size() < kMaxText) {
			if (!to.empty()) to += "\n";
			to += take(g_mime_text_part_get_text(GMIME_TEXT_PART(part)));
		}
		return;
	}
	GMimeDataWrapper *content = g_mime_part_get_content(GMIME_PART(part));
	if (!content) return;
	Ref<GMimeStream> mem(g_mime_stream_mem_new());
	g_mime_data_wrapper_write_to_stream(content, mem.get());
	Attachment a;
	a.type = take(g_mime_content_type_get_mime_type(type));
	a.name = name ? name : "attachment";
	a.data = bytes(mem.get());
	out.attachments.push_back(std::move(a));
}

// A header value must not carry further headers
std::string one_line(std::string s) {
	std::replace(s.begin(), s.end(), '\r', ' ');
	std::replace(s.begin(), s.end(), '\n', ' ');
	return s;
}

void add_addresses(GMimeMessage *m, GMimeAddressType type, const std::string &list) {
	if (list.empty()) return;
	const Ref<InternetAddressList> parsed(internet_address_list_parse(nullptr, one_line(list).c_str()));
	if (!parsed) return;
	internet_address_list_append(g_mime_message_get_addresses(m, type), parsed.get());
}

}  // namespace

void init_messages() { g_mime_init(); }

Message parse_message(const std::string &raw) {
	Message out;
	Ref<GMimeStream> stream(g_mime_stream_mem_new_with_buffer(raw.data(), raw.size()));
	Ref<GMimeParser> parser(g_mime_parser_new_with_stream(stream.get()));
	Ref<GMimeMessage> m(g_mime_parser_construct_message(parser.get(), nullptr));
	if (!m) return out;
	out.from = address_text(g_mime_message_get_from(m.get()));
	out.to = address_text(g_mime_message_get_to(m.get()));
	out.cc = address_text(g_mime_message_get_cc(m.get()));
	out.reply_to = address_text(g_mime_message_get_reply_to(m.get()));
	out.subject = str(g_mime_message_get_subject(m.get()));
	out.message_id = str(g_mime_message_get_message_id(m.get()));
	out.references = str(g_mime_object_get_header(GMIME_OBJECT(m.get()), "References"));
	if (GDateTime *d = g_mime_message_get_date(m.get())) out.date = std::time_t(g_date_time_to_unix(d));
	Parts parts;
	if (g_mime_message_get_mime_part(m.get())) g_mime_message_foreach(m.get(), collect, &parts);
	out.text = !parts.plain.empty() ? parts.plain : html_to_text(parts.html);
	std::erase(out.text, '\r');
	out.attachments = std::move(parts.attachments);
	return out;
}

std::string compose_message(const Draft &d) {
	Ref<GMimeMessage> m(g_mime_message_new(TRUE));
	g_mime_message_add_mailbox(m.get(), GMIME_ADDRESS_TYPE_FROM,
	                           d.from_name.empty() ? nullptr : one_line(d.from_name).c_str(), one_line(d.from_address).c_str());
	add_addresses(m.get(), GMIME_ADDRESS_TYPE_TO, d.to);
	add_addresses(m.get(), GMIME_ADDRESS_TYPE_CC, d.cc);
	g_mime_message_set_subject(m.get(), one_line(d.subject).c_str(), "utf-8");
	const std::unique_ptr<GDateTime, void (*)(GDateTime *)> now(g_date_time_new_now_local(), g_date_time_unref);
	g_mime_message_set_date(m.get(), now.get());
	const std::size_t at = d.from_address.find('@');
	const std::string domain = at == std::string::npos ? "localhost" : one_line(d.from_address.substr(at + 1));
	g_mime_message_set_message_id(m.get(), take(g_mime_utils_generate_message_id(domain.c_str())).c_str());
	if (!d.in_reply_to.empty()) {
		const std::string ref = "<" + one_line(d.in_reply_to) + ">";
		g_mime_object_set_header(GMIME_OBJECT(m.get()), "In-Reply-To", ref.c_str(), nullptr);
		const std::string all = d.references.empty() ? ref : one_line(d.references) + " " + ref;
		g_mime_object_set_header(GMIME_OBJECT(m.get()), "References", all.c_str(), nullptr);
	}

	Ref<GMimeTextPart> body(g_mime_text_part_new_with_subtype("plain"));
	g_mime_text_part_set_charset(body.get(), "utf-8");
	g_mime_text_part_set_text(body.get(), d.text.c_str());
	// always valid on the wire, whatever the text
	g_mime_part_set_content_encoding(GMIME_PART(body.get()), GMIME_CONTENT_ENCODING_QUOTEDPRINTABLE);
	if (d.attachments.empty()) {
		g_mime_message_set_mime_part(m.get(), GMIME_OBJECT(body.get()));
	} else {
		Ref<GMimeMultipart> multi(g_mime_multipart_new_with_subtype("mixed"));
		g_mime_multipart_add(multi.get(), GMIME_OBJECT(body.get()));
		for (const Attachment &a : d.attachments) {
			Ref<GMimePart> p(g_mime_part_new_with_type("application", "octet-stream"));
			Ref<GMimeStream> mem(g_mime_stream_mem_new_with_buffer(a.data.data(), a.data.size()));
			Ref<GMimeDataWrapper> wrap(g_mime_data_wrapper_new_with_stream(mem.get(), GMIME_CONTENT_ENCODING_BINARY));
			g_mime_part_set_content(p.get(), wrap.get());
			g_mime_part_set_content_encoding(p.get(), GMIME_CONTENT_ENCODING_BASE64);
			g_mime_object_set_disposition(GMIME_OBJECT(p.get()), "attachment");
			g_mime_part_set_filename(p.get(), one_line(a.name).c_str());
			g_mime_multipart_add(multi.get(), GMIME_OBJECT(p.get()));
		}
		g_mime_message_set_mime_part(m.get(), GMIME_OBJECT(multi.get()));
	}
	const std::unique_ptr<GMimeFormatOptions, void (*)(GMimeFormatOptions *)> options(g_mime_format_options_new(),
	                                                                                 g_mime_format_options_free);
	g_mime_format_options_set_newline_format(options.get(), GMIME_NEWLINE_FORMAT_DOS);
	return take(g_mime_object_to_string(GMIME_OBJECT(m.get()), options.get()));
}

namespace {
void add_mailboxes(InternetAddressList *list, std::vector<std::string> &out, int depth) {
	for (int i = 0; i < internet_address_list_length(list); i++) {
		InternetAddress *a = internet_address_list_get_address(list, i);
		if (INTERNET_ADDRESS_IS_MAILBOX(a)) {
			const std::string addr = str(internet_address_mailbox_get_addr(INTERNET_ADDRESS_MAILBOX(a)));
			// nothing that could end the command of the server
			if (addr.find('@') != std::string::npos && addr.find_first_of("\r\n <>") == std::string::npos) out.push_back(addr);
		} else if (depth < 3 && INTERNET_ADDRESS_IS_GROUP(a))
			add_mailboxes(internet_address_group_get_members(INTERNET_ADDRESS_GROUP(a)), out, depth + 1);
	}
}
}  // namespace

std::vector<std::string> addresses(const std::string &list) {
	std::vector<std::string> out;
	const Ref<InternetAddressList> parsed(internet_address_list_parse(nullptr, one_line(list).c_str()));
	if (!parsed) return out;
	add_mailboxes(parsed.get(), out, 0);
	return out;
}

std::string html_to_text(const std::string &html) {
	std::string out;
	const std::size_t n = std::min(html.size(), kMaxText);
	auto lower_starts = [&](std::size_t at, const char *word) {
		for (std::size_t k = 0; word[k]; k++) {
			if (at + k >= n) return false;
			const char c = html[at + k];
			if ((c >= 'A' && c <= 'Z' ? char(c - 'A' + 'a') : c) != word[k]) return false;
		}
		return true;
	};
	auto newline = [&](int want) {
		while (!out.empty() && out.back() == ' ') out.pop_back();
		if (out.empty()) return;
		int have = 0;
		while (have < int(out.size()) && out[out.size() - 1 - have] == '\n') have++;
		for (; have < want; have++) out += '\n';
	};
	bool space = false;
	for (std::size_t i = 0; i < n;) {
		const char c = html[i];
		if (c == '<') {
			if (lower_starts(i, "<!--")) {
				const std::size_t end = html.find("-->", i + 4);
				i = end == std::string::npos ? n : end + 3;
				continue;
			}
			bool skipped = false;
			for (const char *tag : {"script", "style", "head", "title"}) {
				const std::string open = std::string("<") + tag, close = std::string("</") + tag;
				if (!lower_starts(i, open.c_str())) continue;
				const char after = i + open.size() < n ? html[i + open.size()] : '>';
				if (std::isalnum(static_cast<unsigned char>(after))) continue;
				std::size_t j = i + 1;
				while (j < n && !lower_starts(j, close.c_str())) j++;
				const std::size_t end = html.find('>', j);
				i = end == std::string::npos ? n : end + 1;
				skipped = true;
				break;
			}
			if (skipped) continue;
			const std::size_t end = html.find('>', i);
			if (end == std::string::npos) break;
			std::size_t k = i + 1;
			if (k < n && html[k] == '/') k++;
			std::string name;
			while (k < end && std::isalnum(static_cast<unsigned char>(html[k])))
				name += char(std::tolower(static_cast<unsigned char>(html[k++])));
			if (name == "br") out += '\n';
			else if (name == "p" || name == "h1" || name == "h2" || name == "h3" || name == "table" || name == "blockquote")
				newline(2);
			else if (name == "div" || name == "tr" || name == "li" || name == "ul" || name == "ol") {
				newline(1);
				if (name == "li" && html[i + 1] != '/') out += "- ";
			} else if (name == "td" && !out.empty() && out.back() != '\n')
				space = true;
			i = end + 1;
			continue;
		}
		if (c == ' ' || c == '\n' || c == '\r' || c == '\t') {
			space = true;
			i++;
			continue;
		}
		if (space && !out.empty() && out.back() != '\n' && out.back() != ' ') out += ' ';
		space = false;
		if (c == '&') {
			const std::size_t end = html.find(';', i + 1);
			if (end != std::string::npos && end - i <= 10) {
				const std::string e = html.substr(i + 1, end - i - 1);
				gunichar u = 0;
				if (e == "amp") u = '&';
				else if (e == "lt") u = '<';
				else if (e == "gt") u = '>';
				else if (e == "quot") u = '"';
				else if (e == "apos") u = '\'';
				else if (e == "nbsp") u = ' ';
				else if (e == "euro") u = 0x20AC;
				else if (e.size() > 1 && e[0] == '#')
					u = gunichar(std::strtoul(e.c_str() + (e[1] == 'x' || e[1] == 'X' ? 2 : 1), nullptr,
					                          e[1] == 'x' || e[1] == 'X' ? 16 : 10));
				if (u && g_unichar_validate(u)) {
					char buf[8];
					out.append(buf, std::size_t(g_unichar_to_utf8(u, buf)));
					i = end + 1;
					continue;
				}
			}
		}
		out += c;
		i++;
	}
	while (!out.empty() && (out.back() == '\n' || out.back() == ' ')) out.pop_back();
	return out;
}

std::string safe_file_name(const std::string &name) {
	std::string out;
	const std::size_t slash = name.find_last_of("/\\");
	for (char c : slash == std::string::npos ? name : name.substr(slash + 1))
		if (static_cast<unsigned char>(c) >= 32 && c != 127) out += c;
	while (!out.empty() && out[0] == '.') out.erase(0, 1);
	if (out.size() > 200) {
		std::size_t cut = 200;
		while (cut && (static_cast<unsigned char>(out[cut]) & 0xC0) == 0x80) cut--;
		out.resize(cut);
	}
	return out.empty() ? "attachment" : out;
}

std::string quoted(const std::string &text) {
	std::string out;
	for (std::size_t pos = 0; pos < text.size();) {
		std::size_t end = text.find('\n', pos);
		if (end == std::string::npos) end = text.size();
		out += text[pos] == '>' ? ">" : "> ";
		out.append(text, pos, end - pos);
		out += '\n';
		pos = end + 1;
	}
	return out;
}

}  // namespace mail
