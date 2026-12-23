// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Acting on a process. It is named by its pid and the time it started, so a pid that the
// system gave to another program in the meantime is never touched. Both return 0 or an errno
// value: ESRCH the process is gone, EPERM or EACCES it is not allowed.

#ifndef EDE_SYSMON_CONTROL_H
#define EDE_SYSMON_CONTROL_H

#include <cstdint>

namespace sysmon {

int send_signal(int pid, std::uint64_t started, int signal);
// The nice value (-20, first served, to 19) of every thread of the process
int set_priority(int pid, std::uint64_t started, int nice);

}  // namespace sysmon

#endif
