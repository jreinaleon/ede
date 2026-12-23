// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * BlueZ over D-Bus, for the Bluetooth applet and the devices dialog.
 *
 * read() returns the whole state in one GetManagedObjects call. Actions are asynchronous: they
 * never block the caller and report through a callback, which runs when the owner of the
 * connection processes it (with edelib::SdbusFltk, inside the FLTK loop). Agent answers the
 * questions of BlueZ while a device is paired. The library shows no text of its own.
 */
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include <sdbus-c++/sdbus-c++.h>

namespace edblue {

struct Adapter {
	std::string path, address, name;
	bool powered = false, discoverable = false, discovering = false;
};

struct Device {
	std::string path, adapter, address;
	std::string name; /* alias, safe to show */
	std::string icon; /* freedesktop icon name BlueZ guesses, may be empty */
	bool named = false; /* the device told its name (otherwise name is its address) */
	bool paired = false, trusted = false, connected = false, blocked = false;
	bool in_range = false; /* seen by the discovery that is running */
	int battery = -1; /* percentage, -1 unknown */
};

struct Snapshot {
	bool running = false; /* BlueZ answers */
	bool has_adapter = false;
	Adapter adapter;             /* the powered one, else the first */
	std::vector<Device> devices; /* of that adapter: connected, then paired, then in range */

	const Device *find(const std::string &path) const;
};

/* text that is safe to show: invalid UTF-8 and control bytes become '?' */
std::string printable(const std::string &raw);
/* a legacy PIN: 1 to 16 characters */
bool valid_pin(const std::string &text);
/* a passkey: 1 to 6 digits */
bool valid_passkey(const std::string &text);
/* six digits, as BlueZ means them ("000123") */
std::string passkey_text(uint32_t passkey);
/* connected first, then paired, then in range, then by name: a list that does not jump with
   every change of signal */
bool device_before(const Device &a, const Device &b);

class Client {
public:
	/* error: empty on success, otherwise the message of BlueZ (in English) */
	using Done = std::function<void(const std::string &error)>;

	explicit Client(sdbus::IConnection &bus);
	~Client();
	Client(const Client &) = delete;
	Client &operator=(const Client &) = delete;

	/* called on every change BlueZ announces, also when it starts or stops. Signals come in
	   bursts: wait a moment before calling read() */
	void on_changed(std::function<void()> callback) { changed_ = std::move(callback); }

	Snapshot read();

	void set_powered(const std::string &adapter, bool on, Done done);
	void set_discoverable(const std::string &adapter, bool on, Done done);
	/* BlueZ stops the search by itself when this program leaves the bus */
	void start_discovery(const std::string &adapter, Done done);
	void stop_discovery(const std::string &adapter, Done done);
	/* pairs, then trusts and tries to connect the device; done runs once, at the end, and
	   reports the pairing (a failed connection is not an error) */
	void pair(const std::string &device, Done done);
	void cancel_pairing(const std::string &device);
	void connect(const std::string &device, Done done);
	void disconnect(const std::string &device, Done done);
	/* forgets the device */
	void remove(const std::string &adapter, const std::string &device, Done done);

private:
	sdbus::IProxy &proxy(const std::string &path);
	void call(const std::string &path, const char *iface, const char *method, Done done);
	void set(const std::string &path, const char *iface, const char *property, bool value, Done done);
	void notify();

	sdbus::IConnection &bus_;
	std::map<std::string, std::unique_ptr<sdbus::IProxy>> proxies_;
	std::vector<sdbus::Slot> matches_;
	std::function<void()> changed_;
};

/* a question of BlueZ about a device that is being paired */
struct Question {
	enum class Kind {
		Confirm,     /* does the device show this passkey? yes or no */
		Pin,         /* type the PIN of the device */
		Passkey,     /* type the passkey the device shows */
		ShowPin,     /* type this PIN on the device (no answer) */
		ShowPasskey, /* type this passkey on the device (no answer; comes again while typing) */
		Authorize    /* may this device pair or use a service? yes or no */
	};
	Kind kind = Kind::Confirm;
	std::string device; /* object path */
	std::string code;   /* passkey or PIN to show */
};

/* accepted false refuses; value is the PIN or passkey asked for */
using Answer = std::function<void(bool accepted, const std::string &value)>;

class Agent {
public:
	/* ask: a new question; answer is empty for the Show kinds. cancel: BlueZ withdrew it.
	   Both run inside a D-Bus handler: do nothing that blocks */
	using Ask = std::function<void(const Question &question, Answer answer)>;

	Agent(sdbus::IConnection &bus, Ask ask, std::function<void()> cancel);
	~Agent();
	Agent(const Agent &) = delete;
	Agent &operator=(const Agent &) = delete;

	/* registers as the default agent; call again when BlueZ starts. Calls are blocking but
	   short; false if BlueZ is not there */
	bool enroll();

private:
	bool from_bluez();

	sdbus::IConnection &bus_;
	Ask ask_;
	std::function<void()> cancel_;
	std::unique_ptr<sdbus::IObject> object_;
	std::unique_ptr<sdbus::IProxy> manager_, daemon_;
};

/* runs a program found in PATH with these arguments, without a shell and without waiting */
bool spawn(const std::vector<std::string> &args);

}
