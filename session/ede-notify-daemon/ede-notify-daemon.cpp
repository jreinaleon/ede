// SPDX-FileCopyrightText: 2012 Sanel Zukan
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 *
 * Copyright (C) 2012 Sanel Zukan
 * 
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 * 
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 * 
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
 */
 
#ifdef HAVE_CONFIG_H
#include <edelib/Nls.h>
#include <unistd.h>
#include <config.h>
#endif

#include <stdio.h>
#include <string.h>
#include <limits.h>

#include <edelib/Ede.h>
#include <edelib/Debug.h>

#include <FL/Fl.H>
#include <FL/platform.H>
#include <FL/Fl_Shared_Image.H>

#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <vector>

#include <sdbus-c++/sdbus-c++.h>

#include <edelib/SdbusFltk.h>
#include <edelib/IconLoader.h>
#include <edelib/Util.h>

#include "NotifyWindow.h"

/* server info sent via GetServerInformation */
#define EDE_NOTIFY_DAEMON_NAME         "EDE Notification Daemon"
#define EDE_NOTIFY_DAEMON_VENDOR       "ede"
#define EDE_NOTIFY_DAEMON_VERSION      "0.2"
#define EDE_NOTIFY_DAEMON_SPEC_VERSION "1.2"

#define NOTIFICATIONS_DBUS_PATH         "/org/freedesktop/Notifications"
#define NOTIFICATIONS_DBUS_INTERFACE    "org.freedesktop.Notifications"
#define NOTIFICATIONS_DBUS_SERVICE_NAME "org.freedesktop.Notifications"

/* types of urgency levels */
#define URGENCY_LOW      0
#define URGENCY_NORMAL   1
#define URGENCY_CRITICAL 2

/* from FLTK */
#define FOREVER 1e20

/* space between shown windows (on both side) */
#define WINDOWS_PADDING 10

EDELIB_NS_USING(IconLoader)

/* the 'hints' of Notify: a{sv} */
typedef std::map<std::string, sdbus::Variant> Hints;

static bool server_running;

/*
 * list of server capabilities
 * check all available on: http://people.gnome.org/~mccann/docs/notification-spec/notification-spec-latest.html
 */
static const char *server_caps[] = {"body", "icon-static", 0}; /* "actions" is not implemented */

/* used to emit NotificationClosed when a window closes */
static sdbus::IObject *signal_object;

/* increased every time new notification window is shown; must be less than UINT_MAX */
static unsigned int notify_id;

static void notification_closed(unsigned int id, int reason) {
	E_RETURN_IF_FAIL(signal_object != NULL);

	try {
		signal_object->emitSignal("NotificationClosed").onInterface(NOTIFICATIONS_DBUS_INTERFACE)
			.withArguments((uint32_t)id, (uint32_t)reason);
	} catch(const sdbus::Error &e) {
		E_WARNING(_("%s: Unable to send NotificationClosed: %s\n"), E_STRLOC, e.getMessage().c_str());
	}
}

static NotifyWindow *find_window(unsigned int id) {
	for(Fl_Window *wi = Fl::first_window(); wi; wi = Fl::next_window(wi)) {
		if(wi->type() == NOTIFYWINDOW_TYPE && ((NotifyWindow*)wi)->get_id() == id)
			return (NotifyWindow*)wi;
	}

	return NULL;
}

static bool empty_str(const char *s) {
	if(!s || !strlen(s))
		return true;
	return false;
}

static uint8_t get_urgency_level(const Hints &hints) {
	Hints::const_iterator it = hints.find("urgency");
	/* default */
	if(it == hints.end())
		return URGENCY_NORMAL;

	/* must be byte */
	E_RETURN_VAL_IF_FAIL(it->second.containsValueOfType<uint8_t>(), URGENCY_NORMAL);
	return it->second.get<uint8_t>();
}

static bool get_int_coordinate(const char *n, const Hints &hints, int &c) {
	Hints::const_iterator it = hints.find(n);

	/* it is fine to be not present */
	if(it == hints.end())
		return false;

	/* the specification says 'int' without a size: accept the usual ones */
	const sdbus::Variant &v = it->second;
	if(v.containsValueOfType<int32_t>())
		c = (int)v.get<int32_t>();
	else if(v.containsValueOfType<int16_t>())
		c = (int)v.get<int16_t>();
	else if(v.containsValueOfType<int64_t>())
		c = (int)v.get<int64_t>();
	else
		return false;

	return true;
}

static void show_window(unsigned int id,
						const char *app_name,
						const char *app_icon,
						const char *summary,
						const char *body,
						int expire_timeout,
						const Hints &hints)
{
	uint8_t u = get_urgency_level(hints);

	NotifyWindow *win = new NotifyWindow();

	if(!empty_str(summary))
		win->set_summary(summary);
	if(!empty_str(body))
		win->set_body(body);
	if(empty_str(app_icon)) {
		switch(u) {
			case URGENCY_CRITICAL:
				app_icon = "dialog-error";
				break;
			case URGENCY_LOW:
			case URGENCY_NORMAL:
			default:
				app_icon = "dialog-information";
		}
	}

	win->set_icon(app_icon);
	win->set_id(id);
	/*
	 * The specification asks that critical notifications do not expire by themselves: the
	 * user closes them. Like other notification servers, the timeout of the client is ignored.
	 */
	win->set_expire(u == URGENCY_CRITICAL ? 0 : expire_timeout);

	/* according to spec, both coordinates must exist so window can be positioned as desired */
	int X, Y;
	if(get_int_coordinate("x", hints, X) &&
	   get_int_coordinate("y", hints, Y))
	{
		win->position(X, Y);
	} else {
		int sx, sy, sw, sh;
		Fl::screen_xywh(sx, sy, sw, sh);

		/* default positions */
		int px, py;
		px = sw - WINDOWS_PADDING - win->w();
		py = sh - WINDOWS_PADDING - win->h();

		/*
		 * iterate through shown windows and find position where to put our one
		 * FIXME: this is quite primitive window position deducing facility
		 *
		 * TODO: add locking here
		 */
		Fl_Window *wi;
		for(wi = Fl::first_window(); wi; wi = Fl::next_window(wi)) {
			if(wi->type() != NOTIFYWINDOW_TYPE) continue;

			py -= wi->h() + WINDOWS_PADDING;

			if(py < sy) {
				px -= wi->w() + WINDOWS_PADDING;
				py = sh - WINDOWS_PADDING - wi->h();
			}
		}

		win->position(px, py);
		win->set_corner_offset(sw - px - win->w(), sh - py - win->h());
	}

	/* we are already running loop, so window will handle events */
	win->show();
}

static uint32_t handle_notify(const std::string &app_name, uint32_t replaces_id, const std::string &app_icon,
							  const std::string &summary, const std::string &body,
							  const std::vector<std::string> &, const Hints &hints, int32_t expire_timeout) {
	unsigned int id;
	NotifyWindow *old = replaces_id ? find_window(replaces_id) : NULL;

	if(old) {
		/* the new notification takes the place and the id of the one it replaces, without NotificationClosed */
		id = replaces_id;
		old->close(0);
	} else {
		/* ids are never 0; wrap around before UINT_MAX */
		if(++notify_id == UINT_MAX) notify_id = 1;
		id = notify_id;
	}

	/* we are supporting only the 'urgency' and x/y hints */
	show_window(id, app_name.c_str(), app_icon.c_str(), summary.c_str(), body.c_str(), expire_timeout, hints);

	/* the client needs the id to replace or close the notification later */
	return id;
}

static void close_notification(uint32_t id) {
	NotifyWindow *win = find_window(id);

	/* the spec asks for an error when the notification does not exist */
	if(!win)
		throw sdbus::Error(sdbus::Error::Name{"org.freedesktop.DBus.Error.Failed"}, "No such notification");

	win->close(NOTIFY_CLOSED_BY_CALL);
}

/* the methods of org.freedesktop.Notifications; unknown ones get an error reply from sdbus-c++ itself */
static void register_notifications(sdbus::IObject &object) {
	using sdbus::registerMethod;

	/* void GetServerInformation (out STRING name, out STRING vendor, out STRING version, out STRING spec_version) */
	auto server_info = []() {
		/* without the spec version notify-send will not work */
		return std::make_tuple(std::string(EDE_NOTIFY_DAEMON_NAME), std::string(EDE_NOTIFY_DAEMON_VENDOR),
							   std::string(EDE_NOTIFY_DAEMON_VERSION), std::string(EDE_NOTIFY_DAEMON_SPEC_VERSION));
	};

	/* STRING_ARRAY GetCapabilities (void) */
	auto capabilities = []() {
		std::vector<std::string> caps;
		for(int i = 0; server_caps[i]; i++)
			caps.push_back(server_caps[i]);
		return caps;
	};

	object.addVTable(
		registerMethod("GetServerInformation").implementedAs(server_info),
		registerMethod("GetCapabilities").implementedAs(capabilities),
		/* UINT32 Notify (STRING app_name, UINT32 replaces_id, STRING app_icon, STRING summary, STRING body, ARRAY actions, DICT hints, INT32 expire_timeout) */
		registerMethod("Notify").implementedAs(handle_notify),
		/* void CloseNotification (UINT32 id) */
		registerMethod("CloseNotification").implementedAs(close_notification),
		sdbus::registerSignal("NotificationClosed").withParameters<uint32_t, uint32_t>()
	).forInterface(NOTIFICATIONS_DBUS_INTERFACE);
}


static void help(void) {
	puts(_("Usage: ede-notify-daemon [OPTIONS]"));
	puts(_("Background service responsible for displaying various notifications"));
	puts(_("Options:"));
	puts(_("  -h, --help       this help"));
	puts(_("  -n, --no-daemon  do not run in background"));
}

#define CHECK_ARGV(argv, pshort, plong) ((strcmp(argv, pshort) == 0) || (strcmp(argv, plong) == 0))

int main(int argc, char **argv) {
	/* daemon behaves as GUI app, as will use icon theme and etc. */
	EDE_APPLICATION("ede-notify-daemon");

	bool daemonize = true;
	if(argc > 1) {
		if(CHECK_ARGV(argv[1], "-h", "--help")) {
			help();
			return 0;
		}

		if(CHECK_ARGV(argv[1], "-n", "--no-daemon")) {
			daemonize = false;
		}
	}

	server_running  = false;
	notify_id       = 0;

	IconLoader::init();
	fl_register_images();
	fl_open_display();

	/*
	 * A D-Bus connection can not be used in the child of fork() (sd-bus refuses it), so when
	 * daemonizing, a temporary connection checks that no other daemon runs (the error can still be
	 * shown in the terminal) and the real one is opened in the daemon.
	 */
	if(daemonize) {
		try {
			auto probe = sdbus::createSessionBusConnection();
			try {
				probe->requestName(sdbus::ServiceName{NOTIFICATIONS_DBUS_SERVICE_NAME});
			} catch(const sdbus::Error &) {
				E_WARNING(_("%s: Seems notification daemon is already running. Quitting...\n"), E_STRLOC);
				return 1;
			}
		} catch(const sdbus::Error &) {
			E_WARNING(_("%s: Unable to connect to session bus. Is your dbus daemon running?\n"), E_STRLOC);
			return 1;
		}

		daemon(0, 0);
	}

	std::unique_ptr<sdbus::IConnection> dbus;
	try {
		dbus = sdbus::createSessionBusConnection();
	} catch(const sdbus::Error &) {
		E_WARNING(_("%s: Unable to connect to session bus. Is your dbus daemon running?\n"), E_STRLOC);
		return 1;
	}

	try {
		dbus->requestName(sdbus::ServiceName{NOTIFICATIONS_DBUS_SERVICE_NAME});
	} catch(const sdbus::Error &) {
		E_WARNING(_("%s: Seems notification daemon is already running. Quitting...\n"), E_STRLOC);
		return 1;
	}

	std::unique_ptr<sdbus::IObject> object = sdbus::createObject(*dbus, sdbus::ObjectPath{NOTIFICATIONS_DBUS_PATH});
	register_notifications(*object);

	signal_object = object.get();
	NotifyWindow::closed_callback = notification_closed;

	/* the connection is driven from the FLTK loop, no thread */
	edelib::SdbusFltk dbus_loop(*dbus);
	server_running = true;

	while(server_running)
		Fl::wait(FOREVER);

	signal_object = NULL;
	IconLoader::shutdown();
	return 0;
}
