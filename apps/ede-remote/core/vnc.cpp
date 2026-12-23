// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "vnc.h"

#include <rfb/rfbclient.h>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace remote {

std::uint32_t keysym_of_char(std::uint32_t c) {
	switch (c) {
		case '\b': return XK_BackSpace;
		case '\t': return XK_Tab;
		case '\n':
		case '\r': return XK_Return;
		case 27: return XK_Escape;
		case 127: return XK_Delete;
		default: break;
	}
	if ((c >= 0x20 && c < 0x7f) || (c >= 0xa0 && c <= 0xff)) return c;
	return 0x01000000u | c;
}

std::string latin1_from_utf8(std::string_view text) {
	std::string out;
	for (std::size_t i = 0; i < text.size();) {
		const auto lead = static_cast<unsigned char>(text[i]);
		const int length = lead < 0x80 ? 1 : (lead >> 5) == 6 ? 2 : (lead >> 4) == 14 ? 3 : (lead >> 3) == 30 ? 4 : 1;
		if (lead < 0x80) out += char(lead);
		else if (length == 2 && i + 1 < text.size() && lead <= 0xc3)
			out += char(((lead & 0x1f) << 6) | (static_cast<unsigned char>(text[i + 1]) & 0x3f));
		else out += '?';
		i += std::size_t(length);
	}
	return out;
}

std::string utf8_from_latin1(std::string_view text) {
	std::string out;
	for (const char ch : text) {
		const auto c = static_cast<unsigned char>(ch);
		if (c < 0x80) out += ch;
		else {
			out += char(0xc0 | (c >> 6));
			out += char(0x80 | (c & 0x3f));
		}
	}
	return out;
}

namespace {

// Safeguards: what a server may ask us to hold
constexpr int MAX_SIDE = 16384;
constexpr std::size_t MAX_PIXELS = 64u * 1024 * 1024;
constexpr int MAX_CLIPBOARD = 4 * 1024 * 1024;
constexpr unsigned CONNECT_SECONDS = 15, READ_SECONDS = 30;
constexpr int MESSAGES_PER_POLL = 64;

std::string error_text;
int tag;  // its address names our data inside the client

void log_nothing(const char *, ...) {}

void log_error(const char *format, ...) {
	char text[512];
	va_list args;
	va_start(args, format);
	std::vsnprintf(text, sizeof(text), format, args);
	va_end(args);
	error_text = text;
	while (!error_text.empty() && (error_text.back() == '\n' || error_text.back() == ' ')) error_text.pop_back();
}

}

struct VncCalls {
	static Vnc &self(rfbClient *c) { return *static_cast<Vnc *>(rfbClientGetClientData(c, &tag)); }

	static rfbBool resize(rfbClient *c) {
		Vnc &v = self(c);
		const int w = c->width, h = c->height;
		if (w <= 0 || h <= 0 || w > MAX_SIDE || h > MAX_SIDE || std::size_t(w) * std::size_t(h) > MAX_PIXELS)
			return FALSE;
		v.pixels_.assign(std::size_t(w) * std::size_t(h) * 4, 0);
		for (std::size_t i = 3; i < v.pixels_.size(); i += 4) v.pixels_[i] = 255;
		v.width_ = w;
		v.height_ = h;
		c->frameBuffer = v.pixels_.data();
		if (v.handlers_.resized) v.handlers_.resized();
		return TRUE;
	}

	// the fourth byte comes as the server likes; the picture must be opaque
	static void rectangle(rfbClient *c, int x, int y, int w, int h) {
		Vnc &v = self(c);
		const int right = std::min(x + w, v.width_), bottom = std::min(y + h, v.height_);
		for (int row = std::max(y, 0); row < bottom; ++row)
			for (int col = std::max(x, 0); col < right; ++col)
				v.pixels_[(std::size_t(row) * std::size_t(v.width_) + std::size_t(col)) * 4 + 3] = 255;
	}

	static void finished(rfbClient *c) {
		Vnc &v = self(c);
		if (v.handlers_.updated) v.handlers_.updated();
	}

	static char *password(rfbClient *c) {
		Vnc &v = self(c);
		std::string text;
		if (!v.handlers_.password || !v.handlers_.password(text)) return nullptr;
		return strdup(text.c_str());  // freed by libvncclient
	}

	static rfbCredential *credential(rfbClient *c, int type) {
		Vnc &v = self(c);
		auto *out = static_cast<rfbCredential *>(std::calloc(1, sizeof(rfbCredential)));
		if (!out) return nullptr;
		if (type == rfbCredentialTypeX509) {
			// the server's certificate is checked against the system's authorities
			out->x509Credential.x509CACertFile = strdup("/etc/ssl/certs/ca-certificates.crt");
			out->x509Credential.x509CrlVerifyMode = rfbX509CrlVerifyNone;
			return out;
		}
		std::string user, pass;
		if (type != rfbCredentialTypeUser || !v.handlers_.credentials || !v.handlers_.credentials(user, pass)) {
			std::free(out);
			return nullptr;
		}
		out->userCredential.username = strdup(user.c_str());
		out->userCredential.password = strdup(pass.c_str());
		return out;
	}

	static void cut_text(rfbClient *c, const char *text, int length) {
		Vnc &v = self(c);
		if (v.handlers_.clipboard && text && length > 0 && length <= MAX_CLIPBOARD)
			v.handlers_.clipboard(utf8_from_latin1({text, std::size_t(length)}));
	}
};

Vnc::Vnc(Handlers handlers) : handlers_(std::move(handlers)) {
	rfbClientLog = log_nothing;
	rfbClientErr = log_error;
}

Vnc::~Vnc() {
	if (client_) {
		client_->frameBuffer = nullptr;  // ours, not to be freed
		rfbClientCleanup(client_);
	}
}

bool Vnc::connect(const std::string &host, int port) {
	error_text.clear();
	rfbClient *c = rfbGetClient(8, 3, 4);
	if (!c) return false;
	rfbClientSetClientData(c, &tag, this);
	c->format.redShift = 0;
	c->format.greenShift = 8;
	c->format.blueShift = 16;
	c->canHandleNewFBSize = TRUE;
	c->appData.qualityLevel = 7;
	c->connectTimeout = CONNECT_SECONDS;
	c->readTimeout = READ_SECONDS;
	c->MallocFrameBuffer = VncCalls::resize;
	c->GotFrameBufferUpdate = VncCalls::rectangle;
	c->FinishedFrameBufferUpdate = VncCalls::finished;
	c->GetPassword = VncCalls::password;
	c->GetCredential = VncCalls::credential;
	c->GotXCutText = VncCalls::cut_text;
	std::free(c->serverHost);  // rfbGetClient leaves an empty one
	c->serverHost = strdup(host.c_str());
	c->serverPort = port;
	// on failure it frees the client, and would free a frame buffer of ours
	if (!rfbInitClient(c, nullptr, nullptr)) {
		width_ = height_ = 0;
		return false;
	}
	client_ = c;
	lost_ = false;
	return true;
}

bool Vnc::poll() {
	if (!client_ || lost_) return false;
	for (int i = 0; i < MESSAGES_PER_POLL; ++i) {
		const int ready = WaitForMessage(client_, 0);
		if (ready == 0) return true;
		if (ready < 0 || !HandleRFBServerMessage(client_)) {
			lost_ = true;
			return false;
		}
	}
	return true;
}

int Vnc::fd() const { return client_ ? int(client_->sock) : -1; }

std::string Vnc::name() const { return client_ && client_->desktopName ? client_->desktopName : ""; }

void Vnc::pointer(int x, int y, int buttons) {
	if (!client_ || lost_ || width_ == 0) return;
	if (!SendPointerEvent(client_, std::clamp(x, 0, width_ - 1), std::clamp(y, 0, height_ - 1), buttons)) lost_ = true;
}

void Vnc::key(std::uint32_t keysym, bool down) {
	if (client_ && !lost_ && !SendKeyEvent(client_, keysym, down ? TRUE : FALSE)) lost_ = true;
}

void Vnc::clipboard(std::string_view utf8) {
	if (!client_ || lost_ || utf8.empty() || utf8.size() > std::size_t(MAX_CLIPBOARD)) return;
	std::string text = latin1_from_utf8(utf8);
	if (!SendClientCutText(client_, text.data(), int(text.size()))) lost_ = true;
}

std::string Vnc::last_error() { return error_text; }

}
