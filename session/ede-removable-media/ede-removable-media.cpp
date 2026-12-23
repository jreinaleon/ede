// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * Removable devices of the EDE session, through udisks2 on the system bus.
 *
 * Without arguments it stays in the background: it mounts what is plugged in (setting
 * "media.automount") and tells the user with a notification. With an action (--open,
 * --mount, --unmount, --eject, --unlock and a block object of udisks2) it does that one
 * thing and exits; the panel applet runs those, so nothing slow happens inside the panel.
 */

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "Udisks.h"

#include <FL/fl_ask.H>

#include <algorithm>
#include <chrono>
#include <poll.h>

#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include <edelib/Db.h>
#include <edelib/Debug.h>
#include <edelib/Ede.h>
#include <edelib/IconLoader.h>
#include <edelib/MessageBox.h>
#include <edelib/Nls.h>
#include <edelib/Run.h>

EDELIB_NS_USING(Db)
EDELIB_NS_USING(IconLoader)
EDELIB_NS_USING(MessageBox)
EDELIB_NS_USING(MSGBOX_INPUT_SECRET)
EDELIB_NS_USING(MSGBOX_BUTTON_RETURN)
EDELIB_NS_USING(MSGBOX_ICON_TYPE_PASSWORD)
EDELIB_NS_USING(run_async)
EDELIB_NS_USING(shell_quote)

/* held by the background process, so there is only one in a session */
#define BUS_NAME "org.equinoxproject.RemovableMedia"

/* signals come in bursts when a drive is plugged in: read the state once they settle */
#define SETTLE std::chrono::milliseconds(500)

#define QUERY_TIMEOUT  std::chrono::seconds(10)
/* unmounting writes out everything still in memory, which takes long on a slow stick;
 * mounting may wait for a password of polkit */
#define ACTION_TIMEOUT std::chrono::minutes(10)

typedef std::map<std::string, sdbus::Variant> Options;

static void notify(const char *icon, const std::string &summary, const std::string &body) {
	/* without a notification server the message is only logged */
	try {
		auto bus = sdbus::createSessionBusConnection();
		auto proxy = sdbus::createProxy(*bus, sdbus::ServiceName{"org.freedesktop.Notifications"},
										sdbus::ObjectPath{"/org/freedesktop/Notifications"});
		std::uint32_t id = 0;
		proxy->callMethod("Notify").onInterface("org.freedesktop.Notifications")
			.withTimeout(QUERY_TIMEOUT)
			.withArguments(std::string(_("Removable devices")), std::uint32_t(0), std::string(icon),
						   summary, body, std::vector<std::string>(), Options(), std::int32_t(-1))
			.storeResultsTo(id);
	} catch(const sdbus::Error &e) {
		E_WARNING(_("Unable to show a notification: %s\n"), e.getMessage().c_str());
		printf("%s: %s\n", summary.c_str(), body.c_str());
	}
}

static const char *icon_of(const udisks::Volume &v) {
	return v.optical ? "media-optical" : "drive-removable-media";
}

static std::string with_name(const char *fmt, const std::string &arg) {
	char buf[1024];
	snprintf(buf, sizeof(buf), fmt, arg.c_str());
	return buf;
}

static udisks::Objects managed_objects(sdbus::IConnection &bus) {
	udisks::Objects objects;
	auto proxy = sdbus::createProxy(bus, sdbus::ServiceName{udisks::SERVICE}, sdbus::ObjectPath{udisks::ROOT});
	proxy->callMethod("GetManagedObjects").onInterface("org.freedesktop.DBus.ObjectManager")
		.withTimeout(QUERY_TIMEOUT).storeResultsTo(objects);
	return objects;
}

static std::unique_ptr<sdbus::IProxy> udisks_object(sdbus::IConnection &bus, const std::string &path) {
	return sdbus::createProxy(bus, sdbus::ServiceName{udisks::SERVICE}, sdbus::ObjectPath{path});
}

/* returns the mount point; \p interactive lets polkit ask for a password */
static std::string mount(sdbus::IConnection &bus, const std::string &path, bool interactive) {
	Options options;
	if(!interactive)
		options.emplace("auth.no_user_interaction", sdbus::Variant(true));

	std::string where;
	udisks_object(bus, path)->callMethod("Mount").onInterface(udisks::FILESYSTEM)
		.withTimeout(ACTION_TIMEOUT).withArguments(options).storeResultsTo(where);
	return where;
}

static void unmount(sdbus::IConnection &bus, const std::string &path) {
	udisks_object(bus, path)->callMethod("Unmount").onInterface(udisks::FILESYSTEM)
		.withTimeout(ACTION_TIMEOUT).withArguments(Options());
}

/* ---------------------------------------------------------------- one action */

static void open_folder(const std::string &where) {
	run_async("ede-launch %s", shell_quote(where.c_str()).c_str());
}

static void eject(sdbus::IConnection &bus, const udisks::Objects &objects, const udisks::Volume &v) {
	udisks::Removal r = udisks::removal(objects, v.drive);

	for(const std::string &path : r.unmount)
		unmount(bus, path);

	for(const std::string &path : r.lock)
		udisks_object(bus, path)->callMethod("Lock").onInterface(udisks::ENCRYPTED)
			.withTimeout(ACTION_TIMEOUT).withArguments(Options());

	auto drive = udisks_object(bus, v.drive);
	if(r.eject)
		drive->callMethod("Eject").onInterface(udisks::DRIVE).withTimeout(ACTION_TIMEOUT).withArguments(Options());

	if(r.power_off) {
		try {
			drive->callMethod("PowerOff").onInterface(udisks::DRIVE).withTimeout(ACTION_TIMEOUT).withArguments(Options());
		} catch(const sdbus::Error &) {
			/* the media is out already (card readers refuse); only a failure if nothing was done */
			if(!r.eject) throw;
		}
	}
}

/* false if the user cancelled */
static bool ask_passphrase(const udisks::Volume &v, std::string &passphrase) {
	std::string text = with_name(_("Passphrase for %s:"), v.name);
	/* '@' starts a symbol in FLTK labels */
	for(std::string::size_type at = 0; (at = text.find('@', at)) != std::string::npos; at += 2)
		text.insert(at, 1, '@');

	MessageBox box(MSGBOX_INPUT_SECRET);
	box.set_icon_from_type(MSGBOX_ICON_TYPE_PASSWORD);
	box.set_text(text.c_str());
	box.add_button(fl_cancel);
	box.add_button(fl_ok, MSGBOX_BUTTON_RETURN);

	if(box.run() != 1 || !box.get_input() || !box.get_input()[0])
		return false;
	passphrase = box.get_input();
	return true;
}

static int run_action(const std::string &action, const std::string &path) {
	udisks::Volume v;

	try {
		auto bus = sdbus::createSystemBusConnection();
		udisks::Objects objects = managed_objects(*bus);

		bool found = false;
		for(const udisks::Volume &it : udisks::volumes(objects)) {
			if(it.path == path) {
				v = it;
				found = true;
				break;
			}
		}

		/* only removable drives: this program never touches the disks of the system */
		if(!found) {
			E_WARNING(_("%s is not a volume of a removable drive\n"), path.c_str());
			return 1;
		}

		if(action == "--mount") {
			if(v.mountpoint.empty())
				mount(*bus, v.path, true);
		} else if(action == "--open") {
			open_folder(v.mountpoint.empty() ? mount(*bus, v.path, true) : v.mountpoint);
		} else if(action == "--unmount") {
			if(!v.mountpoint.empty())
				unmount(*bus, v.path);
		} else if(action == "--eject") {
			eject(*bus, objects, v);
			notify(icon_of(v), v.name, _("It is now safe to remove it."));
		} else if(action == "--unlock") {
			std::string passphrase, cleartext_path;
			if(!v.locked || !ask_passphrase(v, passphrase))
				return 0;

			sdbus::ObjectPath cleartext;
			udisks_object(*bus, v.path)->callMethod("Unlock").onInterface(udisks::ENCRYPTED)
				.withTimeout(ACTION_TIMEOUT).withArguments(passphrase, Options()).storeResultsTo(cleartext);
			open_folder(mount(*bus, cleartext, true));
		}
	} catch(const sdbus::Error &e) {
		const char *title =
			action == "--eject"   ? _("Unable to eject %s")  :
			action == "--unmount" ? _("Unable to unmount %s") :
			action == "--unlock"  ? _("Unable to unlock %s") : _("Unable to open %s");
		const std::string name = v.name.empty() ? path : v.name;
		/* the summary has one line: the name there, the sentence in the body */
		notify("dialog-error", name, with_name(title, name) + "\n" + e.getMessage());
		return 1;
	}

	return 0;
}

/* ---------------------------------------------------------------- background */

class Watcher {
public:
	Watcher(sdbus::IConnection &bus, bool automount) : bus_(bus), automount_(automount) {
		match_ = bus_.addMatch(udisks::MATCH, [this](sdbus::Message) { schedule(); }, sdbus::return_slot);
		/* udisks restarting empties and fills the list without object signals */
		owner_ = bus_.addMatch("type='signal',sender='org.freedesktop.DBus',member='NameOwnerChanged',"
							   "arg0='org.freedesktop.UDisks2'",
							   [this](sdbus::Message) { schedule(); }, sdbus::return_slot);
		/* what is already there when the session starts is left alone */
		read(known_);
	}

	/* how long poll() may sleep before update() has work, in ms; -1 for ever */
	int timeout() const {
		if(!pending_) return -1;
		auto left = std::chrono::ceil<std::chrono::milliseconds>(due_ - Clock::now()).count();
		return left > 0 ? (int)left : 0;
	}

	void update() {
		if(!pending_ || Clock::now() < due_) return;
		pending_ = false;

		std::map<std::string, udisks::Volume> now;
		if(!read(now)) return;

		/* an encrypted device that is locked again (when ejected) is not a new one */
		std::set<std::string> unlocked;
		for(const auto &[path, v] : known_)
			unlocked.insert(v.backing);

		for(const auto &[path, v] : now)
			if(!known_.contains(path) && !unlocked.contains(path))
				added(v);
		known_ = std::move(now);
	}

private:
	using Clock = std::chrono::steady_clock;

	sdbus::IConnection &bus_;
	bool automount_;
	bool pending_ = false;
	Clock::time_point due_;
	sdbus::Slot match_, owner_;
	std::map<std::string, udisks::Volume> known_;

	void schedule() {
		if(pending_) return;
		pending_ = true;
		due_ = Clock::now() + SETTLE;
	}

	bool read(std::map<std::string, udisks::Volume> &out) {
		try {
			for(udisks::Volume &v : udisks::volumes(managed_objects(bus_)))
				out.emplace(v.path, v);
			return true;
		} catch(const sdbus::Error &e) {
			E_WARNING(_("udisks2 is not available: %s\n"), e.getMessage().c_str());
			return false;
		}
	}

	void added(const udisks::Volume &v) {
		/* unlocked by the user: whoever unlocked it mounts it */
		if(!v.backing.empty()) return;

		if(v.locked) {
			notify(icon_of(v), v.name, _("Encrypted device. Unlock it from the panel."));
			return;
		}

		std::string where = v.mountpoint;
		if(where.empty() && automount_ && v.automount) {
			try {
				where = mount(bus_, v.path, false);
			} catch(const sdbus::Error &e) {
				E_WARNING(_("Unable to mount %s: %s\n"), v.name.c_str(), e.getMessage().c_str());
			}
		}

		notify(icon_of(v), v.name, where.empty() ?
			   std::string(_("Connected. Open it from the panel.")) : with_name(_("Mounted at %s"), where));
	}
};

static int run_daemon() {
	Db db;
	bool automount = db.open_default() && db.get_long("media.automount", 1) != 0;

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
	} catch(const sdbus::Error &e) {
		E_WARNING(_("No system bus: %s\n"), e.getMessage().c_str());
		return 1;
	}

	try {
		Watcher watcher(*system, automount);
		sdbus::IConnection *buses[] = {system.get(), session.get()};

		for(;;) {
			for(sdbus::IConnection *bus : buses)
				while(bus->processPendingEvent())
					;
			watcher.update();

			pollfd fds[4];
			int n = 0, timeout = watcher.timeout();
			for(sdbus::IConnection *bus : buses) {
				const auto data = bus->getEventLoopPollData();
				fds[n++] = {data.fd, data.events, 0};
				fds[n++] = {data.eventFd, POLLIN, 0};

				int ms = data.getPollTimeout();
				if(ms >= 0 && (timeout < 0 || ms < timeout))
					timeout = ms;
			}

			poll(fds, n, timeout);

			/* a closed bus: the session is over */
			if(std::any_of(fds, fds + n, [](const pollfd &p) { return p.revents & (POLLHUP | POLLERR); }))
				return 0;
		}
	} catch(const sdbus::Error &e) {
		/* the connection was lost */
		E_WARNING("%s\n", e.getMessage().c_str());
		return 1;
	}
}

static void help() {
	puts(_("Usage: ede-removable-media [ACTION DEVICE]"));
	puts(_("Mounts removable devices and tells you about them. Without arguments it stays"));
	puts(_("in the background. DEVICE is a block object of udisks2."));
	puts(_("Options:"));
	puts(_("  --open DEVICE     mount it and open its folder"));
	puts(_("  --mount DEVICE    mount it"));
	puts(_("  --unmount DEVICE  unmount it"));
	puts(_("  --eject DEVICE    unmount everything on its drive so it can be removed"));
	puts(_("  --unlock DEVICE   ask for the passphrase of an encrypted device"));
	puts(_("  -h, --help        this help"));
}

int main(int argc, char **argv) {
	EDE_APPLICATION("ede-removable-media");

	if(argc == 1)
		return run_daemon();

	if(argc == 2 && (strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0)) {
		help();
		return 0;
	}

	static const char *actions[] = {"--open", "--mount", "--unmount", "--eject", "--unlock"};
	for(const char *a : actions) {
		if(argc == 3 && strcmp(argv[1], a) == 0) {
			IconLoader::init();
			return run_action(argv[1], argv[2]);
		}
	}

	help();
	return 1;
}
