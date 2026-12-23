// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// What the computer and the system are, read from /etc, /proc, /sys, lspci and lsusb.
// No window here; everything that parses takes text or a directory, so it is tested alone.

#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sysinfo {

// one line of valid UTF-8: no control characters, broken bytes become '?', ends trimmed
std::string printable(std::string_view text);

// a whole file of /proc or /sys; empty if it cannot be read
std::string read_file(const std::string &path);

std::map<std::string, std::string> parse_os_release(std::string_view text);

struct Cpu {
	std::string model;
	int threads = 0;
	int cores = 0;                // 0: the file does not say
	bool virtual_machine = false;  // the processor says it runs on a hypervisor
};
Cpu parse_cpuinfo(std::string_view text);

// name -> bytes
std::map<std::string, std::uint64_t> parse_meminfo(std::string_view text);

// the whole number a text starts with (a file of /sys, seconds of /proc/uptime); 0 without one
std::uint64_t parse_number(std::string_view text);

struct PciDevice {
	std::string kind, vendor, name, driver;
	bool graphics = false;
};
// the output of "lspci -vmmk -nn"
std::vector<PciDevice> parse_lspci(std::string_view text);

struct UsbDevice {
	std::string id, name;
};
// the output of "lsusb"; the root hubs of the computer are left out
std::vector<UsbDevice> parse_lsusb(std::string_view text);

struct Disk {
	std::string name, model;
	std::uint64_t size = 0;
	bool rotational = false, removable = false;
};
// the physical disks below a /sys/block
std::vector<Disk> read_disks(const std::string &sys_block);

struct Mount {
	std::string source, point, type;
};
// the filesystems of devices in /proc/self/mounts, one per device
std::vector<Mount> parse_mounts(std::string_view text);

struct Usage {
	std::uint64_t total = 0, used = 0;
};
std::optional<Usage> usage(const std::string &point);

struct Interface {
	std::string name, mac;
	std::vector<std::string> addresses;
	bool up = false;
};
// the network interfaces but the loopback
std::vector<Interface> read_interfaces();

enum class Run { ok, missing, failed };
// runs a program with no shell, in the C locale, and kills it after timeout_ms
Run run_tool(const std::vector<std::string> &args, int timeout_ms, std::string &out);

// what the window shows, and what is copied
struct Row {
	std::string name, value;
	bool heading = false;
	bool personal = false;  // left out of the report: addresses, computer name
};
std::string report(const std::vector<Row> &rows);

}  // namespace sysinfo
