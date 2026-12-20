// SPDX-FileCopyrightText: 2013 Sanel Zukan
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 *
 * Copyright (C) 2013 Sanel Zukan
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
#include <config.h>
#endif

#include <stdio.h>
#include <stdarg.h>
#include <list>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include <FL/Fl_Box.H>
#include <sdbus-c++/sdbus-c++.h>
#include <edelib/Nls.h>
#include <edelib/SdbusFltk.h>
#include <edelib/edelib-global.h>
#include <edelib/Debug.h>
#include <edelib/IconLoader.h>
#include "Applet.h"

EDELIB_NS_USING(IconLoader)
EDELIB_NS_USING(ICON_SIZE_SMALL)

#define UPOWER_TYPE_BATTERY 2

#define UPOWER_STATE_CHARGING    1
#define UPOWER_STATE_DISCHARGING 2
#define UPOWER_STATE_EMPTY       3
#define UPOWER_STATE_CHARGED     4

#define UPOWER_SERVICE   "org.freedesktop.UPower"
#define UPOWER_INTERFACE "org.freedesktop.UPower.Device"
#define UPOWER_PATH      "/org/freedesktop/UPower"

#define BATTERY_MIN         10 /* minimal percentage before icon is changed to BATTERY_CAUTION_IMG */
#define BATTERY_IMG         "battery"
#define BATTERY_CAUTION_IMG "battery-caution"

#define BUS_TIMEOUT_US 1000000 /* 1 second */

/* one UPower battery device and the subscription to its changes */
struct Battery {
	std::string                     path;
	std::unique_ptr<sdbus::IProxy>  proxy;
};

/*
 * For now all query-ing is done via UPower. Applet is support multiple batteries, but
 * status will be reported as cumulative state all of them.

 * TODO: add support for other methods, like DeviceKit (is this obsolete??)
 */
class BatteryMonitor : public Fl_Box {
private:
	const char *bimg;
	char tip[128];

	std::unique_ptr<sdbus::IConnection> con;
	std::unique_ptr<edelib::SdbusFltk>  loop;
	std::unique_ptr<sdbus::IProxy>      upower;
	std::list<Battery>                  batts;

	template<typename T> bool get_property(sdbus::IProxy &proxy, const char *prop, T &ret);
	bool get_percentage(const Battery &b, double &ret);
	const char *get_state_str(const Battery &b);

public:
	BatteryMonitor() : Fl_Box(0, 0, 30, 25), bimg(0) {
		box(FL_FLAT_BOX);
		scan_and_init();
	}

	void tooltip_printf(const char *fmt, ...);
	void scan_and_init(void);
	int  update_icon_and_tooltip(void);
	void set_icon(double percentage);
};

template<typename T> bool BatteryMonitor::get_property(sdbus::IProxy &proxy, const char *prop, T &ret) {
	try {
		sdbus::Variant v;
		proxy.callMethod("Get").onInterface("org.freedesktop.DBus.Properties")
			.withTimeout(std::chrono::microseconds(BUS_TIMEOUT_US))
			.withArguments(std::string(UPOWER_INTERFACE), std::string(prop)).storeResultsTo(v);

		E_RETURN_VAL_IF_FAIL(v.containsValueOfType<T>(), false);
		ret = v.get<T>();
		return true;
	} catch(const sdbus::Error &) {
		return false;
	}
}

bool BatteryMonitor::get_percentage(const Battery &b, double &ret) {
	return get_property<double>(*b.proxy, "Percentage", ret);
}

const char *BatteryMonitor::get_state_str(const Battery &b) {
	const char *fallback = _("unknown");
	uint32_t state;
	E_RETURN_VAL_IF_FAIL(get_property<uint32_t>(*b.proxy, "State", state), fallback);

	switch(state) {
		case UPOWER_STATE_CHARGED:     return _("charged");
		case UPOWER_STATE_CHARGING:    return _("charging");
		case UPOWER_STATE_DISCHARGING: return _("discharging");
		case UPOWER_STATE_EMPTY:       return _("empty");
	}

	return fallback;
}

void BatteryMonitor::tooltip_printf(const char *fmt, ...) {
	va_list args;
	va_start(args, fmt);
	vsnprintf(tip, sizeof(tip), fmt, args);
	va_end(args);

	tooltip(tip);
}

void BatteryMonitor::scan_and_init(void) {
	if(con) return;

	/* without a system bus or UPower there is nothing to show; take no room in the panel */
	hide();

	try {
		con = sdbus::createSystemBusConnection();
		upower = sdbus::createProxy(*con, sdbus::ServiceName{UPOWER_SERVICE}, sdbus::ObjectPath{UPOWER_PATH});

		/* get battery devices */
		std::vector<sdbus::ObjectPath> devices;
		upower->callMethod("EnumerateDevices").onInterface(UPOWER_SERVICE)
			.withTimeout(std::chrono::microseconds(BUS_TIMEOUT_US)).storeResultsTo(devices);

		for(const sdbus::ObjectPath &p : devices) {
			Battery b;
			b.path  = p;
			b.proxy = sdbus::createProxy(*con, sdbus::ServiceName{UPOWER_SERVICE}, sdbus::ObjectPath{b.path});

			uint32_t type = 0;
			if(!get_property<uint32_t>(*b.proxy, "Type", type) || type != UPOWER_TYPE_BATTERY)
				continue;

			/*
			 * UPower (since 0.99) reports device changes with the standard PropertiesChanged signal,
			 * whose first argument is the interface whose properties changed; the proxy filters by path
			 */
			b.proxy->uponSignal("PropertiesChanged").onInterface("org.freedesktop.DBus.Properties")
				.call([this](const std::string &iface, const std::map<std::string, sdbus::Variant> &,
							 const std::vector<std::string> &) {
					if(iface == UPOWER_INTERFACE)
						update_icon_and_tooltip();
				});

			batts.push_back(std::move(b));
		}
	} catch(const sdbus::Error &e) {
		E_DEBUG(E_STRLOC ": UPower not available: %s\n", e.getMessage().c_str());
		batts.clear();
		upower.reset();
		con.reset();
		return;
	}

	/* desktops and virtual machines have no battery */
	if(batts.empty()) {
		upower.reset();
		con.reset();
		return;
	}

	show();
	update_icon_and_tooltip();

	/* ready to receive signals; the connection is driven by the FLTK loop */
	loop.reset(new edelib::SdbusFltk(*con));
}

int BatteryMonitor::update_icon_and_tooltip(void) {
	/* in case connection failed somehow */
	if(!con) {
		label("0");
		return 0;
	}

	E_RETURN_VAL_IF_FAIL(batts.size() > 0, 0);
	double p = 0, ret = 0;

	if(batts.size() == 1) {
		E_RETURN_VAL_IF_FAIL(get_percentage(batts.front(), ret), 0);
		p = ret;
		tooltip_printf(_("Battery %s: %i%%"), get_state_str(batts.front()), (int)ret);
	} else {
		for(const Battery &b : batts) {
			if(!get_percentage(b, ret)) continue;
			p += ret;
		}

		p /= batts.size();
		tooltip_printf(_("%i batteries: %i%%"), (int)batts.size(), (int)p);
	}

	set_icon(p);
	/* returning state is mainly for the signal handler */
	return 1;
}

void BatteryMonitor::set_icon(double percentage) {
	if(E_UNLIKELY(IconLoader::inited() == false)) {
		char buf[8];

		snprintf(buf, sizeof(buf), "%i%%", (int)percentage);
		copy_label(buf);
		return;
	}

	const char *icon = (percentage >= BATTERY_MIN) ? BATTERY_IMG : BATTERY_CAUTION_IMG;
	/* small check to prevent image loading when not needed */
	if(icon == bimg) return;

	IconLoader::set(this, icon, ICON_SIZE_SMALL);
	bimg = icon;
}

EDE_PANEL_APPLET_EXPORT (
 BatteryMonitor, 
 EDE_PANEL_APPLET_OPTION_ALIGN_RIGHT,
 "Battery monitor",
 "0.1",
 "empty",
 "Sanel Zukan"
)
