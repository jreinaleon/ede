// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "ics.h"

#include <algorithm>
#include <cerrno>
#include <charconv>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <sys/stat.h>
#include <unistd.h>

namespace cal {
namespace {

using namespace std::chrono;

// Safeguards, not settings
constexpr std::size_t kMaxFile = 16u * 1024 * 1024;
constexpr int kMaxInterval = 1000;

std::string upper(std::string s) {
	for (char &c : s)
		if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
	return s;
}

bool to_int(std::string_view s, int &v) {
	const auto [p, e] = std::from_chars(s.data(), s.data() + s.size(), v);
	return e == std::errc() && p == s.data() + s.size();
}

// Lines of the file with the folding of RFC 5545 undone
std::vector<std::string> unfold(const std::string &text) {
	std::vector<std::string> lines;
	std::size_t pos = 0;
	while (pos < text.size()) {
		std::size_t end = text.find('\n', pos);
		if (end == std::string::npos) end = text.size();
		std::string line = text.substr(pos, end - pos);
		pos = end + 1;
		if (!line.empty() && line.back() == '\r') line.pop_back();
		if (!line.empty() && (line[0] == ' ' || line[0] == '\t') && !lines.empty())
			lines.back() += line.substr(1);
		else if (!line.empty())
			lines.push_back(std::move(line));
	}
	return lines;
}

// Folds a line at 75 bytes without cutting a UTF-8 character
void fold(std::string &out, const std::string &line) {
	std::size_t pos = 0, width = 75;
	while (line.size() - pos > width) {
		std::size_t cut = pos + width;
		while (cut > pos + 1 && (static_cast<unsigned char>(line[cut]) & 0xC0) == 0x80) cut--;
		out.append(line, pos, cut - pos);
		out += "\r\n ";
		pos = cut;
		width = 74;
	}
	out.append(line, pos, std::string::npos);
	out += "\r\n";
}

struct Property {
	std::string name, params, value;
};

Property split(const std::string &line) {
	Property p;
	bool quoted = false;
	std::size_t i = 0, semi = std::string::npos;
	for (; i < line.size(); i++) {
		const char c = line[i];
		if (c == '"') quoted = !quoted;
		if (!quoted && c == ';' && semi == std::string::npos) semi = i;
		if (!quoted && c == ':') break;
	}
	const std::size_t name_end = semi == std::string::npos ? i : semi;
	p.name = upper(line.substr(0, name_end));
	if (semi != std::string::npos) p.params = line.substr(semi + 1, i - semi - 1);
	if (i < line.size()) p.value = line.substr(i + 1);
	return p;
}

std::string param(const Property &p, const char *name) {
	std::istringstream in(p.params);
	std::string item;
	while (std::getline(in, item, ';')) {
		const std::size_t eq = item.find('=');
		if (eq != std::string::npos && upper(item.substr(0, eq)) == name) {
			std::string v = item.substr(eq + 1);
			if (v.size() >= 2 && v.front() == '"' && v.back() == '"') v = v.substr(1, v.size() - 2);
			return v;
		}
	}
	return {};
}

std::string unescape(const std::string &s) {
	std::string out;
	for (std::size_t i = 0; i < s.size(); i++) {
		if (s[i] == '\\' && i + 1 < s.size()) {
			const char c = s[++i];
			out += (c == 'n' || c == 'N') ? '\n' : c;
		} else
			out += s[i];
	}
	return out;
}

std::string escape(const std::string &s) {
	std::string out;
	for (char c : s) {
		if (c == '\n') out += "\\n";
		else if (c == '\r') continue;
		else {
			if (c == '\\' || c == ';' || c == ',') out += '\\';
			out += c;
		}
	}
	return out;
}

struct Moment {
	Day day{};
	int min = 0;
	bool date_only = true;
};

// YYYYMMDD or YYYYMMDDTHHMMSS[Z]. UTC and named zones are converted to local time.
bool parse_moment(const std::string &v, const std::string &tzid, Moment &m) {
	int y, mo, d;
	if (v.size() < 8 || !to_int(std::string_view(v).substr(0, 4), y) || !to_int(std::string_view(v).substr(4, 2), mo) ||
	    !to_int(std::string_view(v).substr(6, 2), d))
		return false;
	const year_month_day ymd{year{y}, month{unsigned(mo)}, day{unsigned(d)}};
	if (!ymd.ok() || y < 1 || y > 9999) return false;
	m.day = sys_days{ymd};
	m.min = 0;
	m.date_only = true;
	if (v.size() == 8) return true;
	int h, mi;
	if (v.size() < 13 || v[8] != 'T' || !to_int(std::string_view(v).substr(9, 2), h) ||
	    !to_int(std::string_view(v).substr(11, 2), mi) || h < 0 || h > 23 || mi < 0 || mi > 59)
		return false;
	m.date_only = false;
	m.min = h * 60 + mi;
	const bool utc = v.back() == 'Z';
	if (!utc && tzid.empty()) return true;  // floating: local time already
	sys_seconds instant = m.day + hours{h} + minutes{mi};
	if (!utc) {
		try {
			instant = locate_zone(tzid)->to_sys(local_seconds{instant.time_since_epoch()}, choose::earliest);
		} catch (const std::exception &) {
			return true;  // unknown zone: keep the wall clock time
		}
	}
	const std::time_t t = instant.time_since_epoch().count();
	std::tm tm{};
	if (!localtime_r(&t, &tm)) return true;
	m.day = sys_days{year{tm.tm_year + 1900} / (tm.tm_mon + 1) / tm.tm_mday};
	m.min = tm.tm_hour * 60 + tm.tm_min;
	return true;
}

std::string stamp(Day d) {
	const year_month_day ymd{d};
	char buf[32];
	std::snprintf(buf, sizeof buf, "%04d%02u%02u", int(ymd.year()), unsigned(ymd.month()), unsigned(ymd.day()));
	return buf;
}

std::string stamp(Day d, int min) {
	char buf[32];
	std::snprintf(buf, sizeof buf, "T%02d%02d00", min / 60, min % 60);
	return stamp(d) + buf;
}

int weekday_index(Day d) { return int(weekday{d}.iso_encoding()) - 1; }

const char *const kDays[7] = {"MO", "TU", "WE", "TH", "FR", "SA", "SU"};

void parse_rule(Event &e, const std::string &value) {
	e.rrule = value;
	std::istringstream in(value);
	std::string item;
	bool other = false;
	while (std::getline(in, item, ';')) {
		const std::size_t eq = item.find('=');
		if (eq == std::string::npos) continue;
		const std::string k = upper(item.substr(0, eq)), v = upper(item.substr(eq + 1));
		if (k == "FREQ") {
			if (v == "DAILY") e.repeat = Repeat::Daily;
			else if (v == "WEEKLY") e.repeat = Repeat::Weekly;
			else if (v == "MONTHLY") e.repeat = Repeat::Monthly;
			else if (v == "YEARLY") e.repeat = Repeat::Yearly;
			else other = true;
		} else if (k == "INTERVAL") {
			if (!to_int(v, e.interval) || e.interval < 1 || e.interval > kMaxInterval) other = true;
		} else if (k == "COUNT") {
			if (!to_int(v, e.count) || e.count < 1) other = true;
		} else if (k == "UNTIL") {
			Moment m;
			if (parse_moment(v, "", m)) {
				e.has_until = true;
				e.until = m.day;
			} else
				other = true;
		} else if (k == "BYDAY") {
			std::istringstream list(v);
			std::string day;
			while (std::getline(list, day, ',')) {
				const auto *it = std::find_if(std::begin(kDays), std::end(kDays), [&](const char *n) { return day == n; });
				if (it == std::end(kDays)) other = true;
				else e.weekdays.insert(int(it - std::begin(kDays)));
			}
		} else if (k == "BYMONTHDAY" || k == "BYMONTH") {
			// harmless only when it repeats what the start date says
			int n = 0;
			const year_month_day ymd{e.start_day};
			if (!to_int(v, n) || unsigned(n) != (k == "BYMONTH" ? unsigned(ymd.month()) : unsigned(ymd.day()))) other = true;
		} else if (k != "WKST")
			other = true;
	}
	if (!e.weekdays.empty() && e.repeat != Repeat::Weekly) other = true;
	if (other || e.repeat == Repeat::None) e.repeat = Repeat::Other;
}

std::string make_rule(const Event &e) {
	if (e.repeat == Repeat::Other) return e.rrule;
	static const char *const freq[] = {"", "DAILY", "WEEKLY", "MONTHLY", "YEARLY"};
	std::string r = std::string("FREQ=") + freq[int(e.repeat)];
	if (e.interval > 1) r += ";INTERVAL=" + std::to_string(e.interval);
	if (e.count > 0) r += ";COUNT=" + std::to_string(e.count);
	else if (e.has_until) r += ";UNTIL=" + (e.all_day ? stamp(e.until) : stamp(e.until, 23 * 60 + 59));
	if (e.repeat == Repeat::Weekly && !e.weekdays.empty()) {
		r += ";BYDAY=";
		bool first = true;
		for (int d : e.weekdays) {
			if (!first) r += ',';
			r += kDays[d];
			first = false;
		}
	}
	return r;
}

bool build_event(const std::vector<std::string> &lines, Event &e) {
	Moment start, end;
	bool has_start = false, has_end = false;
	std::string rule, duration;
	std::vector<Property> exdates;
	int depth = 0;  // alarms and other components inside the event are kept as they are
	for (const std::string &line : lines) {
		const Property p = split(line);
		if (p.name == "BEGIN") depth++;
		if (depth > 0) {
			e.extra.push_back(line);
			if (p.name == "END") depth--;
			continue;
		}
		if (p.name == "UID") e.uid = p.value;
		else if (p.name == "SUMMARY") e.summary = unescape(p.value);
		else if (p.name == "LOCATION") e.location = unescape(p.value);
		else if (p.name == "DESCRIPTION") e.description = unescape(p.value);
		else if (p.name == "DTSTART") has_start = parse_moment(p.value, param(p, "TZID"), start);
		else if (p.name == "DTEND") has_end = parse_moment(p.value, param(p, "TZID"), end);
		else if (p.name == "DURATION") duration = p.value;
		else if (p.name == "RRULE") rule = p.value;
		else if (p.name == "EXDATE") exdates.push_back(p);
		else if (p.name != "DTSTAMP") e.extra.push_back(line);
	}
	if (!has_start) return false;
	e.all_day = start.date_only;
	e.start_day = start.day;
	e.start_min = start.min;
	e.end_day = start.day;
	e.end_min = start.min;
	if (has_end && !end.date_only == !start.date_only) {
		e.end_day = end.day;
		e.end_min = end.min;
		// the end of an all day event is exclusive
		if (e.all_day && e.end_day > e.start_day) e.end_day -= days{1};
	} else if (!duration.empty()) {
		// only PnW, PnD, and PTnHnM
		long total = 0, n = 0;
		for (char c : duration) {
			if (c >= '0' && c <= '9') n = std::min(n * 10 + (c - '0'), 100000L);
			else {
				if (c == 'W') total += n * 7 * 1440;
				else if (c == 'D') total += n * 1440;
				else if (c == 'H') total += n * 60;
				else if (c == 'M') total += n;
				n = 0;
			}
		}
		if (e.all_day) e.end_day = e.start_day + days{std::max(0L, total / 1440 - 1)};
		else {
			const long t = e.start_min + total;
			e.end_day = e.start_day + days{t / 1440};
			e.end_min = int(t % 1440);
		}
	}
	if (e.end_day < e.start_day) e.end_day = e.start_day;
	if (!e.all_day && e.end_day == e.start_day && e.end_min < e.start_min) e.end_min = e.start_min;
	if (!rule.empty()) parse_rule(e, rule);
	for (const Property &p : exdates) {
		std::istringstream list(p.value);
		std::string v;
		while (std::getline(list, v, ',')) {
			Moment m;
			if (parse_moment(v, param(p, "TZID"), m)) e.excluded.insert(m.day);
		}
	}
	return true;
}

}  // namespace

std::string new_uid() {
	std::random_device rd;
	std::mt19937_64 gen((std::uint64_t(rd()) << 32) ^ rd());
	char buf[48];
	std::snprintf(buf, sizeof buf, "%016llx@ede-calendar", static_cast<unsigned long long>(gen()));
	return buf;
}

std::string format_date(Day d) {
	const year_month_day ymd{d};
	char buf[32];
	std::snprintf(buf, sizeof buf, "%04d-%02u-%02u", int(ymd.year()), unsigned(ymd.month()), unsigned(ymd.day()));
	return buf;
}

bool parse_date(const std::string &s, Day &out) {
	int y = 0, m = 0, d = 0;
	char tail = 0;
	if (std::sscanf(s.c_str(), "%d-%d-%d%c", &y, &m, &d, &tail) != 3 || y < 1 || y > 9999) return false;
	const year_month_day ymd{year{y}, month{unsigned(m)}, day{unsigned(d)}};
	if (!ymd.ok()) return false;
	out = sys_days{ymd};
	return true;
}

std::string format_time(int minutes) {
	char buf[16];
	std::snprintf(buf, sizeof buf, "%02d:%02d", (minutes / 60) % 24, minutes % 60);
	return buf;
}

bool parse_time(const std::string &s, int &minutes) {
	int h = 0, m = 0;
	char tail = 0;
	if (std::sscanf(s.c_str(), "%d:%d%c", &h, &m, &tail) != 2 || h < 0 || h > 23 || m < 0 || m > 59) return false;
	minutes = h * 60 + m;
	return true;
}

bool Event::starts_on(Day d) const {
	if (d < start_day || excluded.count(d)) return false;
	if (repeat == Repeat::None || repeat == Repeat::Other) return d == start_day;
	if (has_until && d > until) return false;

	const year_month_day a{start_day}, b{d};
	long index = 0;  // number of the occurrence, from 0
	switch (repeat) {
	case Repeat::Daily: {
		const long n = (d - start_day).count();
		if (n % interval) return false;
		index = n / interval;
		break;
	}
	case Repeat::Weekly: {
		std::set<int> wd = weekdays;
		if (wd.empty()) wd.insert(weekday_index(start_day));
		if (!wd.count(weekday_index(d))) return false;
		const Day week0 = start_day - days{weekday_index(start_day)};
		const long weeks = ((d - days{weekday_index(d)}) - week0).count() / 7;
		if (weeks % interval) return false;
		if (count > 0) {  // occurrences before d
			const long per_week = long(wd.size());
			const long skipped = long(std::count_if(wd.begin(), wd.end(), [&](int w) { return w < weekday_index(start_day); }));
			index = weeks / interval * per_week +
			        long(std::count_if(wd.begin(), wd.end(), [&](int w) { return w < weekday_index(d); })) - skipped;
		}
		break;
	}
	case Repeat::Monthly: {
		const long months = (int(b.year()) - int(a.year())) * 12L + long(unsigned(b.month())) - long(unsigned(a.month()));
		if (b.day() != a.day() || months % interval) return false;
		if (count > 0)  // months without that day do not count
			for (long m = 0; m < months; m += interval) index += (a + std::chrono::months{m}).ok();
		break;
	}
	case Repeat::Yearly: {
		const long years = int(b.year()) - int(a.year());
		if (b.day() != a.day() || b.month() != a.month() || years % interval) return false;
		if (count > 0)
			for (long y = 0; y < years; y += interval) index += (a + std::chrono::years{y}).ok();
		break;
	}
	default: return false;
	}
	return count <= 0 || index < count;
}

bool Event::covers(Day d) const {
	// longest event looked back for, a safeguard
	const long span = std::min<long>((end_day - start_day).count(), 400);
	for (long back = 0; back <= span; back++)
		if (starts_on(d - days{back})) return true;
	return false;
}

bool Calendar::parse(const std::string &text) {
	const std::vector<std::string> lines = unfold(text);
	if (lines.empty() || upper(lines.front().substr(lines.front().find_first_not_of("\xEF\xBB\xBF"))) != "BEGIN:VCALENDAR")
		return false;
	std::vector<Event> ev;
	std::vector<std::string> head, other, block;
	int depth = 0;
	bool in_event = false;
	for (std::size_t i = 1; i < lines.size(); i++) {
		const Property p = split(lines[i]);
		if (depth == 0 && p.name == "END" && upper(p.value) == "VCALENDAR") break;
		if (depth == 0 && p.name == "BEGIN") {
			depth = 1;
			in_event = upper(p.value) == "VEVENT";
			block.clear();
			if (!in_event) other.push_back(lines[i]);
			continue;
		}
		if (depth == 0) {
			head.push_back(lines[i]);
			continue;
		}
		if (p.name == "BEGIN") depth++;
		else if (p.name == "END") depth--;
		if (!in_event) {
			other.push_back(lines[i]);
		} else if (depth == 0) {
			Event e;
			if (build_event(block, e)) {
				if (e.uid.empty()) e.uid = new_uid();
				ev.push_back(std::move(e));
			} else {  // not understood: keep it as it was
				other.push_back("BEGIN:VEVENT");
				other.insert(other.end(), block.begin(), block.end());
				other.push_back("END:VEVENT");
			}
		} else
			block.push_back(lines[i]);
	}
	events = std::move(ev);
	head_ = std::move(head);
	other_ = std::move(other);
	return true;
}

std::string Calendar::serialize() const {
	std::string out;
	fold(out, "BEGIN:VCALENDAR");
	if (head_.empty()) {
		fold(out, "VERSION:2.0");
		fold(out, "PRODID:-//EDE//ede-calendar//EN");
	}
	for (const auto &l : head_) fold(out, l);
	for (const auto &l : other_) fold(out, l);
	const std::time_t now = std::time(nullptr);
	std::tm tm{};
	gmtime_r(&now, &tm);
	char dtstamp[32];
	std::strftime(dtstamp, sizeof dtstamp, "%Y%m%dT%H%M%SZ", &tm);
	for (const Event &e : events) {
		fold(out, "BEGIN:VEVENT");
		fold(out, "UID:" + e.uid);
		fold(out, std::string("DTSTAMP:") + dtstamp);
		if (e.all_day) {
			fold(out, "DTSTART;VALUE=DATE:" + stamp(e.start_day));
			fold(out, "DTEND;VALUE=DATE:" + stamp(e.end_day + days{1}));
		} else {  // floating local time
			fold(out, "DTSTART:" + stamp(e.start_day, e.start_min));
			fold(out, "DTEND:" + stamp(e.end_day, e.end_min));
		}
		fold(out, "SUMMARY:" + escape(e.summary));
		if (!e.location.empty()) fold(out, "LOCATION:" + escape(e.location));
		if (!e.description.empty()) fold(out, "DESCRIPTION:" + escape(e.description));
		if (e.repeat != Repeat::None) fold(out, "RRULE:" + make_rule(e));
		for (Day d : e.excluded)
			fold(out, e.all_day ? "EXDATE;VALUE=DATE:" + stamp(d) : "EXDATE:" + stamp(d, e.start_min));
		for (const auto &l : e.extra) fold(out, l);
		fold(out, "END:VEVENT");
	}
	fold(out, "END:VCALENDAR");
	return out;
}

bool Calendar::load(const std::string &path, std::string &error) {
	std::error_code ec;
	if (!std::filesystem::exists(path, ec)) {
		events.clear();
		head_.clear();
		other_.clear();
		return true;
	}
	if (!std::filesystem::is_regular_file(path, ec) || std::filesystem::file_size(path, ec) > kMaxFile) {
		error = std::strerror(EFBIG);
		return false;
	}
	std::ifstream in(path, std::ios::binary);
	std::ostringstream text;
	text << in.rdbuf();
	if (!in) {
		error = std::strerror(errno);
		return false;
	}
	const std::string s = text.str();
	if (s.find_first_not_of(" \r\n\t") == std::string::npos) return true;
	if (!parse(s)) {
		error = "not an iCalendar file";
		return false;
	}
	return true;
}

bool Calendar::save(const std::string &path, std::string &error) const {
	namespace fs = std::filesystem;
	std::error_code ec;
	const fs::path target(path);
	if (target.has_parent_path()) fs::create_directories(target.parent_path(), ec);
	std::string tmp = path + ".XXXXXX";
	const int fd = mkstemp(tmp.data());
	if (fd < 0) {
		error = std::strerror(errno);
		return false;
	}
	const std::string text = serialize();
	bool ok = true;
	for (std::size_t done = 0; ok && done < text.size();) {
		const ssize_t n = write(fd, text.data() + done, text.size() - done);
		if (n < 0) ok = false;
		else done += std::size_t(n);
	}
	ok = ok && fsync(fd) == 0;
	const int saved = errno;
	ok = (close(fd) == 0) && ok;
	if (ok) ok = std::rename(tmp.c_str(), path.c_str()) == 0;
	if (!ok) {
		error = std::strerror(saved ? saved : errno);
		unlink(tmp.c_str());
	}
	return ok;
}

int Calendar::merge(const Calendar &other) {
	int n = 0;
	for (const Event &e : other.events) {
		auto it = std::find_if(events.begin(), events.end(), [&](const Event &x) { return x.uid == e.uid; });
		if (it == events.end()) events.push_back(e);
		else *it = e;
		n++;
	}
	return n;
}

std::vector<std::size_t> Calendar::on(Day d) const {
	std::vector<std::size_t> out;
	for (std::size_t i = 0; i < events.size(); i++)
		if (events[i].covers(d)) out.push_back(i);
	std::stable_sort(out.begin(), out.end(), [this](std::size_t a, std::size_t b) {
		const Event &x = events[a], &y = events[b];
		if (x.all_day != y.all_day) return x.all_day;
		return !x.all_day && x.start_min < y.start_min;
	});
	return out;
}

}  // namespace cal
