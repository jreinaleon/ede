// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "notes.h"

#include <edelib/Fold.h>

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <sstream>
#include <sys/stat.h>
#include <unistd.h>

namespace fs = std::filesystem;

namespace notes {
namespace {

constexpr std::size_t TITLE_CHARS = 60;

bool write_all(int fd, const std::string &data) {
	for (std::size_t done = 0; done < data.size();) {
		const ssize_t n = ::write(fd, data.data() + done, data.size() - done);
		if (n < 0 && errno == EINTR) continue;
		if (n < 0) return false;
		done += static_cast<std::size_t>(n);
	}
	return true;
}

}  // namespace

bool is_text(const std::string &s) {
	for (std::size_t i = 0; i < s.size();) {
		const auto c = static_cast<unsigned char>(s[i]);
		if (c == 0) return false;
		if (c < 0x80) {
			i++;
			continue;
		}
		const int n = (c >= 0xC2 && c <= 0xDF) ? 1 : (c >= 0xE0 && c <= 0xEF) ? 2 : (c >= 0xF0 && c <= 0xF4) ? 3 : 0;
		if (n == 0 || i + n >= s.size()) return false;
		char32_t cp = c & (0x3F >> n);
		for (int k = 1; k <= n; k++) {
			const auto d = static_cast<unsigned char>(s[i + k]);
			if ((d & 0xC0) != 0x80) return false;
			cp = (cp << 6) | (d & 0x3F);
		}
		if ((n == 2 && (cp < 0x800 || (cp >= 0xD800 && cp <= 0xDFFF))) || (n == 3 && (cp < 0x10000 || cp > 0x10FFFF)))
			return false;
		i += n + 1;
	}
	return true;
}

bool blank(const std::string &s) { return s.find_first_not_of(" \t\r\n") == std::string::npos; }

std::optional<std::string> read_text(const fs::path &file) {
	// no blocking on a pipe or a device left in the directory
	const int fd = open(file.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
	if (fd < 0) return std::nullopt;
	struct stat st{};
	std::string out;
	bool ok = fstat(fd, &st) == 0 && S_ISREG(st.st_mode);
	while (ok) {
		char buf[8192];
		const ssize_t n = ::read(fd, buf, sizeof buf);
		if (n == 0) break;
		if (n < 0 && errno == EINTR) continue;
		if (n < 0 || out.size() + n > MAX_SIZE) ok = false;
		else out.append(buf, static_cast<std::size_t>(n));
	}
	close(fd);
	if (!ok || !is_text(out)) return std::nullopt;
	return out;
}

std::string title(const std::string &text) {
	const auto from = text.find_first_not_of(" \t\r\n");
	if (from == std::string::npos) return "";
	const auto end = text.find_first_of("\r\n", from);
	std::string line = text.substr(from, end == std::string::npos ? end : end - from);
	std::replace(line.begin(), line.end(), '\t', ' ');
	line.erase(line.find_last_not_of(' ') + 1);
	std::size_t chars = 0;
	for (std::size_t i = 0; i < line.size(); i++) {
		if ((static_cast<unsigned char>(line[i]) & 0xC0) == 0x80) continue;
		if (chars++ == TITLE_CHARS) return line.substr(0, i) + "...";
	}
	return line;
}

bool matches(const std::string &text, const std::string &query) {
	const std::string folded = edelib::fold(text);
	std::istringstream words(edelib::fold(query));
	for (std::string w; words >> w;)
		if (folded.find(w) == std::string::npos) return false;
	return true;
}

std::optional<Note> Store::read(const std::string &id) const {
	const fs::path file = path(id);
	struct stat st{};
	if (stat(file.c_str(), &st) != 0) return std::nullopt;
	auto text = read_text(file);
	if (!text) return std::nullopt;
	return Note{id, std::move(*text), st.st_mtime};
}

std::vector<Note> Store::load(std::size_t *skipped) const {
	std::vector<Note> out;
	std::size_t left = 0;
	std::error_code ec;
	for (fs::directory_iterator it(dir_, ec), end; !ec && it != end; it.increment(ec)) {
		const fs::path &p = it->path();
		if (p.extension() != ".txt" || p.filename().string().starts_with(".")) continue;
		if (auto note = read(p.stem().string())) out.push_back(std::move(*note));
		else left++;
	}
	std::sort(out.begin(), out.end(), [](const Note &a, const Note &b) {
		return a.changed != b.changed ? a.changed > b.changed : a.id > b.id;
	});
	if (skipped) *skipped = left;
	return out;
}

std::string Store::new_id() const {
	const std::time_t now = std::time(nullptr);
	std::tm tm{};
	localtime_r(&now, &tm);
	char stamp[32];
	std::strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", &tm);
	std::string id = stamp;
	std::error_code ec;
	for (int n = 2; fs::exists(fs::symlink_status(path(id), ec)); n++) id = std::string(stamp) + "-" + std::to_string(n);
	return id;
}

bool Store::write(const std::string &id, const std::string &text, std::string &error) const {
	std::error_code ec;
	if (fs::create_directories(dir_, ec)) fs::permissions(dir_, fs::perms::owner_all, ec);
	std::string tmp = (dir_ / ".note.XXXXXX").string();
	const int fd = mkstemp(tmp.data());  // mode 0600
	if (fd < 0) {
		error = std::strerror(errno);
		return false;
	}
	bool ok = write_all(fd, text) && fsync(fd) == 0;
	int saved = errno;
	if (close(fd) != 0 && ok) {
		ok = false;
		saved = errno;
	}
	if (ok && std::rename(tmp.c_str(), path(id).c_str()) != 0) {
		ok = false;
		saved = errno;
	}
	if (!ok) {
		error = std::strerror(saved);
		unlink(tmp.c_str());
	}
	return ok;
}

bool Store::remove(const std::string &id, std::string &error) const {
	std::error_code ec;
	fs::remove(path(id), ec);
	if (ec) error = ec.message();
	return !ec;
}

Saved Store::save(Draft &draft, const std::string &text, std::string &error) const {
	if (draft.known ? text == *draft.known : blank(text)) return Saved::Unchanged;

	std::error_code ec;
	const bool there = draft.known && fs::exists(path(draft.id), ec);
	const auto disk = there ? read_text(path(draft.id)) : std::nullopt;
	// what somebody else wrote there is never overwritten or removed
	const bool foreign = there && (!disk || *disk != *draft.known) && (!disk || *disk != text);

	if (blank(text)) {
		if (!foreign && !remove(draft.id, error)) return Saved::Failed;
		if (foreign) draft.id = new_id();
		draft.known.reset();
		return Saved::Removed;
	}
	const std::string id = foreign ? new_id() : draft.id;
	if (!write(id, text, error)) return Saved::Failed;
	draft.id = id;
	draft.known = text;
	return foreign ? Saved::Copied : Saved::Written;
}

}  // namespace notes
