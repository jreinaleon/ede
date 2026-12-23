// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "alarms.h"

#include <edelib/Handle.h>
#include <algorithm>
#include <cerrno>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <filesystem>
#include <format>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

namespace alarms {
namespace {

// Safeguard: a bigger file is not ours
constexpr std::size_t MAX_FILE = 256 * 1024;

std::vector<std::string_view> fields(std::string_view line, std::size_t count) {
	std::vector<std::string_view> out;
	while (out.size() + 1 < count) {
		const std::size_t tab = line.find('\t');
		if (tab == std::string_view::npos) return {};
		out.push_back(line.substr(0, tab));
		line.remove_prefix(tab + 1);
	}
	out.push_back(line);
	return out;
}

bool number(std::string_view text, long long &out) {
	const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), out);
	return error == std::errc() && end == text.data() + text.size() && out >= 0;
}

bool numbers(const std::vector<std::string_view> &f, long long *out, int count) {
	for (int i = 0; i < count; i++)
		if (!number(f[i + 1], out[i])) return false;
	return true;
}

// length of the UTF-8 character at the start of `s`, 0 if it is not one
std::size_t utf8_length(std::string_view s) {
	const unsigned char c = static_cast<unsigned char>(s[0]);
	const std::size_t n = c < 0x80 ? 1 : (c >= 0xc2 && c < 0xe0) ? 2 : (c >= 0xe0 && c < 0xf0) ? 3 : (c >= 0xf0 && c < 0xf5) ? 4 : 0;
	if (n == 0 || n > s.size()) return 0;
	for (std::size_t i = 1; i < n; i++)
		if ((static_cast<unsigned char>(s[i]) & 0xc0) != 0x80) return 0;
	return n;
}

bool read_file(const std::string &path, std::string &text) {
	const edelib::UniqueFd fd(open(path.c_str(), O_RDONLY | O_CLOEXEC));
	if (!fd) return errno == ENOENT;
	char buffer[4096];
	ssize_t n;
	while ((n = read(fd.get(), buffer, sizeof(buffer))) > 0 && text.size() <= MAX_FILE) text.append(buffer, std::size_t(n));
	return n == 0;
}

bool write_file(const std::string &path, const std::string &text) {
	std::string temporary = path + ".XXXXXX";
	edelib::UniqueFd fd(mkostemp(temporary.data(), O_CLOEXEC));
	if (!fd) return false;
	bool ok = write(fd.get(), text.data(), text.size()) == ssize_t(text.size());
	ok = fsync(fd.get()) == 0 && ok;
	ok = close(fd.release()) == 0 && ok;
	ok = ok && std::rename(temporary.c_str(), path.c_str()) == 0;
	if (!ok) unlink(temporary.c_str());
	return ok;
}

}

int Timer::left(std::time_t now) const {
	if (running()) return int(std::clamp<std::time_t>(end - now, 0, MAX_DURATION));
	return paused() ? remaining : duration;
}

void Timer::start(std::time_t now) {
	if (running()) return;
	end = now + left(now);
	remaining = 0;
}

void Timer::pause(std::time_t now) {
	if (!running()) return;
	remaining = std::max(left(now), 1);
	end = 0;
}

Alarm *Book::alarm(unsigned id) {
	const auto it = std::ranges::find(alarms, id, &Alarm::id);
	return it == alarms.end() ? nullptr : &*it;
}

Timer *Book::timer(unsigned id) {
	const auto it = std::ranges::find(timers, id, &Timer::id);
	return it == timers.end() ? nullptr : &*it;
}

void Book::remove_alarm(unsigned id) {
	std::erase_if(alarms, [id](const Alarm &a) { return a.id == id; });
}

void Book::remove_timer(unsigned id) {
	std::erase_if(timers, [id](const Timer &t) { return t.id == id; });
}

std::string clean_label(std::string_view text) {
	std::string out;
	while (!text.empty()) {
		std::size_t n = utf8_length(text);
		const bool bad = n == 0;
		if (bad) n = 1;
		const bool control = n == 1 && (static_cast<unsigned char>(text[0]) < 0x20 || text[0] == 0x7f);
		const std::string_view piece = bad ? "?" : control ? " " : text.substr(0, n);
		if (out.size() + piece.size() > MAX_LABEL) break;
		out += piece;
		text.remove_prefix(n);
	}
	return out;
}

Book parse(std::string_view text) {
	Book book;
	while (!text.empty()) {
		const std::size_t end = text.find('\n');
		const std::string_view line = text.substr(0, end);
		text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);

		long long v[7];
		if (line.starts_with("snooze\t")) {
			if (number(line.substr(7), v[0])) book.snooze_minutes = int(std::clamp<long long>(v[0], 1, MAX_SNOOZE));
		} else if (line.starts_with("alarm\t")) {
			const auto f = fields(line, 9);
			if (f.empty() || !numbers(f, v, 7) || v[0] == 0 || v[0] > 1000000000 || v[2] > 23 || v[3] > 59) continue;
			if (book.alarms.size() >= MAX_ITEMS || book.alarm(unsigned(v[0]))) continue;
			book.alarms.push_back({unsigned(v[0]), v[1] != 0, int(v[2]), int(v[3]), unsigned(v[4]) & ALL_DAYS,
			                       std::time_t(v[5]), std::time_t(v[6]), clean_label(f[8])});
		} else if (line.starts_with("timer\t")) {
			const auto f = fields(line, 6);
			if (f.empty() || !numbers(f, v, 4) || v[0] == 0 || v[0] > 1000000000 || v[1] == 0) continue;
			if (book.timers.size() >= MAX_ITEMS || book.timer(unsigned(v[0]))) continue;
			const int duration = int(std::min<long long>(v[1], MAX_DURATION));
			book.timers.push_back({unsigned(v[0]), duration, std::time_t(v[2]),
			                       int(std::min<long long>(v[3], duration)), clean_label(f[5])});
		}
	}
	for (const Alarm &a : book.alarms) book.next_id = std::max(book.next_id, a.id + 1);
	for (const Timer &t : book.timers) book.next_id = std::max(book.next_id, t.id + 1);
	return book;
}

std::string serialize(const Book &book) {
	std::string out = std::format("snooze\t{}\n", book.snooze_minutes);
	for (const Alarm &a : book.alarms)
		out += std::format("alarm\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\n", a.id, int(a.enabled), a.hour, a.minute, a.days,
		                   static_cast<long long>(a.next), static_cast<long long>(a.snooze), clean_label(a.label));
	for (const Timer &t : book.timers)
		out += std::format("timer\t{}\t{}\t{}\t{}\t{}\n", t.id, t.duration, static_cast<long long>(t.end),
		                   t.remaining, clean_label(t.label));
	return out;
}

std::time_t next_occurrence(int hour, int minute, unsigned days, std::time_t after) {
	std::tm now{};
	localtime_r(&after, &now);
	// 8 days: today's time may have passed and today may be the only day
	for (int offset = 0; offset <= 8; offset++) {
		std::tm day{};
		day.tm_year = now.tm_year;
		day.tm_mon = now.tm_mon;
		day.tm_mday = now.tm_mday + offset;
		day.tm_hour = hour;
		day.tm_min = minute;
		day.tm_isdst = -1;
		const std::time_t when = std::mktime(&day);  // also normalizes the date
		if (when == std::time_t(-1) || when <= after) continue;
		if (days == 0 || (days & (1u << day.tm_wday))) return when;
	}
	return 0;
}

void set_enabled(Alarm &alarm, bool enabled, std::time_t now) {
	alarm.enabled = enabled;
	alarm.snooze = 0;
	alarm.next = enabled ? next_occurrence(alarm.hour, alarm.minute, alarm.days, now) : 0;
}

void snooze(Alarm &alarm, int minutes, std::time_t now) {
	alarm.snooze = now + std::clamp(minutes, 1, MAX_SNOOZE) * 60;
}

std::vector<Due> advance(Book &book, std::time_t now) {
	std::vector<Due> due;
	for (Alarm &a : book.alarms) {
		if (a.snooze != 0 && now >= a.snooze) {
			due.push_back({false, a.id, a.snooze, now - a.snooze > LATE});
			a.snooze = 0;
		}
		if (!a.enabled) continue;
		if (a.next != 0 && now >= a.next) {
			due.push_back({false, a.id, a.next, now - a.next > LATE});
			if (a.days == 0) {
				a.enabled = false;
				a.next = 0;
				continue;
			}
		}
		// The next time from now: the same as before unless it has just rung, or the clock or
		// the time zone changed
		a.next = next_occurrence(a.hour, a.minute, a.days, now);
	}
	for (Timer &t : book.timers) {
		if (!t.running() || now < t.end) continue;
		due.push_back({true, t.id, t.end, now - t.end > LATE});
		t.reset();
	}
	return due;
}

std::time_t earliest(const Book &book) {
	std::time_t first = 0;
	const auto take = [&first](std::time_t t) {
		if (t != 0 && (first == 0 || t < first)) first = t;
	};
	for (const Alarm &a : book.alarms) {
		if (a.enabled) take(a.next);
		take(a.snooze);
	}
	for (const Timer &t : book.timers) take(t.end);
	return first;
}

std::string format_duration(int seconds) {
	seconds = std::max(seconds, 0);
	const int h = seconds / 3600, m = seconds / 60 % 60, s = seconds % 60;
	return h ? std::format("{}:{:02}:{:02}", h, m, s) : std::format("{:02}:{:02}", m, s);
}

std::string book_path(const std::string &home, const std::string &config_home) {
	const std::string base = config_home.starts_with('/') ? config_home : home + "/.config";
	return base + "/ede-alarms/alarms";
}

Book load(const std::string &path) {
	std::string text;
	if (!read_file(path, text)) return {};
	return parse(text);
}

bool update(const std::string &path, const std::function<void(Book &)> &change) {
	std::error_code error;
	std::filesystem::create_directories(std::filesystem::path(path).parent_path(), error);
	// closing it releases the lock
	const edelib::UniqueFd lock(open((path + ".lock").c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600));
	if (!lock) return false;
	while (flock(lock.get(), LOCK_EX) != 0)
		if (errno != EINTR) return false;

	std::string text;
	bool ok = read_file(path, text);
	if (ok) {
		Book book = parse(text);
		change(book);
		const std::string result = serialize(book);
		if (result != text) ok = write_file(path, result);
	}
	return ok;
}

}
