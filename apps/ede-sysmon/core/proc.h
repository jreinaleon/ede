// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// What /proc says about the machine and its processes. No window here: the parsers take the
// text of a file and the readers a root folder, so both are tested by themselves.

#ifndef EDE_SYSMON_PROC_H
#define EDE_SYSMON_PROC_H

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace sysmon {

struct CpuTimes {
	std::uint64_t total = 0, idle = 0;  // ticks; idle includes the wait for input and output
};

struct Memory {
	std::uint64_t total = 0, available = 0, swap_total = 0, swap_free = 0;  // bytes
};

// bytes moved since boot by a network interface (in: received) or a disk (in: read)
struct Counter {
	std::string name;
	std::uint64_t in = 0, out = 0;
};

struct Mount {
	std::string device, dir, type;
};

struct Process {
	int pid = 0;
	std::string name;     // the short name of the kernel
	std::string command;  // the whole command line; empty for kernel threads
	char state = '?';
	unsigned uid = 0;
	int nice = 0;
	long threads = 0;
	std::uint64_t ticks = 0;    // processor time used (user and system)
	std::uint64_t started = 0;  // ticks after boot; with the pid it names one process
	std::uint64_t memory = 0;   // resident bytes
};

// The whole file (at most `limit` bytes); empty if it can't be read
std::string read_file(const std::string &path, std::size_t limit = 1 << 20);

std::vector<CpuTimes> parse_stat(std::string_view text);  // [0] all processors, then each one
Memory parse_meminfo(std::string_view text);
std::vector<Counter> parse_net_dev(std::string_view text);  // without the loopback
std::vector<Counter> parse_diskstats(std::string_view text);
std::vector<Mount> parse_mounts(std::string_view text);
bool parse_pid_stat(std::string_view text, long page_size, Process &out);

// root: "/proc"
bool read_process(const std::string &root, int pid, Process &out);
std::vector<Process> list_processes(const std::string &root);

// The disks among the counters: those listed in `block_dir` (/sys/block) that are hardware,
// so partitions, loop devices, ram disks and mapped volumes are not counted twice
std::vector<Counter> whole_disks(const std::vector<Counter> &counters, const std::string &block_dir);

// Percentage of the time between two readings in which the processor was busy
double busy_percent(const CpuTimes &before, const CpuTimes &now);
// Percentage of the whole machine that a process used
double process_percent(std::uint64_t ticks_before, std::uint64_t ticks_now, double seconds,
                       long ticks_per_second, int processors);
// Bytes per second; 0 if the counter went back (device plugged again)
double rate(std::uint64_t before, std::uint64_t now, double seconds);

std::string format_size(double bytes);

}  // namespace sysmon

#endif
