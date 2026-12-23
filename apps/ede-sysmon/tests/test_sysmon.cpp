// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "control.h"
#include "proc.h"

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

using namespace sysmon;

static int failures = 0;
#define CHECK(x) \
	do { \
		if (!(x)) { \
			std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); \
			failures++; \
		} \
	} while (0)

static void parsers() {
	const auto cpu = parse_stat("cpu  10 0 10 70 10 0 0 0 5 0\ncpu0 10 0 10 70 10 0 0 0\nintr 1\n");
	CHECK(cpu.size() == 2);
	CHECK(cpu[0].total == 100 && cpu[0].idle == 80);
	CHECK(busy_percent(cpu[0], {200, 130}) == 50);
	CHECK(busy_percent(cpu[0], cpu[0]) == 0);

	const Memory m = parse_meminfo("MemTotal: 100 kB\nMemFree: 1 kB\nMemAvailable:   40 kB\nSwapTotal: 8 kB\nSwapFree: 8 kB\n");
	CHECK(m.total == 102400 && m.available == 40960 && m.swap_total == 8192 && m.swap_free == 8192);

	const auto net = parse_net_dev("Inter-|   Receive\n face |bytes\n    lo: 5 0 0 0 0 0 0 0 5 0\n"
	                               "  eth0:1234 1 0 0 0 0 0 0 99 1 0 0 0 0 0 0\n");
	CHECK(net.size() == 1 && net[0].name == "eth0" && net[0].in == 1234 && net[0].out == 99);

	const auto disk = parse_diskstats("   8       0 sda 1 0 2 0 1 0 4 0 0 0 0\n");
	CHECK(disk.size() == 1 && disk[0].name == "sda" && disk[0].in == 1024 && disk[0].out == 2048);
	CHECK(whole_disks(disk, "/nonexistent").empty());

	const auto mounts = parse_mounts("/dev/sda1 /media/My\\040Disk vfat rw 0 0\nbroken\n");
	CHECK(mounts.size() == 1 && mounts[0].dir == "/media/My Disk" && mounts[0].type == "vfat");

	Process p;
	CHECK(parse_pid_stat("42 (a) b (c) S 1 42 42 0 -1 0 0 0 0 0 30 12 0 0 20 -5 3 0 777 1000000 25 1\n", 4096, p));
	CHECK(p.pid == 42 && p.name == "a) b (c" && p.state == 'S');
	CHECK(p.ticks == 42 && p.nice == -5 && p.threads == 3 && p.started == 777 && p.memory == 25 * 4096);
	CHECK(!parse_pid_stat("", 4096, p));
	CHECK(!parse_pid_stat("42 (cut) S 1 2", 4096, p));

	CHECK(process_percent(0, 100, 1, 100, 2) == 50);
	CHECK(process_percent(100, 0, 1, 100, 2) == 0);
	CHECK(rate(100, 300, 2) == 100);
	CHECK(rate(300, 100, 2) == 0);
	CHECK(format_size(512) == "512 B");
	CHECK(format_size(1536) == "1.5 KiB");
	CHECK(format_size(3.0 * 1024 * 1024 * 1024) == "3.0 GiB");
}

// on a child of the test
static void control() {
	const pid_t child = fork();
	if (child == 0) {
		pause();
		_exit(0);
	}
	CHECK(child > 0);
	Process p;
	CHECK(read_process("/proc", child, p));
	CHECK(p.uid == getuid());

	bool listed = false;
	for (const Process &q : list_processes("/proc")) listed |= q.pid == child;
	CHECK(listed);

	CHECK(set_priority(child, p.started + 1, 10) == ESRCH);
	CHECK(set_priority(child, p.started, 10) == 0);
	CHECK(getpriority(PRIO_PROCESS, child) == 10);
	CHECK(send_signal(child, p.started + 1, SIGKILL) == ESRCH);
	CHECK(waitpid(child, nullptr, WNOHANG) == 0);  // not touched
	CHECK(send_signal(1, 0, 0) == EPERM);
	CHECK(send_signal(-1, 0, 0) == EPERM);
	CHECK(send_signal(child, p.started, SIGTERM) == 0);
	int status = 0;
	CHECK(waitpid(child, &status, 0) == child);
	CHECK(WIFSIGNALED(status) && WTERMSIG(status) == SIGTERM);
	CHECK(send_signal(child, p.started, SIGTERM) == ESRCH);
}

int main() {
	parsers();
	control();
	return failures ? 1 : 0;
}
