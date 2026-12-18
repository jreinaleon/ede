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
#include <edelib/MessageBox.h>
#include <edelib/Nls.h>
#include <edelib/Run.h>

#ifdef EDELIB_HAVE_DBUS
# include <edelib/EdbusMessage.h>
# include <edelib/EdbusConnection.h>
# include <edelib/EdbusData.h>
#endif

#include "SystemPower.h"

EDELIB_NS_USING(run_sync)
EDELIB_NS_USING(alert)
EDELIB_NS_USING(ask)

#ifdef EDELIB_HAVE_DBUS
EDELIB_NS_USING(EdbusMessage)
EDELIB_NS_USING(EdbusConnection)
EDELIB_NS_USING(EdbusData)
EDELIB_NS_USING(EdbusError)
EDELIB_NS_USING(EDBUS_SESSION)
EDELIB_NS_USING(EDBUS_SYSTEM)
#endif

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
#ifdef EDELIB_HAVE_DBUS
	EdbusConnection c;
	if(!c.connect(EDBUS_SESSION))
		return;

	EdbusMessage msg;
	msg.create_signal("/org/equinoxproject/Shutdown", "org.equinoxproject.Shutdown", "Shutdown");
	c.send(msg);
#endif
}

#ifdef EDELIB_HAVE_DBUS
/*
 * Ask logind and do the action. Returns 1 when done, 0 when logind refused it and -1 when
 * logind could not be used at all (no system bus, no logind).
 */
static int logind_power_action(bool restart, void (*before_action)(void)) {
	EdbusConnection c;
	if(!c.connect(EDBUS_SYSTEM))
		return -1;

	EdbusMessage msg, ret;
	msg.create_method_call(LOGIND_SERVICE, LOGIND_PATH, LOGIND_INTERFACE, restart ? "CanReboot" : "CanPowerOff");

	if(!c.send_with_reply_and_block(msg, LOGIND_TIMEOUT_MS, ret) || ret.size() != 1)
		return -1;

	/* the answer is "yes", "challenge" (allowed after authentication), "no" or "na" */
	EdbusMessage::iterator it = ret.begin();
	if(!it->is_string())
		return -1;

	const char *can = it->to_string();
	if(strcmp(can, "yes") != 0 && strcmp(can, "challenge") != 0)
		return 0;

	/* the argument allows polkit to ask for a password when the answer was "challenge" */
	msg.create_method_call(LOGIND_SERVICE, LOGIND_PATH, LOGIND_INTERFACE, restart ? "Reboot" : "PowerOff");
	msg << EdbusData::from_bool(true);

	EdbusMessage reply;
	if(!c.send_with_reply_and_block(msg, LOGIND_TIMEOUT_MS, reply)) {
		EdbusError *err = c.error();
		alert(_("The system refused to %s: %s"), restart ? _("restart") : _("shut down"),
			  (err && err->message()) ? err->message() : _("unknown error"));
		return 0;
	}

	/* accepted: let the session programs close while the system goes down */
	if(before_action)
		before_action();

	return 1;
}
#endif

bool system_power_action(bool restart, void (*before_action)(void)) {
	int r = -1;

#ifdef EDELIB_HAVE_DBUS
	r = logind_power_action(restart, before_action);
	if(r == 1)
		return true;
#endif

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
