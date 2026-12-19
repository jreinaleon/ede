// SPDX-FileCopyrightText: 2008-2026 EDE Authors
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * ede-shutdown: logout, restart and shutdown
 * Part of Equinox Desktop Environment (EDE).
 * Copyright (c) 2008-2026 EDE Authors.
 *
 * This program is licensed under terms of the 
 * GNU General Public License version 2 or newer.
 * See COPYING for details.
 */

#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <string.h>
#include <chrono>
#include <memory>
#include <string>
#include <edelib/MessageBox.h>
#include <edelib/Nls.h>
#include <edelib/Run.h>

#include <sdbus-c++/sdbus-c++.h>

#include "SystemPower.h"

EDELIB_NS_USING(run_sync)
EDELIB_NS_USING(alert)
EDELIB_NS_USING(ask)

/* stolen from xfce's xfsm-shutdown-helper */
#if defined(__DragonFly__) || defined(__FreeBSD__) || defined(__NetBSD__) || defined(__OpenBSD__)
# define POWEROFF_CMD  "/sbin/shutdown -p now"
# define REBOOT_CMD    "/sbin/shutdown -r now"
#elif defined(sun) || defined(__sun)
# define POWEROFF_CMD  "/usr/sbin/shutdown -i 5 -g 0 -y"
# define REBOOT_CMD    "/usr/sbin/shutdown -i 6 -g 0 -y"
#else
# define POWEROFF_CMD  "/sbin/shutdown -h now"
# define REBOOT_CMD    "/sbin/shutdown -r now"
#endif

#define LOGIND_SERVICE   "org.freedesktop.login1"
#define LOGIND_PATH      "/org/freedesktop/login1"
#define LOGIND_INTERFACE "org.freedesktop.login1.Manager"

/* how long to wait for logind; interactive (polkit) authorization can take a while */
#define LOGIND_TIMEOUT_MS 60000

void send_ede_quit_signal(void) {
	try {
		auto c = sdbus::createSessionBusConnection();
		auto obj = sdbus::createObject(*c, sdbus::ObjectPath{"/org/equinoxproject/Shutdown"});
		obj->emitSignal("Shutdown").onInterface("org.equinoxproject.Shutdown");
	} catch(const sdbus::Error &) {
		/* no session bus: nobody to tell */
	}
}

/*
 * Ask logind and do the action. Returns 1 when done, 0 when logind refused it and -1 when
 * logind could not be used at all (no system bus, no logind).
 */
static int logind_power_action(bool restart, void (*before_action)(void)) {
	std::unique_ptr<sdbus::IProxy> logind;
	try {
		auto c = sdbus::createSystemBusConnection();
		logind = sdbus::createProxy(std::move(c), sdbus::ServiceName{LOGIND_SERVICE}, sdbus::ObjectPath{LOGIND_PATH},
									sdbus::dont_run_event_loop_thread);
	} catch(const sdbus::Error &) {
		return -1;
	}

	const auto timeout = std::chrono::milliseconds(LOGIND_TIMEOUT_MS);

	/* the answer is "yes", "challenge" (allowed after authentication), "no" or "na" */
	std::string can;
	try {
		logind->callMethod(restart ? "CanReboot" : "CanPowerOff").onInterface(LOGIND_INTERFACE)
			.withTimeout(timeout).storeResultsTo(can);
	} catch(const sdbus::Error &) {
		return -1;
	}

	if(can != "yes" && can != "challenge")
		return 0;

	try {
		/* the argument allows polkit to ask for a password when the answer was "challenge" */
		auto call = logind->createMethodCall(sdbus::InterfaceName{LOGIND_INTERFACE},
											 sdbus::MethodName{restart ? "Reboot" : "PowerOff"});
		call << true;
		logind->callMethod(call, timeout);
	} catch(const sdbus::Error &e) {
		alert(_("The system refused to %s: %s"), restart ? _("restart") : _("shut down"),
			  e.getMessage().empty() ? _("unknown error") : e.getMessage().c_str());
		return 0;
	}

	/* accepted: let the session programs close while the system goes down */
	if(before_action)
		before_action();

	return 1;
}

bool system_power_action(bool restart, void (*before_action)(void)) {
	int r = -1;

	r = logind_power_action(restart, before_action);
	if(r == 1)
		return true;

	if(r == 0) {
		if(!ask(_("You are not allowed to do this. Please check the polkit rules for systemd-logind. "
				  "Would you like to try to execute system commands?")))
			return false;
	} else {
		if(!ask(_("Unable to reach systemd-logind on the system D-Bus. "
				  "Would you like to try to execute system commands?")))
			return false;
	}

	/* try to do things manually */
	const char *action = restart ? _("restart") : _("shut down");

	if(run_sync(restart ? REBOOT_CMD : POWEROFF_CMD)) {
		alert(_("Unable to %s the computer. Probably you do not have enough permissions to do that"), action);
		return false;
	}

	if(before_action)
		before_action();

	return true;
}
