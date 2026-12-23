// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "proc.h"

#include <algorithm>
#include <cerrno>
#include <charconv>
#include <cstdio>
#include <fcntl.h>
#include <filesystem>
#include <sys/stat.h>
#include <unistd.h>

namespace sysmon {

namespace {

namespace fs = std::filesystem;

// the next line, without its end; false when there is no more text
bool next_line(std::string_view &text, std::string_view &line) {
	if (text.empty()) return false;
	const auto end = text.find('\n');
	line = text.substr(0, end);
	text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
	return true;
}

// the next word separated by spaces or tabs
std::string_view next_word(std::string_view &line) {
	const auto begin = line.find_first_not_of(" \t");
	if (begin == std::string_view::npos) {
		line = {};
		return {};
	}
	line.remove_prefix(begin);
	const auto end = std::min(line.find_first_of(" \t"), line.size());
	const std::string_view word = line.substr(0, end);
	line.remove_prefix(end);
	return word;
}

template <typename T> T number(std::string_view word) {
	T value = 0;
	std::from_chars(word.data(), word.data() + word.size(), value);
	return value;
}

// /proc/mounts writes spaces and the like as \040
std::string unescape(std::string_view word) {
	std::string out;
	for (std::size_t i = 0; i < word.size(); i++) {
		if (word[i] == '\\' && i + 3 < word.size()) {
			int value = 0;
			const char *first = word.data() + i + 1;
			if (std::from_chars(first, first + 3, value, 8).ptr == first + 3) {
				out += static_cast<char>(value);
				i += 3;
				continue;
			}
		}
		out += word[i];
	}
	return out;
}

}  // namespace

std::string read_file(const std::string &path, std::size_t limit) {
	std::string out;
	const int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
	if (fd < 0) return out;
	char buffer[4096];
	while (out.size() < limit) {  // files of /proc say they are empty: read until the end
		const ssize_t n = read(fd, buffer, std::min(sizeof(buffer), limit - out.size()));
		if (n < 0 && errno == EINTR) continue;
		if (n <= 0) break;
		out.append(buffer, static_cast<std::size_t>(n));
	}
	close(fd);
	return out;
}

std::vector<CpuTimes> parse_stat(std::string_view text) {
	std::vector<CpuTimes> out;
	std::string_view line;
	while (next_line(text, line)) {
		if (!line.starts_with("cpu")) continue;
		next_word(line);
		CpuTimes cpu;
		// user nice system idle iowait irq softirq steal; guest time is already inside user
		for (int i = 0; i < 8; i++) {
			const auto value = number<std::uint64_t>(next_word(line));
			cpu.total += value;
			if (i == 3 || i == 4) cpu.idle += value;
		}
		out.push_back(cpu);
	}
	return out;
}

Memory parse_meminfo(std::string_view text) {
	Memory out;
	std::string_view line;
	while (next_line(text, line)) {
		const std::string_view key = next_word(line);
		const std::uint64_t value = number<std::uint64_t>(next_word(line)) * 1024;
		if (key == "MemTotal:") out.total = value;
		else if (key == "MemAvailable:") out.available = value;
		else if (key == "SwapTotal:") out.swap_total = value;
		else if (key == "SwapFree:") out.swap_free = value;
	}
	return out;
}

std::vector<Counter> parse_net_dev(std::string_view text) {
	std::vector<Counter> out;
	std::string_view line;
	while (next_line(text, line)) {
		const auto colon = line.find(':');
		if (colon == std::string_view::npos) continue;  // the two lines of titles
		std::string_view head = line.substr(0, colon), rest = line.substr(colon + 1);
		const std::string_view name = next_word(head);
		if (name.empty() || name == "lo") continue;
		Counter c{std::string(name)};
		c.in = number<std::uint64_t>(next_word(rest));
		for (int i = 0; i < 7; i++) next_word(rest);
		c.out = number<std::uint64_t>(next_word(rest));
		out.push_back(std::move(c));
	}
	return out;
}

std::vector<Counter> parse_diskstats(std::string_view text) {
	std::vector<Counter> out;
	std::string_view line;
	while (next_line(text, line)) {
		next_word(line);  // major
		next_word(line);  // minor
		const std::string_view name = next_word(line);
		if (name.empty()) continue;
		std::uint64_t field[7] = {};
		for (auto &f : field) f = number<std::uint64_t>(next_word(line));
		// sectors of 512 bytes, whatever the disk uses
		out.push_back({std::string(name), field[2] * 512, field[6] * 512});
	}
	return out;
}

std::vector<Mount> parse_mounts(std::string_view text) {
	std::vector<Mount> out;
	std::string_view line;
	while (next_line(text, line)) {
		const std::string_view device = next_word(line), dir = next_word(line), type = next_word(line);
		if (type.empty()) continue;
		out.push_back({unescape(device), unescape(dir), std::string(type)});
	}
	return out;
}

bool parse_pid_stat(std::string_view text, long page_size, Process &out) {
	// "pid (name) state ...": the name may hold spaces and parentheses
	const auto open_at = text.find('(');
	const auto close_at = text.rfind(')');
	if (open_at == std::string_view::npos || close_at == std::string_view::npos || close_at < open_at) return false;
	std::string_view head = text.substr(0, open_at), rest = text.substr(close_at + 1);
	out.pid = number<int>(next_word(head));
	out.name = text.substr(open_at + 1, close_at - open_at - 1);
	std::string_view field[22];  // fields 3 to 24 of proc(5)
	for (auto &f : field) f = next_word(rest);
	if (out.pid <= 0 || field[21].empty()) return false;
	out.state = field[0][0];
	out.ticks = number<std::uint64_t>(field[11]) + number<std::uint64_t>(field[12]);
	out.nice = number<int>(field[16]);
	out.threads = number<long>(field[17]);
	out.started = number<std::uint64_t>(field[19]);
	out.memory = number<std::uint64_t>(field[21]) * static_cast<std::uint64_t>(page_size);
	return true;
}

bool read_process(const std::string &root, int pid, Process &out) {
	const std::string dir = root + "/" + std::to_string(pid);
	if (!parse_pid_stat(read_file(dir + "/stat"), sysconf(_SC_PAGESIZE), out)) return false;
	struct stat info;
	if (stat(dir.c_str(), &info) != 0) return false;
	out.uid = info.st_uid;
	out.command = read_file(dir + "/cmdline", 4096);
	while (!out.command.empty() && out.command.back() == '\0') out.command.pop_back();
	for (char &c : out.command)
		if (static_cast<unsigned char>(c) < ' ') c = ' ';
	return true;
}

std::vector<Process> list_processes(const std::string &root) {
	std::vector<Process> out;
	std::error_code ec;
	// increment(ec): processes end while the folder is read
	for (fs::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec)) {
		const std::string name = it->path().filename().string();
		if (name.empty() || name.find_first_not_of("0123456789") != std::string::npos) continue;
		Process p;
		if (read_process(root, number<int>(name), p)) out.push_back(std::move(p));
	}
	return out;
}

std::vector<Counter> whole_disks(const std::vector<Counter> &counters, const std::string &block_dir) {
	std::vector<Counter> out;
	for (const Counter &c : counters) {
		std::string name = c.name;
		std::replace(name.begin(), name.end(), '/', '!');  // as sysfs writes it
		std::error_code ec;
		if (fs::exists(block_dir + "/" + name + "/device", ec)) out.push_back(c);
	}
	return out;
}

double busy_percent(const CpuTimes &before, const CpuTimes &now) {
	if (now.total <= before.total) return 0;
	const double total = static_cast<double>(now.total - before.total);
	const double idle = now.idle > before.idle ? static_cast<double>(now.idle - before.idle) : 0;
	return std::clamp(100.0 * (total - idle) / total, 0.0, 100.0);
}

double process_percent(std::uint64_t ticks_before, std::uint64_t ticks_now, double seconds,
                       long ticks_per_second, int processors) {
	if (ticks_now <= ticks_before || seconds <= 0 || ticks_per_second <= 0 || processors <= 0) return 0;
	const double used = static_cast<double>(ticks_now - ticks_before) / static_cast<double>(ticks_per_second);
	return std::clamp(100.0 * used / (seconds * processors), 0.0, 100.0);
}

double rate(std::uint64_t before, std::uint64_t now, double seconds) {
	if (now < before || seconds <= 0) return 0;
	return static_cast<double>(now - before) / seconds;
}

std::string format_size(double bytes) {
	static constexpr const char *UNIT[] = {"B", "KiB", "MiB", "GiB", "TiB", "PiB"};
	int unit = 0;
	while (bytes >= 1024 && unit < 5) {
		bytes /= 1024;
		unit++;
	}
	char text[32];
	std::snprintf(text, sizeof(text), unit == 0 ? "%.0f %s" : "%.1f %s", bytes, UNIT[unit]);
	return text;
}

}  // namespace sysmon
