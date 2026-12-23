// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "info.h"

#include <algorithm>
#include <cerrno>
#include <charconv>
#include <chrono>
#include <csignal>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

#include <arpa/inet.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netdb.h>
#include <poll.h>
#include <spawn.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

namespace sysinfo {
namespace {

// more than any of these files or programs says
constexpr std::size_t LIMIT = 1 << 20;

std::string_view trim(std::string_view s) {
	const auto first = s.find_first_not_of(" \t\r\n");
	if (first == std::string_view::npos) return {};
	return s.substr(first, s.find_last_not_of(" \t\r\n") - first + 1);
}

std::vector<std::string_view> lines(std::string_view text) {
	std::vector<std::string_view> out;
	while (!text.empty()) {
		const auto end = text.find('\n');
		out.push_back(text.substr(0, end));
		if (end == std::string_view::npos) break;
		text.remove_prefix(end + 1);
	}
	return out;
}

// "key : value"
std::optional<std::pair<std::string_view, std::string_view>> field(std::string_view line) {
	const auto colon = line.find(':');
	if (colon == std::string_view::npos) return std::nullopt;
	return std::pair{trim(line.substr(0, colon)), trim(line.substr(colon + 1))};
}

std::uint64_t number(std::string_view s) {
	s = trim(s);
	std::uint64_t n = 0;
	std::from_chars(s.data(), s.data() + s.size(), n);
	return n;
}

// the length of the UTF-8 sequence that starts s, 0 if it is not one
std::size_t utf8_length(std::string_view s) {
	const auto byte = [&s](std::size_t i) { return static_cast<unsigned char>(s[i]); };
	const unsigned char c = byte(0);
	const std::size_t n = c < 0x80 ? 1 : (c & 0xe0) == 0xc0 && c >= 0xc2 ? 2 : (c & 0xf0) == 0xe0 ? 3
	                      : (c & 0xf8) == 0xf0 && c <= 0xf4 ? 4 : 0;
	if (n == 0 || n > s.size()) return 0;
	for (std::size_t i = 1; i < n; i++)
		if ((byte(i) & 0xc0) != 0x80) return 0;
	if ((c == 0xe0 && byte(1) < 0xa0) || (c == 0xed && byte(1) > 0x9f) || (c == 0xf0 && byte(1) < 0x90) ||
	    (c == 0xf4 && byte(1) > 0x8f))
		return 0;
	return n;
}

// "Intel Corporation [8086]" without the number
std::string without_id(std::string_view s) {
	if (s.ends_with(']')) {
		const auto open = s.rfind(" [");
		if (open != std::string_view::npos) s = s.substr(0, open);
	}
	return printable(s);
}

}  // namespace

std::string printable(std::string_view text) {
	std::string out;
	while (!text.empty()) {
		std::size_t n = utf8_length(text);
		if (n == 0) {
			out += '?';
			n = 1;
		} else if (n == 1 && (static_cast<unsigned char>(text[0]) < 0x20 || text[0] == 0x7f))
			out += ' ';
		else
			out += text.substr(0, n);
		text.remove_prefix(n);
	}
	return std::string(trim(out));
}

std::string read_file(const std::string &path) {
	std::ifstream in(path, std::ios::binary);
	std::string out;
	char block[4096];
	while (in && out.size() < LIMIT) {
		in.read(block, sizeof(block));
		out.append(block, static_cast<std::size_t>(in.gcount()));
	}
	return out;
}

std::map<std::string, std::string> parse_os_release(std::string_view text) {
	std::map<std::string, std::string> out;
	for (auto line : lines(text)) {
		line = trim(line);
		const auto equals = line.find('=');
		if (line.starts_with('#') || equals == std::string_view::npos) continue;
		std::string_view value = line.substr(equals + 1);
		const bool quoted = value.size() >= 2 && (value[0] == '"' || value[0] == '\'') && value.back() == value[0];
		const bool escapes = !quoted || value[0] == '"';
		if (quoted) value = value.substr(1, value.size() - 2);
		std::string plain;
		for (std::size_t i = 0; i < value.size(); i++) {
			if (escapes && value[i] == '\\' && i + 1 < value.size()) i++;
			plain += value[i];
		}
		out[std::string(line.substr(0, equals))] = printable(plain);
	}
	return out;
}

Cpu parse_cpuinfo(std::string_view text) {
	Cpu cpu;
	std::set<std::pair<std::uint64_t, std::uint64_t>> cores;  // package, core
	std::uint64_t package = 0;
	for (auto line : lines(text)) {
		const auto f = field(line);
		if (!f) continue;
		const auto [name, value] = *f;
		if (name == "processor") cpu.threads++;
		else if (name == "model name" && cpu.model.empty()) cpu.model = printable(value);
		else if (name == "physical id") package = number(value);
		else if (name == "core id") cores.insert({package, number(value)});
		else if (name == "flags" && !cpu.virtual_machine) {
			const std::string padded = " " + std::string(value) + " ";
			cpu.virtual_machine = padded.find(" hypervisor ") != std::string::npos;
		}
	}
	cpu.cores = static_cast<int>(cores.size());
	return cpu;
}

std::map<std::string, std::uint64_t> parse_meminfo(std::string_view text) {
	std::map<std::string, std::uint64_t> out;
	for (auto line : lines(text))
		if (const auto f = field(line)) out[std::string(f->first)] = number(f->second) * 1024;
	return out;
}

std::uint64_t parse_number(std::string_view text) { return number(text); }

std::vector<PciDevice> parse_lspci(std::string_view text) {
	std::vector<PciDevice> out;
	PciDevice device;
	const auto push = [&] {
		if (!device.name.empty() || !device.vendor.empty()) out.push_back(device);
		device = {};
	};
	for (auto line : lines(text)) {
		if (trim(line).empty()) {
			push();
			continue;
		}
		const auto colon = line.find(':');
		if (colon == std::string_view::npos) continue;
		const auto name = line.substr(0, colon);
		const auto value = trim(line.substr(colon + 1));
		if (name == "Class") {
			// "VGA compatible controller [0300]": 03 is a display controller
			const auto open = value.rfind('[');
			device.graphics = open != std::string_view::npos && value.substr(open + 1).starts_with("03");
			device.kind = without_id(value);
		} else if (name == "Vendor") device.vendor = without_id(value);
		else if (name == "Device") device.name = without_id(value);
		else if (name == "Driver") device.driver = printable(value);
	}
	push();
	return out;
}

std::vector<UsbDevice> parse_lsusb(std::string_view text) {
	std::vector<UsbDevice> out;
	for (auto line : lines(text)) {
		// "Bus 001 Device 002: ID 8087:0024 Intel Corp. Hub"
		const auto at = line.find(": ID ");
		if (!line.starts_with("Bus ") || at == std::string_view::npos) continue;
		const auto rest = line.substr(at + 5);
		const auto space = rest.find(' ');
		UsbDevice device;
		device.id = printable(rest.substr(0, space));
		if (space != std::string_view::npos) device.name = printable(rest.substr(space + 1));
		if (device.id.starts_with("1d6b:")) continue;
		out.push_back(device);
	}
	return out;
}

std::vector<Disk> read_disks(const std::string &sys_block) {
	namespace fs = std::filesystem;
	std::vector<Disk> out;
	std::error_code error;
	for (fs::directory_iterator it(sys_block, error), end; !error && it != end; it.increment(error)) {
		const std::string dir = it->path().string();
		std::error_code ignored;
		// loop, ram, dm and md devices have no "device": they are not disks
		if (!fs::exists(dir + "/device", ignored)) continue;
		Disk disk;
		disk.name = printable(it->path().filename().string());
		disk.size = number(read_file(dir + "/size")) * 512;  // always sectors of 512 here
		if (disk.size == 0) continue;                        // a drive with nothing in it
		disk.model = printable(read_file(dir + "/device/model"));
		disk.rotational = number(read_file(dir + "/queue/rotational")) != 0;
		disk.removable = number(read_file(dir + "/removable")) != 0;
		out.push_back(disk);
	}
	std::sort(out.begin(), out.end(), [](const Disk &a, const Disk &b) { return a.name < b.name; });
	return out;
}

std::vector<Mount> parse_mounts(std::string_view text) {
	// a space is written \040
	const auto plain = [](std::string_view s) {
		std::string out;
		for (std::size_t i = 0; i < s.size(); i++) {
			if (s[i] == '\\' && i + 3 < s.size() && s[i + 1] >= '0' && s[i + 1] <= '3') {
				out += static_cast<char>((s[i + 1] - '0') * 64 + (s[i + 2] - '0') * 8 + (s[i + 3] - '0'));
				i += 3;
			} else
				out += s[i];
		}
		return out;
	};
	std::vector<Mount> out;
	std::set<std::string> seen;
	for (auto line : lines(text)) {
		std::istringstream in{std::string(line)};
		std::string source, point, type;
		if (!(in >> source >> point >> type)) continue;
		// network and in-memory filesystems are not asked: a dead server would stop the window
		if (!source.starts_with("/dev/") || type == "squashfs" || type.starts_with("fuse")) continue;
		if (!seen.insert(source).second) continue;
		out.push_back({plain(source), plain(point), type});
	}
	return out;
}

std::optional<Usage> usage(const std::string &point) {
	struct statvfs s;
	if (statvfs(point.c_str(), &s) != 0 || s.f_blocks == 0) return std::nullopt;
	const auto unit = static_cast<std::uint64_t>(s.f_frsize);
	return Usage{s.f_blocks * unit, (s.f_blocks - s.f_bfree) * unit};
}

std::vector<Interface> read_interfaces() {
	std::map<std::string, Interface> found;
	struct ifaddrs *all = nullptr;
	if (getifaddrs(&all) != 0) return {};
	for (const auto *a = all; a; a = a->ifa_next) {
		if (a->ifa_flags & IFF_LOOPBACK) continue;
		Interface &i = found[a->ifa_name];
		i.name = printable(a->ifa_name);
		i.up = (a->ifa_flags & IFF_UP) && (a->ifa_flags & IFF_RUNNING);
		if (!a->ifa_addr) continue;
		const int family = a->ifa_addr->sa_family;
		if (family != AF_INET && family != AF_INET6) continue;
		char host[NI_MAXHOST];
		const socklen_t size = family == AF_INET ? sizeof(sockaddr_in) : sizeof(sockaddr_in6);
		if (getnameinfo(a->ifa_addr, size, host, sizeof(host), nullptr, 0, NI_NUMERICHOST) == 0)
			i.addresses.emplace_back(host);
	}
	freeifaddrs(all);
	std::vector<Interface> out;
	for (auto &[name, i] : found) {
		i.mac = printable(read_file("/sys/class/net/" + name + "/address"));
		if (i.mac == "00:00:00:00:00:00") i.mac.clear();
		out.push_back(i);
	}
	return out;
}

Run run_tool(const std::vector<std::string> &args, int timeout_ms, std::string &out) {
	out.clear();
	int pipe_fd[2];
	if (args.empty() || pipe2(pipe_fd, O_CLOEXEC) != 0) return Run::failed;

	std::vector<std::string> variables;
	for (char **e = environ; *e; e++)
		if (std::strncmp(*e, "LC_ALL=", 7) != 0) variables.emplace_back(*e);
	variables.emplace_back("LC_ALL=C");
	std::vector<char *> argv, envp;
	for (const auto &a : args) argv.push_back(const_cast<char *>(a.c_str()));
	for (auto &v : variables) envp.push_back(v.data());
	argv.push_back(nullptr);
	envp.push_back(nullptr);

	posix_spawn_file_actions_t actions;
	posix_spawn_file_actions_init(&actions);
	posix_spawn_file_actions_addopen(&actions, 0, "/dev/null", O_RDONLY, 0);
	posix_spawn_file_actions_adddup2(&actions, pipe_fd[1], 1);
	posix_spawn_file_actions_addopen(&actions, 2, "/dev/null", O_WRONLY, 0);
	pid_t pid = -1;
	const int error = posix_spawnp(&pid, argv[0], &actions, nullptr, argv.data(), envp.data());
	posix_spawn_file_actions_destroy(&actions);
	close(pipe_fd[1]);
	if (error != 0) {
		close(pipe_fd[0]);
		return error == ENOENT ? Run::missing : Run::failed;
	}

	const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
	bool complete = false;
	while (out.size() < LIMIT) {
		const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(end - std::chrono::steady_clock::now());
		if (left.count() <= 0) break;
		struct pollfd p{pipe_fd[0], POLLIN, 0};
		const int ready = poll(&p, 1, static_cast<int>(left.count()));
		if (ready < 0 && errno == EINTR) continue;
		if (ready <= 0) break;
		char block[4096];
		const ssize_t n = read(pipe_fd[0], block, sizeof(block));
		if (n < 0 && errno == EINTR) continue;
		if (n <= 0) {
			complete = n == 0;
			break;
		}
		out.append(block, static_cast<std::size_t>(n));
	}
	close(pipe_fd[0]);
	// it may still run with its output closed, or be stuck on a device
	int status = 0;
	while (waitpid(pid, &status, WNOHANG) == 0) {
		if (!complete || std::chrono::steady_clock::now() >= end) {
			kill(pid, SIGKILL);
			waitpid(pid, &status, 0);
			return Run::failed;
		}
		usleep(5000);
	}
	// lsusb and lspci may end with an error after saying what they could
	return complete && (!out.empty() || (WIFEXITED(status) && WEXITSTATUS(status) == 0)) ? Run::ok : Run::failed;
}

std::string report(const std::vector<Row> &rows) {
	std::string out;
	for (const auto &row : rows) {
		if (row.personal) continue;
		if (row.heading) {
			if (!out.empty()) out += '\n';
			out += row.name + '\n';
		} else
			out += row.name + (row.name.empty() ? "" : ": ") + row.value + '\n';
	}
	return out;
}

}  // namespace sysinfo
