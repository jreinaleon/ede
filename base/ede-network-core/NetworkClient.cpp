// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "NetworkClient.h"

#include <algorithm>
#include <arpa/inet.h>
#include <chrono>
#include <optional>
#include <sys/wait.h>
#include <unistd.h>

namespace ednet {

namespace {

const char *const SERVICE = "org.freedesktop.NetworkManager";
const char *const ROOT = "/org/freedesktop/NetworkManager";
const char *const SETTINGS_PATH = "/org/freedesktop/NetworkManager/Settings";
const char *const DEVICE_IFACE = "org.freedesktop.NetworkManager.Device";
const char *const WIRELESS_IFACE = "org.freedesktop.NetworkManager.Device.Wireless";
const char *const AP_IFACE = "org.freedesktop.NetworkManager.AccessPoint";
const char *const ACTIVE_IFACE = "org.freedesktop.NetworkManager.Connection.Active";
const char *const IP4_IFACE = "org.freedesktop.NetworkManager.IP4Config";
const char *const SAVED_IFACE = "org.freedesktop.NetworkManager.Settings.Connection";

/* reads of the state: the panel must not hang on a stuck daemon */
constexpr auto READ_TIMEOUT = std::chrono::seconds(2);
/* actions may wait for the password dialog of polkit */
constexpr auto ACTION_TIMEOUT = std::chrono::seconds(120);

using Objects = std::map<sdbus::ObjectPath, std::map<std::string, Properties>>;
using Dicts = std::vector<Properties>;

template <typename T> T value(const Properties &p, const char *key, T fallback = T{}) {
	auto it = p.find(key);
	if(it == p.end() || !it->second.containsValueOfType<T>()) return fallback;
	try {
		return it->second.get<T>();
	} catch(const sdbus::Error &) {
		return fallback;
	}
}

std::string path_value(const Properties &p, const char *key) {
	std::string s = value<sdbus::ObjectPath>(p, key);
	return s == "/" ? std::string() : s;
}

const Properties *find(const Objects &objects, const std::string &path, const char *iface) {
	auto o = objects.find(sdbus::ObjectPath{path});
	if(o == objects.end()) return nullptr;
	auto i = o->second.find(iface);
	return i == o->second.end() ? nullptr : &i->second;
}

std::string bytes(const Properties &p, const char *key) {
	auto v = value<std::vector<uint8_t>>(p, key);
	return std::string(v.begin(), v.end());
}

Security security_of(const Properties &ap) {
	const uint32_t flags = value<uint32_t>(ap, "Flags");
	const uint32_t wpa = value<uint32_t>(ap, "WpaFlags") | value<uint32_t>(ap, "RsnFlags");
	if(wpa & 0x100) return Security::Password; /* also the WPA2/WPA3 transition mode */
	if(wpa & 0x400) return Security::Sae;
	if(wpa & (0x200 | 0x2000)) return Security::Enterprise;
	if(wpa & (0x800 | 0x1000)) return Security::Owe;
	if(flags & 0x1) return Security::Wep;
	return Security::Open;
}

void read_ip4(const Objects &objects, const std::string &path, Device &d) {
	const Properties *ip = find(objects, path, IP4_IFACE);
	if(!ip) return;
	const Dicts addresses = value<Dicts>(*ip, "AddressData");
	if(!addresses.empty())
		d.address = value<std::string>(addresses.front(), "address") + "/" +
		            std::to_string(value<uint32_t>(addresses.front(), "prefix"));
	d.gateway = value<std::string>(*ip, "Gateway");
	for(const Properties &ns : value<Dicts>(*ip, "NameserverData"))
		d.dns.push_back(value<std::string>(ns, "address"));
}

std::string message(const std::optional<sdbus::Error> &e) {
	if(!e) return {};
	std::string m = e->getMessage();
	return m.empty() ? std::string(e->getName()) : m;
}

uint32_t ipv4_number(const std::string &text) {
	in_addr a{};
	inet_pton(AF_INET, text.c_str(), &a);
	return a.s_addr; /* network byte order, as NetworkManager wants it */
}

}

const Saved *Snapshot::find_saved(const std::string &path) const {
	for(const Saved &s : saved)
		if(s.path == path) return &s;
	return nullptr;
}

const WifiNetwork *Snapshot::find_network(const std::string &ssid) const {
	for(const WifiNetwork &n : networks)
		if(n.ssid == ssid) return &n;
	return nullptr;
}

std::string printable(const std::string &raw) {
	std::string out;
	for(size_t i = 0; i < raw.size();) {
		const unsigned char c = raw[i];
		size_t len = c < 0x80 ? 1 : (c >= 0xC2 && c <= 0xDF) ? 2 : (c >= 0xE0 && c <= 0xEF) ? 3
		             : (c >= 0xF0 && c <= 0xF4) ? 4 : 0;
		bool ok = len > 0 && i + len <= raw.size() && !(len == 1 && (c < 0x20 || c == 0x7F));
		for(size_t k = 1; ok && k < len; k++)
			ok = (static_cast<unsigned char>(raw[i + k]) & 0xC0) == 0x80;
		if(ok && len > 2) {
			const unsigned char n = raw[i + 1];
			/* overlong forms, surrogates and beyond U+10FFFF */
			ok = !((c == 0xE0 && n < 0xA0) || (c == 0xED && n > 0x9F) || (c == 0xF0 && n < 0x90) ||
			       (c == 0xF4 && n > 0x8F));
		}
		if(ok) {
			out.append(raw, i, len);
			i += len;
		} else {
			out += '?';
			i++;
		}
	}
	return out;
}

bool valid_ipv4(const std::string &text) {
	in_addr a{};
	return inet_pton(AF_INET, text.c_str(), &a) == 1;
}

bool valid_password(const std::string &text, Security security) {
	if(printable(text) != text) return false;
	if(security == Security::Sae) return !text.empty();
	if(text.size() == 64)
		return text.find_first_not_of("0123456789abcdefABCDEF") == std::string::npos;
	return text.size() >= 8 && text.size() <= 63;
}

std::string invalid_field(const Edit &e, Security security) {
	if(e.manual) {
		if(!valid_ipv4(e.address)) return "address";
		if(e.prefix < 1 || e.prefix > 32) return "prefix";
		if(!e.gateway.empty() && !valid_ipv4(e.gateway)) return "gateway";
	}
	for(const std::string &d : e.dns)
		if(!valid_ipv4(d)) return "dns";
	if(!e.password.empty() && !valid_password(e.password, security)) return "password";
	return {};
}

Edit edit_from_settings(const Settings &s) {
	Edit e;
	if(auto c = s.find("connection"); c != s.end()) {
		e.id = value<std::string>(c->second, "id");
		e.autoconnect = value<bool>(c->second, "autoconnect", true);
	}
	if(auto ip = s.find("ipv4"); ip != s.end()) {
		e.manual = value<std::string>(ip->second, "method") == "manual";
		const Dicts addresses = value<Dicts>(ip->second, "address-data");
		if(!addresses.empty()) {
			e.address = value<std::string>(addresses.front(), "address");
			e.prefix = value<uint32_t>(addresses.front(), "prefix", 24u);
		}
		e.gateway = value<std::string>(ip->second, "gateway");
		for(uint32_t n : value<std::vector<uint32_t>>(ip->second, "dns")) {
			char buf[INET_ADDRSTRLEN];
			if(inet_ntop(AF_INET, &n, buf, sizeof(buf))) e.dns.push_back(buf);
		}
	}
	return e;
}

void apply_edit(Settings &s, const Edit &e) {
	const Edit old = edit_from_settings(s);
	Properties &c = s["connection"];
	c["id"] = sdbus::Variant{printable(e.id)};
	c["autoconnect"] = sdbus::Variant{e.autoconnect};

	/* IPv4 is touched only when it changed, so methods the dialog does not offer
	   (shared, link-local, disabled) survive a change of name */
	if(old.manual != e.manual || old.dns != e.dns ||
	   (e.manual && (old.address != e.address || old.prefix != e.prefix || old.gateway != e.gateway))) {
		Properties &ip = s["ipv4"];
		/* the old forms of these keys take precedence over nothing but confuse Update() */
		for(const char *k : {"addresses", "address-data", "gateway", "dns", "dns-data", "ignore-auto-dns"})
			ip.erase(k);
		ip["method"] = sdbus::Variant{std::string(e.manual ? "manual" : "auto")};
		if(e.manual) {
			Properties a;
			a["address"] = sdbus::Variant{e.address};
			a["prefix"] = sdbus::Variant{static_cast<uint32_t>(e.prefix)};
			ip["address-data"] = sdbus::Variant{Dicts{a}};
			if(!e.gateway.empty()) ip["gateway"] = sdbus::Variant{e.gateway};
			else ip.erase("routes");
		}
		if(!e.dns.empty()) {
			std::vector<uint32_t> dns;
			for(const std::string &d : e.dns) dns.push_back(ipv4_number(d));
			ip["dns"] = sdbus::Variant{dns};
			ip["ignore-auto-dns"] = sdbus::Variant{true};
		}
	}

	if(!e.password.empty() && s.count("802-11-wireless-security"))
		s["802-11-wireless-security"]["psk"] = sdbus::Variant{e.password};
}

Settings wifi_settings(const std::string &ssid, Security security, const std::string &password,
                       bool hidden) {
	Settings s;
	s["connection"]["id"] = sdbus::Variant{printable(ssid)};
	s["connection"]["type"] = sdbus::Variant{std::string("802-11-wireless")};
	s["802-11-wireless"]["ssid"] = sdbus::Variant{std::vector<uint8_t>(ssid.begin(), ssid.end())};
	if(hidden) s["802-11-wireless"]["hidden"] = sdbus::Variant{true};
	if(security == Security::Password || security == Security::Sae) {
		s["802-11-wireless-security"]["key-mgmt"] =
			sdbus::Variant{std::string(security == Security::Sae ? "sae" : "wpa-psk")};
		s["802-11-wireless-security"]["psk"] = sdbus::Variant{password};
	} else if(security == Security::Owe) {
		s["802-11-wireless-security"]["key-mgmt"] = sdbus::Variant{std::string("owe")};
	}
	return s;
}

Client::Client(sdbus::IConnection &bus) : bus_(bus) {
	auto watch = [this](const std::string &match) {
		try {
			matches_.push_back(bus_.addMatch(match, [this](sdbus::Message m) {
				/* only signals that can change the state (a test daemon sends others) */
				const std::string iface = m.getInterfaceName() ? m.getInterfaceName() : "";
				if(iface.starts_with(SERVICE) || iface == "org.freedesktop.DBus.Properties" ||
				   iface == "org.freedesktop.DBus.ObjectManager" || iface == "org.freedesktop.DBus")
					notify();
			}, sdbus::return_slot));
		} catch(const sdbus::Error &) {
			/* without the signal the state is still read when the user looks */
		}
	};
	watch("type='signal',sender='org.freedesktop.NetworkManager'");
	watch("type='signal',sender='org.freedesktop.DBus',member='NameOwnerChanged',"
	      "arg0='org.freedesktop.NetworkManager'");
}

Client::~Client() = default;

void Client::notify() {
	if(changed_) changed_();
}

sdbus::IProxy &Client::proxy(const std::string &path) {
	auto &p = proxies_[path];
	if(!p) p = sdbus::createProxy(bus_, sdbus::ServiceName{SERVICE}, sdbus::ObjectPath{path});
	return *p;
}

bool Client::settings(const std::string &connection, Settings &out) {
	out.clear(); /* sdbus-c++ adds to a map, it does not replace it */
	try {
		proxy(connection).callMethod("GetSettings").onInterface(SAVED_IFACE)
			.withTimeout(READ_TIMEOUT).storeResultsTo(out);
		return true;
	} catch(const sdbus::Error &) {
		return false;
	}
}

Snapshot Client::read() {
	Snapshot s;
	Objects objects;
	try {
		proxy("/org/freedesktop").callMethod("GetManagedObjects")
			.onInterface("org.freedesktop.DBus.ObjectManager")
			.withTimeout(READ_TIMEOUT).storeResultsTo(objects);
	} catch(const sdbus::Error &) {
		return s;
	}

	const Properties *nm = find(objects, ROOT, SERVICE);
	if(!nm) return s;
	s.running = true;
	s.wifi_enabled = value<bool>(*nm, "WirelessEnabled");
	s.wifi_hardware_enabled = value<bool>(*nm, "WirelessHardwareEnabled");
	s.primary = path_value(*nm, "PrimaryConnection");

	/* active connections, by the saved connection they come from */
	std::map<std::string, std::pair<std::string, uint32_t>> active;
	for(const auto &[path, ifaces] : objects)
		if(auto a = ifaces.find(ACTIVE_IFACE); a != ifaces.end())
			active[path_value(a->second, "Connection")] = {path, value<uint32_t>(a->second, "State")};

	for(const auto &[path, ifaces] : objects) {
		if(!ifaces.count(SAVED_IFACE)) continue;
		Settings st;
		if(!settings(path, st)) continue;
		Saved c;
		c.path = path;
		const Properties &conn = st["connection"];
		c.id = printable(value<std::string>(conn, "id"));
		c.uuid = value<std::string>(conn, "uuid");
		c.type = value<std::string>(conn, "type");
		c.autoconnect = value<bool>(conn, "autoconnect", true);
		if(c.type == "loopback") continue;
		if(c.is_wifi()) c.ssid = bytes(st["802-11-wireless"], "ssid");
		if(auto a = active.find(c.path); a != active.end()) {
			c.active = a->second.first;
			c.state = a->second.second;
		}
		s.saved.push_back(std::move(c));
	}
	std::sort(s.saved.begin(), s.saved.end(),
	          [](const Saved &a, const Saved &b) { return a.id < b.id; });

	std::map<std::string, WifiNetwork> networks;
	for(const auto &[path, ifaces] : objects) {
		auto dev = ifaces.find(DEVICE_IFACE);
		if(dev == ifaces.end() || !value<bool>(dev->second, "Managed", true)) continue;
		const uint32_t type = value<uint32_t>(dev->second, "DeviceType");
		Device d;
		d.path = path;
		d.interface = printable(value<std::string>(dev->second, "Interface"));
		/* 1 is Ethernet and 20 veth, the cable of a container or a virtual machine */
		d.kind = type == 1 || type == 20 ? DeviceKind::Ethernet : type == 2 ? DeviceKind::Wifi : DeviceKind::Other;
		d.state = value<uint32_t>(dev->second, "State");
		d.active = path_value(dev->second, "ActiveConnection");
		read_ip4(objects, path_value(dev->second, "Ip4Config"), d);
		/* bridges, tunnels and the like only matter while they carry something */
		if(d.kind == DeviceKind::Other) continue;
		s.devices.push_back(d);

		if(d.kind != DeviceKind::Wifi) continue;
		s.has_wifi = true;
		auto wifi = ifaces.find(WIRELESS_IFACE);
		if(wifi == ifaces.end()) continue;
		const std::string current = path_value(wifi->second, "ActiveAccessPoint");
		for(const sdbus::ObjectPath &ap_path :
		    value<std::vector<sdbus::ObjectPath>>(wifi->second, "AccessPoints")) {
			const Properties *ap = find(objects, ap_path, AP_IFACE);
			if(!ap) continue;
			const std::string ssid = bytes(*ap, "Ssid");
			if(ssid.empty()) continue;
			const uint8_t strength = value<uint8_t>(*ap, "Strength");
			const bool used = ap_path == current && !d.active.empty();
			WifiNetwork &n = networks[ssid];
			/* one line per name: the access point in use, or the strongest one */
			if(n.ssid.empty() || used || (n.active.empty() && strength > n.strength)) {
				n.ssid = ssid;
				n.ap = ap_path;
				n.device = d.path;
				n.strength = strength;
				n.security = security_of(*ap);
			}
			if(used) {
				n.active = d.active;
				const Properties *a = find(objects, d.active, ACTIVE_IFACE);
				n.state = a ? value<uint32_t>(*a, "State") : 0;
			}
		}
	}
	std::sort(s.devices.begin(), s.devices.end(),
	          [](const Device &a, const Device &b) { return a.interface < b.interface; });

	for(auto &[ssid, n] : networks) {
		for(const Saved &c : s.saved) {
			if(c.ssid != ssid) continue;
			if(n.saved.empty() || !c.active.empty()) n.saved = c.path;
			/* also while it connects, when the card has no access point yet */
			if(!c.active.empty()) {
				n.active = c.active;
				n.state = c.state;
			}
		}
		s.networks.push_back(n);
	}
	std::stable_sort(s.networks.begin(), s.networks.end(),
	                 [](const WifiNetwork &a, const WifiNetwork &b) {
		                 if(a.active.empty() != b.active.empty()) return !a.active.empty();
		                 return a.strength > b.strength;
	                 });
	return s;
}

void Client::set_wifi_enabled(bool enabled, Done done) {
	try {
		proxy(ROOT).callMethodAsync("Set").onInterface("org.freedesktop.DBus.Properties")
			.withTimeout(ACTION_TIMEOUT)
			.withArguments(std::string(SERVICE), std::string("WirelessEnabled"), sdbus::Variant{enabled})
			.uponReplyInvoke([done](std::optional<sdbus::Error> e) { done(message(e)); });
	} catch(const sdbus::Error &e) {
		done(message(e));
	}
}

void Client::scan(const Snapshot &snapshot) {
	for(const Device &d : snapshot.devices) {
		if(d.kind != DeviceKind::Wifi) continue;
		try {
			/* refused if a scan ran a moment ago: nothing to report */
			proxy(d.path).callMethodAsync("RequestScan").onInterface(WIRELESS_IFACE)
				.withArguments(Properties{})
				.uponReplyInvoke([](std::optional<sdbus::Error>) {});
		} catch(const sdbus::Error &) {
		}
	}
}

void Client::activate(const std::string &connection, const std::string &device,
                      const std::string &object, Done done) {
	auto path = [](const std::string &p) { return sdbus::ObjectPath{p.empty() ? "/" : p}; };
	try {
		proxy(ROOT).callMethodAsync("ActivateConnection").onInterface(SERVICE)
			.withTimeout(ACTION_TIMEOUT)
			.withArguments(path(connection), path(device), path(object))
			.uponReplyInvoke([done](std::optional<sdbus::Error> e, const sdbus::ObjectPath &) {
				done(message(e));
			});
	} catch(const sdbus::Error &e) {
		done(message(e));
	}
}

void Client::deactivate(const std::string &active, Done done) {
	try {
		proxy(ROOT).callMethodAsync("DeactivateConnection").onInterface(SERVICE)
			.withTimeout(ACTION_TIMEOUT).withArguments(sdbus::ObjectPath{active})
			.uponReplyInvoke([done](std::optional<sdbus::Error> e) { done(message(e)); });
	} catch(const sdbus::Error &e) {
		done(message(e));
	}
}

void Client::connect_new(const Settings &settings, const std::string &device, const std::string &ap,
                         Created done) {
	try {
		proxy(ROOT).callMethodAsync("AddAndActivateConnection").onInterface(SERVICE)
			.withTimeout(ACTION_TIMEOUT)
			.withArguments(settings, sdbus::ObjectPath{device.empty() ? "/" : device},
			               sdbus::ObjectPath{ap.empty() ? "/" : ap})
			.uponReplyInvoke([done](std::optional<sdbus::Error> e, const sdbus::ObjectPath &connection,
			                        const sdbus::ObjectPath &active) {
				done(message(e), connection, active);
			});
	} catch(const sdbus::Error &e) {
		done(message(e), {}, {});
	}
}

void Client::remove(const std::string &connection, Done done) {
	try {
		proxy(connection).callMethodAsync("Delete").onInterface(SAVED_IFACE)
			.withTimeout(ACTION_TIMEOUT)
			.uponReplyInvoke([done](std::optional<sdbus::Error> e) { done(message(e)); });
	} catch(const sdbus::Error &e) {
		done(message(e));
	}
}

void Client::update(const std::string &connection, const Edit &edit, Done done) {
	Settings s;
	if(!settings(connection, s)) {
		done("The connection no longer exists");
		return;
	}
	/* Update() replaces the whole profile and GetSettings() leaves the secrets out: without
	   reading them here, saving a new name would forget the Wi-Fi password or the VPN key */
	for(const char *name : {"802-11-wireless-security", "802-1x", "vpn", "wireguard", "pppoe", "gsm"}) {
		if(!s.count(name)) continue;
		try {
			Settings secrets;
			proxy(connection).callMethod("GetSecrets").onInterface(SAVED_IFACE)
				.withTimeout(READ_TIMEOUT).withArguments(std::string(name)).storeResultsTo(secrets);
			for(const auto &[group, keys] : secrets)
				for(const auto &[key, v] : keys) s[group][key] = v;
		} catch(const sdbus::Error &e) {
			/* a profile without secrets says so with an error; anything else must stop the save */
			if(std::string(e.getName()).find("NoSecrets") == std::string::npos &&
			   std::string(e.getName()).find("SettingNotFound") == std::string::npos) {
				done(message(e));
				return;
			}
		}
	}
	apply_edit(s, edit);
	try {
		proxy(connection).callMethodAsync("Update").onInterface(SAVED_IFACE)
			.withTimeout(ACTION_TIMEOUT).withArguments(s)
			.uponReplyInvoke([done](std::optional<sdbus::Error> e) { done(message(e)); });
	} catch(const sdbus::Error &e) {
		done(message(e));
	}
}

bool spawn(const std::vector<std::string> &args) {
	if(args.empty()) return false;
	std::vector<char *> argv;
	for(const std::string &a : args) argv.push_back(const_cast<char *>(a.c_str()));
	argv.push_back(nullptr);

	/* two forks: the program is adopted by init and leaves no zombie in the panel */
	const pid_t child = fork();
	if(child < 0) return false;
	if(child == 0) {
		if(fork() == 0) {
			execvp(argv[0], argv.data());
			_exit(127);
		}
		_exit(0);
	}
	int status = 0;
	waitpid(child, &status, 0);
	return true;
}

}
