// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * ede-updates --watch: started by the session. Now and then it refreshes the package lists
 * and tells the user, once, about the updates that have appeared. It installs nothing.
 */

#include <edelib/Nls.h>
#include <config.h>

#include "watch.h"
#include "PackageKit.h"

#include <edelib/Db.h>
#include <edelib/Debug.h>

#include <algorithm>
#include <chrono>
#include <clocale>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <poll.h>
#include <set>
#include <string>
#include <vector>

/* held while it runs, so there is only one in a session */
#define BUS_NAME "org.equinoxproject.Updates"

namespace {

using Clock = std::chrono::steady_clock;

/* NetworkState of PackageKit */
constexpr std::uint32_t NETWORK_OFFLINE = 1;
/* offline or PackageKit busy: not long before trying again */
constexpr std::chrono::minutes RETRY(15);

void notify(const std::string &summary, const std::string &body) {
	/* without a notification server the message is only logged */
	try {
		auto bus = sdbus::createSessionBusConnection();
		auto proxy = sdbus::createProxy(*bus, sdbus::ServiceName{"org.freedesktop.Notifications"},
		                                sdbus::ObjectPath{"/org/freedesktop/Notifications"});
		std::uint32_t id = 0;
		proxy->callMethod("Notify").onInterface("org.freedesktop.Notifications")
			.withTimeout(std::chrono::seconds(10))
			.withArguments(std::string(_("Software updates")), std::uint32_t(0), std::string("system-software-update"),
			               summary, body, std::vector<std::string>(), std::map<std::string, sdbus::Variant>(),
			               std::int32_t(-1))
			.storeResultsTo(id);
	} catch(const sdbus::Error &e) {
		E_WARNING(_("Unable to show a notification: %s\n"), e.getMessage().c_str());
		printf("%s: %s\n", summary.c_str(), body.c_str());
		fflush(stdout);
	}
}

class Watch {
public:
	Watch(sdbus::IConnection &system, std::chrono::hours every, std::chrono::seconds delay)
		: system_(system), client_(system, locale(), true), every_(every), next_(Clock::now() + delay) {}

	/* how long poll() may sleep, in ms; -1 while a request runs (its signals wake it) */
	int timeout() const {
		if(client_.busy()) return -1;
		const auto left = std::chrono::ceil<std::chrono::milliseconds>(next_ - Clock::now()).count();
		return left > 0 ? static_cast<int>(std::min<long long>(left, 3600000)) : 0;
	}

	void update() {
		if(client_.busy() || Clock::now() < next_) return;

		if(offline()) {
			next_ = Clock::now() + RETRY;
			return;
		}

		/* even if the lists cannot be refreshed, what is already known is worth telling */
		next_ = Clock::now() + every_;
		client_.refresh(false, [this](const pk::Result &refreshed) {
			if(!refreshed)
				E_WARNING(_("Unable to refresh the package lists: %s\n"), refreshed.error.c_str());
			if(refreshed.outcome == pk::Outcome::Unavailable) {
				next_ = Clock::now() + RETRY;
				return;
			}
			client_.updates([this](const pk::Result &r) { found(r); });
		});
	}

private:
	sdbus::IConnection &system_;
	pk::Client client_;
	std::chrono::hours every_;
	Clock::time_point next_;
	std::set<std::string> told_;

	static std::string locale() {
		const char *l = setlocale(LC_MESSAGES, nullptr);
		return l ? l : "";
	}

	bool offline() {
		try {
			auto proxy = sdbus::createProxy(system_, sdbus::ServiceName{pk::SERVICE},
			                                sdbus::ObjectPath{"/org/freedesktop/PackageKit"});
			return proxy->getProperty("NetworkState").onInterface(pk::SERVICE).get<std::uint32_t>() == NETWORK_OFFLINE;
		} catch(const sdbus::Error &) {
			return false;
		}
	}

	void found(const pk::Result &r) {
		if(!r) return;

		std::set<std::string> now;
		bool fresh = false;
		int security = 0;
		for(const pk::Package &p : r.packages) {
			if(p.info == pk::BLOCKED) continue;
			now.insert(p.id);
			fresh = fresh || !told_.contains(p.id);
			if(p.info == pk::SECURITY) security++;
		}
		told_ = now;
		if(!fresh) return;

		char summary[128], body[256];
		snprintf(summary, sizeof(summary), _("Updates available: %d"), static_cast<int>(now.size()));
		if(security)
			snprintf(body, sizeof(body), _("Security updates: %d. Open Software updates to install them."), security);
		else
			snprintf(body, sizeof(body), "%s", _("Open Software updates to install them."));
		notify(summary, body);
	}
};

}

int run_watch() {
	edelib::Db db;
	/* the login is busy enough: the first check waits this long */
	long hours = 24, delay = 120;
	if(db.open_default())
		hours = db.get_long("updates.check_hours", hours);
	/* for the tests: no wait before the first check */
	if(const char *d = getenv("EDE_UPDATES_DELAY"))
		delay = atol(d);
	/* 0: the user does not want the checks */
	if(hours <= 0) return 0;

	std::unique_ptr<sdbus::IConnection> session, system;
	try {
		session = sdbus::createSessionBusConnection();
		session->requestName(sdbus::ServiceName{BUS_NAME});
	} catch(const sdbus::Error &) {
		E_WARNING(_("No session bus, or another copy is running\n"));
		return 1;
	}

	try {
		system = sdbus::createSystemBusConnection();
		Watch watch(*system, std::chrono::hours(std::min(hours, 24L * 30)),
		            std::chrono::seconds(std::max(delay, 0L)));
		sdbus::IConnection *buses[] = {system.get(), session.get()};

		for(;;) {
			for(sdbus::IConnection *bus : buses)
				while(bus->processPendingEvent())
					;
			watch.update();

			pollfd fds[4];
			int n = 0, timeout = watch.timeout();
			for(sdbus::IConnection *bus : buses) {
				const auto data = bus->getEventLoopPollData();
				fds[n++] = {data.fd, data.events, 0};
				fds[n++] = {data.eventFd, POLLIN, 0};

				const int ms = data.getPollTimeout();
				if(ms >= 0 && (timeout < 0 || ms < timeout))
					timeout = ms;
			}

			poll(fds, n, timeout);

			/* a closed bus: the session is over */
			if(std::any_of(fds, fds + n, [](const pollfd &p) { return p.revents & (POLLHUP | POLLERR); }))
				return 0;
		}
	} catch(const sdbus::Error &e) {
		E_WARNING("%s\n", e.getMessage().c_str());
		return 1;
	}
}
