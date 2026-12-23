// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * ede-alarms --watch: waits for the next alarm or timer and starts the window that rings. It
 * has no window of its own. It ends with the session: it keeps a connection to the compositor
 * only to see it go.
 */

#include <edelib/Nls.h>
#include <config.h>

#include "alarms.h"
#include "process.h"
#include "programs.h"

#include <edelib/Debug.h>

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <poll.h>
#include <sys/file.h>
#include <sys/inotify.h>
#include <sys/socket.h>
#include <sys/timerfd.h>
#include <sys/un.h>
#include <unistd.h>

namespace {

// also how late a change of the time zone is noticed
constexpr std::time_t LONGEST_SLEEP = 60;

int connect_compositor(const std::string &path) {
	sockaddr_un address{};
	address.sun_family = AF_UNIX;
	if (path.size() >= sizeof(address.sun_path)) return -1;
	std::memcpy(address.sun_path, path.c_str(), path.size());
	const int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
	if (fd >= 0 && connect(fd, reinterpret_cast<const sockaddr *>(&address), sizeof(address)) != 0) {
		close(fd);
		return -1;
	}
	return fd;
}

}

int run_watch() {
	const char *display = std::getenv("WAYLAND_DISPLAY");
	const char *runtime = std::getenv("XDG_RUNTIME_DIR");
	if (!display || !*display || !runtime || !*runtime) {
		E_WARNING(_("No Wayland session\n"));
		return 1;
	}

	// one in each session
	const std::string name = std::filesystem::path(display).filename().string();
	const std::string lock_path = std::string(runtime) + "/ede-alarms-" + name + ".lock";
	const int lock = open(lock_path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
	if (lock < 0 || flock(lock, LOCK_EX | LOCK_NB) != 0) return 0;

	const int compositor =
		connect_compositor(display[0] == '/' ? std::string(display) : std::string(runtime) + "/" + display);
	if (compositor < 0) {
		E_WARNING(_("No Wayland session\n"));
		return 1;
	}

	const std::string book = the_book();
	const std::filesystem::path file(book);
	std::error_code error;
	std::filesystem::create_directories(file.parent_path(), error);
	const int changes = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
	const int clock = timerfd_create(CLOCK_REALTIME, TFD_NONBLOCK | TFD_CLOEXEC);
	// the file is replaced by renaming, never written in place
	if (changes < 0 || clock < 0 || inotify_add_watch(changes, file.parent_path().c_str(), IN_MOVED_TO) < 0) {
		E_WARNING(_("Unable to watch the alarms: %s\n"), std::strerror(errno));
		return 1;
	}
	std::signal(SIGCHLD, SIG_IGN);

	for (;;) {
		tzset();
		std::vector<alarms::Due> due;
		std::time_t next = 0;
		const bool saved = alarms::update(book, [&](alarms::Book &b) {
			due = alarms::advance(b, std::time(nullptr));
			next = alarms::earliest(b);
		});
		// not saved: it would ring again and again
		if (saved) {
			for (const alarms::Due &d : due) {
				std::vector<std::string> args = {"--ring", d.is_timer ? "timer" : "alarm", std::to_string(d.id),
				                                 std::to_string(static_cast<long long>(d.when))};
				if (d.missed) args.push_back("missed");
				if (!alarms::start_self(std::move(args), false)) E_WARNING(_("Unable to ring an alarm\n"));
			}
		} else
			E_WARNING(_("Unable to save the alarms\n"));

		// a timer on the real clock also fires on waking up from sleep
		const std::time_t now = std::time(nullptr);
		itimerspec when{};
		when.it_value.tv_sec = now + LONGEST_SLEEP;
		if (saved && next != 0) when.it_value.tv_sec = std::clamp(next, now + 1, now + LONGEST_SLEEP);
		timerfd_settime(clock, TFD_TIMER_ABSTIME | TFD_TIMER_CANCEL_ON_SET, &when, nullptr);

		pollfd fds[3] = {{compositor, POLLIN, 0}, {clock, POLLIN, 0}, {changes, POLLIN, 0}};
		for (bool wake = false; !wake;) {
			if (poll(fds, 3, -1) < 0) {
				if (errno == EINTR) continue;
				return 1;
			}
			char buffer[4096];
			// the compositor says nothing to a client that asks nothing: it has gone
			if (fds[0].revents) return 0;
			if (fds[1].revents) {
				// fails if the clock was set, which is also a reason to look again
				[[maybe_unused]] const ssize_t n = read(clock, buffer, sizeof(buffer));
				wake = true;
			}
			if (fds[2].revents) {
				alignas(inotify_event) char events[4096];
				ssize_t n;
				while ((n = read(changes, events, sizeof(events))) > 0)
					for (const char *p = events; p < events + n;) {
						const auto *event = reinterpret_cast<const inotify_event *>(p);
						if (event->len && file.filename() == event->name) wake = true;
						p += sizeof(inotify_event) + event->len;
					}
			}
		}
	}
}
