// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "control.h"
#include "proc.h"

#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace sysmon {

namespace {

bool same_process(int pid, std::uint64_t started) {
	Process p;
	return read_process("/proc", pid, p) && p.started == started;
}

}  // namespace

int send_signal(int pid, std::uint64_t started, int signal) {
	// 1 is init and 0 or less mean groups of processes: never from here
	if (pid <= 1) return EPERM;
	// the descriptor stays with this process even if the pid is reused after the check
	const int fd = static_cast<int>(syscall(SYS_pidfd_open, pid, 0));
	if (fd < 0) return errno;
	int result = 0;
	if (!same_process(pid, started))
		result = ESRCH;
	else if (syscall(SYS_pidfd_send_signal, fd, signal, nullptr, 0) != 0)
		result = errno;
	close(fd);
	return result;
}

int set_priority(int pid, std::uint64_t started, int nice) {
	if (pid <= 1) return EPERM;
	if (!same_process(pid, started)) return ESRCH;
	int result = 0, changed = 0;
	std::error_code ec;
	const std::string tasks = "/proc/" + std::to_string(pid) + "/task";
	// on Linux the priority belongs to each thread
	for (std::filesystem::directory_iterator it(tasks, ec), end; !ec && it != end; it.increment(ec)) {
		const int thread = std::atoi(it->path().filename().c_str());
		if (thread <= 0) continue;
		if (setpriority(PRIO_PROCESS, static_cast<id_t>(thread), nice) == 0)
			changed++;
		else if (errno != ESRCH)  // a thread that ended meanwhile is no error
			result = errno;
	}
	if (result == 0 && changed == 0) result = ESRCH;
	return result;
}

}  // namespace sysmon
