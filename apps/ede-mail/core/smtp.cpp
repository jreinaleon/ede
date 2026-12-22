// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "smtp.h"

#include <curl/curl.h>

#include <algorithm>
#include <cstring>

namespace mail {
namespace {

struct Upload {
	const std::string &data;
	std::size_t done = 0;
};

std::size_t read_cb(char *out, std::size_t size, std::size_t items, void *arg) {
	Upload &u = *static_cast<Upload *>(arg);
	const std::size_t n = std::min(size * items, u.data.size() - u.done);
	std::memcpy(out, u.data.data() + u.done, n);
	u.done += n;
	return n;
}

}  // namespace

bool send_message(const Server &server, const std::string &password, const std::string &from,
                  const std::vector<std::string> &recipients, const std::string &message, std::string &error) {
	if (server.security == Security::None && !plain_allowed(server.host)) {
		error = "unencrypted connections are only allowed to this computer";
		return false;
	}
	CURL *curl = curl_easy_init();
	if (!curl) {
		error = "libcurl";
		return false;
	}
	const std::string host = server.host.find(':') == std::string::npos ? server.host : "[" + server.host + "]";
	const std::string url = std::string(server.security == Security::Tls ? "smtps://" : "smtp://") + host + ":" +
	                        std::to_string(server.port);
	curl_slist *to = nullptr;
	for (const std::string &r : recipients) to = curl_slist_append(to, ("<" + r + ">").c_str());
	const std::string sender = "<" + from + ">";
	Upload upload{message};
	char why[CURL_ERROR_SIZE] = "";
	curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
	curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "smtp,smtps");
	curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
	curl_easy_setopt(curl, CURLOPT_PROXY, "");
	if (server.security == Security::StartTls) curl_easy_setopt(curl, CURLOPT_USE_SSL, long(CURLUSESSL_ALL));
	if (!server.user.empty()) {
		curl_easy_setopt(curl, CURLOPT_USERNAME, server.user.c_str());
		if (server.bearer) {
			curl_easy_setopt(curl, CURLOPT_XOAUTH2_BEARER, password.c_str());
			curl_easy_setopt(curl, CURLOPT_LOGIN_OPTIONS, "AUTH=XOAUTH2");
		} else
			curl_easy_setopt(curl, CURLOPT_PASSWORD, password.c_str());
	}
	curl_easy_setopt(curl, CURLOPT_MAIL_FROM, sender.c_str());
	curl_easy_setopt(curl, CURLOPT_MAIL_RCPT, to);
	curl_easy_setopt(curl, CURLOPT_UPLOAD, 1L);
	curl_easy_setopt(curl, CURLOPT_READFUNCTION, read_cb);
	curl_easy_setopt(curl, CURLOPT_READDATA, &upload);
	curl_easy_setopt(curl, CURLOPT_INFILESIZE_LARGE, curl_off_t(message.size()));
	curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 30L);
	curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1L);
	curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, 60L);
	curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, why);
	const CURLcode rc = curl_easy_perform(curl);
	if (rc != CURLE_OK) error = why[0] ? why : curl_easy_strerror(rc);
	curl_slist_free_all(to);
	curl_easy_cleanup(curl);
	return rc == CURLE_OK;
}

}  // namespace mail
