// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Drives pk::Client against the PackageKit on the system bus and prints what comes back.
// tests/test.py runs it against a fake one.

#include "PackageKit.h"

#include <cstdio>
#include <cstring>
#include <poll.h>
#include <string>
#include <vector>

int main(int argc, char **argv) {
	if(argc < 2) return 2;
	const std::string what = argv[1];
	std::vector<std::string> args(argv + 2, argv + argc);

	auto bus = sdbus::createSystemBusConnection();
	pk::Client client(*bus, "es_ES.UTF-8", false);
	bool done = false;
	auto report = [&](const pk::Result &r) {
		printf("outcome %d error '%s' restart %d %d\n", static_cast<int>(r.outcome), r.error.c_str(),
		       r.restart_session, r.restart_system);
		for(const pk::Package &p : r.packages)
			printf("package %u %s %s %s '%s'\n", p.info, p.name().c_str(), p.version().c_str(), p.arch().c_str(),
			       p.summary.c_str());
		done = true;
	};
	auto progress = [&](int percent, std::uint32_t status, const std::string &) {
		printf("progress %d %u\n", percent, status);
		if(what == "cancel") client.cancel();
	};

	if(what == "updates") client.updates(report, progress);
	else if(what == "refresh") client.refresh(true, report, progress);
	else if(what == "search") client.search(args.at(0), report, progress);
	else if(what == "install") client.install(args, pk::ONLY_TRUSTED, report, progress);
	else if(what == "simulate-remove") client.remove(args, pk::SIMULATE, report, progress);
	else if(what == "cancel") client.update(args, pk::ONLY_TRUSTED, report, progress);
	else return 2;

	while(!done) {
		while(bus->processPendingEvent())
			;
		if(done) break;
		const auto data = bus->getEventLoopPollData();
		pollfd fds[2] = {{data.fd, data.events, 0}, {data.eventFd, POLLIN, 0}};
		if(poll(fds, 2, 20000) == 0) {
			puts("timeout");
			return 1;
		}
	}
	return 0;
}
