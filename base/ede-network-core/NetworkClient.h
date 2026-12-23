// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * NetworkManager over D-Bus, for the network applet and the connections dialog.
 *
 * read() returns the whole state in one snapshot (ObjectManager, so one call for every object
 * plus one per saved connection). Actions are asynchronous: they never block the caller and
 * report through a callback, which runs when the owner of the connection processes it (with
 * edelib::SdbusFltk, inside the FLTK loop). The library shows no text of its own.
 */
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include <sdbus-c++/sdbus-c++.h>

namespace ednet {

using Properties = std::map<std::string, sdbus::Variant>;
using Settings = std::map<std::string, Properties>; /* setting name -> key -> value */

enum class Security {
	Open,       /* no password */
	Owe,        /* encrypted without a password */
	Password,   /* WPA/WPA2 personal */
	Sae,        /* WPA3 personal */
	Enterprise, /* 802.1X: not set up from here */
	Wep         /* obsolete: not set up from here */
};

enum class DeviceKind { Ethernet, Wifi, Other };

/* values of NMDeviceState and NMActiveConnectionState that the programs look at */
constexpr uint32_t DEVICE_UNAVAILABLE = 20;
constexpr uint32_t DEVICE_DISCONNECTED = 30;
constexpr uint32_t DEVICE_ACTIVATED = 100;
constexpr uint32_t ACTIVE_ACTIVATING = 1;
constexpr uint32_t ACTIVE_ACTIVATED = 2;

struct Device {
	std::string path, interface, active; /* active: active connection path or empty */
	DeviceKind kind = DeviceKind::Other;
	uint32_t state = 0;
	std::string address, gateway; /* first IPv4 address as a.b.c.d/n */
	std::vector<std::string> dns;
};

struct Saved {
	std::string path, uuid, id, type; /* type as NetworkManager names it */
	std::string ssid;                 /* Wi-Fi only, raw bytes */
	bool autoconnect = true;
	std::string active;               /* active connection path or empty */
	uint32_t state = 0;               /* NMActiveConnectionState */
	bool is_vpn() const { return type == "vpn" || type == "wireguard"; }
	bool is_wifi() const { return type == "802-11-wireless"; }
	bool is_wired() const { return type == "802-3-ethernet"; }
};

struct WifiNetwork {
	std::string ssid;          /* raw bytes, never empty (hidden networks are left out) */
	std::string ap, device;    /* the strongest access point and its device */
	uint8_t strength = 0;      /* 0..100 */
	Security security = Security::Open;
	std::string saved;         /* path of a saved connection for this SSID, or empty */
	std::string active;        /* active connection path if in use */
	uint32_t state = 0;
};

struct Snapshot {
	bool running = false; /* NetworkManager answers */
	bool wifi_enabled = false;
	bool wifi_hardware_enabled = false;
	bool has_wifi = false;
	std::string primary; /* active connection path of the default route */
	std::vector<Device> devices;
	std::vector<Saved> saved;
	std::vector<WifiNetwork> networks; /* active first, then by signal */

	const Saved *find_saved(const std::string &path) const;
	const WifiNetwork *find_network(const std::string &ssid) const;
};

/* what the dialog can change in a saved connection */
struct Edit {
	std::string id;
	bool autoconnect = true;
	bool manual = false; /* IPv4: false = automatic (DHCP) */
	std::string address; /* a.b.c.d, manual only */
	unsigned prefix = 24;
	std::string gateway;          /* may be empty */
	std::vector<std::string> dns; /* replaces the automatic ones when not empty */
	std::string password;         /* Wi-Fi: empty keeps the stored one */
};

/* text that is safe to show and to send over D-Bus: invalid UTF-8 and control bytes become '?' */
std::string printable(const std::string &raw);
bool valid_ipv4(const std::string &text);
/* WPA passphrase (8 to 63 characters) or a 64 digit hex key; SAE takes any non empty text */
bool valid_password(const std::string &text, Security security);
/* the fields of Edit that are wrong: "address", "prefix", "gateway", "dns", "password"; or empty */
std::string invalid_field(const Edit &edit, Security security);

/* Edit <-> the settings of a connection; exposed for the tests */
Edit edit_from_settings(const Settings &settings);
void apply_edit(Settings &settings, const Edit &edit);
Settings wifi_settings(const std::string &ssid, Security security, const std::string &password,
                       bool hidden);

class Client {
public:
	/* error: empty on success, otherwise the message of NetworkManager (in English) */
	using Done = std::function<void(const std::string &error)>;
	/* connection and active: the object paths created by connect_new() */
	using Created = std::function<void(const std::string &error, const std::string &connection,
	                                   const std::string &active)>;

	explicit Client(sdbus::IConnection &bus);
	~Client();
	Client(const Client &) = delete;
	Client &operator=(const Client &) = delete;

	/* called on every change NetworkManager announces, also when it starts or stops. Signals
	   come in bursts: wait a moment before calling read() */
	void on_changed(std::function<void()> callback) { changed_ = std::move(callback); }

	Snapshot read();

	void set_wifi_enabled(bool enabled, Done done);
	void scan(const Snapshot &snapshot);
	/* device and object may be empty (VPN, or let NetworkManager choose) */
	void activate(const std::string &connection, const std::string &device,
	              const std::string &object, Done done);
	void deactivate(const std::string &active, Done done);
	void connect_new(const Settings &settings, const std::string &device, const std::string &ap,
	                 Created done);
	void remove(const std::string &connection, Done done);
	/* reads the settings (without secrets); false if the connection is gone */
	bool settings(const std::string &connection, Settings &out);
	void update(const std::string &connection, const Edit &edit, Done done);

private:
	sdbus::IProxy &proxy(const std::string &path);
	void notify();

	sdbus::IConnection &bus_;
	std::map<std::string, std::unique_ptr<sdbus::IProxy>> proxies_;
	std::vector<sdbus::Slot> matches_;
	std::function<void()> changed_;
};

/* runs a program found in PATH with these arguments, without a shell and without waiting */
bool spawn(const std::vector<std::string> &args);

}
