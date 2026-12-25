// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "BluetoothClient.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <optional>
#include <sys/wait.h>
#include <unistd.h>

namespace edblue {

namespace {

const char *const SERVICE = "org.bluez";
const char *const ADAPTER_IFACE = "org.bluez.Adapter1";
const char *const DEVICE_IFACE = "org.bluez.Device1";
const char *const BATTERY_IFACE = "org.bluez.Battery1";
const char *const AGENT_IFACE = "org.bluez.Agent1";
const char *const AGENT_PATH = "/org/ede/bluetooth/agent";

/* reads of the state: the panel must not hang on a stuck daemon */
constexpr auto READ_TIMEOUT = std::chrono::seconds(2);
/* pairing waits for the user on both sides */
constexpr auto ACTION_TIMEOUT = std::chrono::seconds(120);

using Properties = std::map<std::string, sdbus::Variant>;
using Objects = std::map<sdbus::ObjectPath, std::map<std::string, Properties>>;

template <typename T> T value(const Properties &p, const char *key, T fallback = T{}) {
	auto it = p.find(key);
	if(it == p.end() || !it->second.containsValueOfType<T>()) return fallback;
	try {
		return it->second.get<T>();
	} catch(const sdbus::Error &) {
		return fallback;
	}
}

std::string message(const std::optional<sdbus::Error> &e) {
	if(!e) return {};
	std::string m = e->getMessage();
	return m.empty() ? std::string(e->getName()) : m;
}

sdbus::Error rejected() {
	return sdbus::Error{sdbus::Error::Name{"org.bluez.Error.Rejected"}, "Rejected"};
}

}

const Device *Snapshot::find(const std::string &path) const {
	for(const Device &d : devices)
		if(d.path == path) return &d;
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

bool valid_pin(const std::string &text) {
	return !text.empty() && text.size() <= 16 && printable(text) == text;
}

bool valid_passkey(const std::string &text) {
	return !text.empty() && text.size() <= 6 &&
	       text.find_first_not_of("0123456789") == std::string::npos;
}

std::string passkey_text(uint32_t passkey) {
	char buf[16];
	std::snprintf(buf, sizeof(buf), "%06u", passkey);
	return buf;
}

bool device_before(const Device &a, const Device &b) {
	if(a.connected != b.connected) return a.connected;
	if(a.paired != b.paired) return a.paired;
	if(!a.paired) {
		if(a.in_range != b.in_range) return a.in_range;
	}
	if(a.name != b.name) return a.name < b.name;
	return a.address < b.address;
}

/* ---------------------------------------------------------------- client */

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
	watch("type='signal',sender='org.bluez'");
	watch("type='signal',sender='org.freedesktop.DBus',member='NameOwnerChanged',arg0='org.bluez'");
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

Snapshot Client::read() {
	Snapshot s;
	Objects objects;
	try {
		/*
		 * Asked first: a call to a BlueZ that is not running makes the bus try to start it,
		 * and without an adapter it never starts, so the call only ends at its timeout and
		 * the panel appears that much later. NameOwnerChanged says when it does start.
		 */
		bool owned = false;
		sdbus::createProxy(bus_, sdbus::ServiceName{"org.freedesktop.DBus"},
		                   sdbus::ObjectPath{"/org/freedesktop/DBus"})
			->callMethod("NameHasOwner").onInterface("org.freedesktop.DBus")
			.withTimeout(READ_TIMEOUT).withArguments(std::string(SERVICE)).storeResultsTo(owned);
		if(!owned) return s;

		proxy("/").callMethod("GetManagedObjects").onInterface("org.freedesktop.DBus.ObjectManager")
			.withTimeout(READ_TIMEOUT).storeResultsTo(objects);
	} catch(const sdbus::Error &) {
		return s;
	}
	s.running = true;

	for(const auto &[path, ifaces] : objects) {
		auto a = ifaces.find(ADAPTER_IFACE);
		if(a == ifaces.end()) continue;
		const bool powered = value<bool>(a->second, "Powered");
		if(s.has_adapter && (s.adapter.powered || !powered)) continue;
		s.has_adapter = true;
		s.adapter.path = path;
		s.adapter.address = printable(value<std::string>(a->second, "Address"));
		s.adapter.name = printable(value<std::string>(a->second, "Alias"));
		s.adapter.powered = powered;
		s.adapter.discoverable = value<bool>(a->second, "Discoverable");
		s.adapter.discovering = value<bool>(a->second, "Discovering");
	}
	if(!s.has_adapter) return s;

	for(const auto &[path, ifaces] : objects) {
		auto dev = ifaces.find(DEVICE_IFACE);
		if(dev == ifaces.end()) continue;
		const Properties &p = dev->second;
		if(value<sdbus::ObjectPath>(p, "Adapter") != s.adapter.path) continue;
		Device d;
		d.path = path;
		d.adapter = s.adapter.path;
		d.address = printable(value<std::string>(p, "Address"));
		d.named = p.count("Name") != 0;
		d.name = printable(value<std::string>(p, "Alias"));
		if(d.name.empty()) d.name = d.address;
		d.icon = printable(value<std::string>(p, "Icon"));
		d.paired = value<bool>(p, "Paired");
		d.trusted = value<bool>(p, "Trusted");
		d.connected = value<bool>(p, "Connected");
		d.blocked = value<bool>(p, "Blocked");
		d.in_range = p.count("RSSI") != 0;
		if(auto b = ifaces.find(BATTERY_IFACE); b != ifaces.end() && b->second.count("Percentage"))
			d.battery = std::min<int>(value<uint8_t>(b->second, "Percentage"), 100);
		s.devices.push_back(std::move(d));
	}
	std::sort(s.devices.begin(), s.devices.end(), device_before);
	return s;
}

void Client::call(const std::string &path, const char *iface, const char *method, Done done) {
	try {
		proxy(path).callMethodAsync(method).onInterface(iface).withTimeout(ACTION_TIMEOUT)
			.uponReplyInvoke([done](std::optional<sdbus::Error> e) { done(message(e)); });
	} catch(const sdbus::Error &e) {
		done(message(e));
	}
}

void Client::set(const std::string &path, const char *iface, const char *property, bool v, Done done) {
	try {
		proxy(path).callMethodAsync("Set").onInterface("org.freedesktop.DBus.Properties")
			.withTimeout(ACTION_TIMEOUT)
			.withArguments(std::string(iface), std::string(property), sdbus::Variant{v})
			.uponReplyInvoke([done](std::optional<sdbus::Error> e) { done(message(e)); });
	} catch(const sdbus::Error &e) {
		done(message(e));
	}
}

void Client::set_powered(const std::string &adapter, bool on, Done done) {
	set(adapter, ADAPTER_IFACE, "Powered", on, std::move(done));
}

void Client::set_discoverable(const std::string &adapter, bool on, Done done) {
	set(adapter, ADAPTER_IFACE, "Discoverable", on, std::move(done));
}

void Client::start_discovery(const std::string &adapter, Done done) {
	call(adapter, ADAPTER_IFACE, "StartDiscovery", std::move(done));
}

void Client::stop_discovery(const std::string &adapter, Done done) {
	call(adapter, ADAPTER_IFACE, "StopDiscovery", std::move(done));
}

void Client::pair(const std::string &device, Done done) {
	call(device, DEVICE_IFACE, "Pair", [this, device, done](const std::string &error) {
		if(!error.empty()) {
			done(error);
			return;
		}
		/* trusted: it may reconnect later without asking */
		set(device, DEVICE_IFACE, "Trusted", true, [this, device, done](const std::string &e) {
			if(!e.empty()) done(e);
			/* a device with nothing to connect to (most phones) is paired all the same */
			else connect(device, [done](const std::string &) { done({}); });
		});
	});
}

void Client::cancel_pairing(const std::string &device) {
	call(device, DEVICE_IFACE, "CancelPairing", [](const std::string &) {});
}

void Client::connect(const std::string &device, Done done) {
	call(device, DEVICE_IFACE, "Connect", std::move(done));
}

void Client::disconnect(const std::string &device, Done done) {
	call(device, DEVICE_IFACE, "Disconnect", std::move(done));
}

void Client::remove(const std::string &adapter, const std::string &device, Done done) {
	try {
		proxy(adapter).callMethodAsync("RemoveDevice").onInterface(ADAPTER_IFACE)
			.withTimeout(ACTION_TIMEOUT).withArguments(sdbus::ObjectPath{device})
			.uponReplyInvoke([done](std::optional<sdbus::Error> e) { done(message(e)); });
	} catch(const sdbus::Error &e) {
		done(message(e));
	}
}

/* ---------------------------------------------------------------- agent */

Agent::Agent(sdbus::IConnection &bus, Ask ask, std::function<void()> cancel)
    : bus_(bus), ask_(std::move(ask)), cancel_(std::move(cancel)) {
	object_ = sdbus::createObject(bus_, sdbus::ObjectPath{AGENT_PATH});
	manager_ = sdbus::createProxy(bus_, sdbus::ServiceName{SERVICE}, sdbus::ObjectPath{"/org/bluez"});
	daemon_ = sdbus::createProxy(bus_, sdbus::ServiceName{"org.freedesktop.DBus"},
	                             sdbus::ObjectPath{"/org/freedesktop/DBus"});

	using Kind = Question::Kind;
	/* any program of the system bus can call us: only BlueZ may open a question */
	auto yes_no = [this](Kind kind, const sdbus::ObjectPath &device, std::string code,
	                     sdbus::Result<> &&result) {
		if(!from_bluez()) {
			result.returnError(rejected());
			return;
		}
		auto reply = std::make_shared<sdbus::Result<>>(std::move(result));
		ask_({kind, device, std::move(code)}, [reply](bool accepted, const std::string &) {
			if(accepted) reply->returnResults();
			else reply->returnError(rejected());
		});
	};
	auto show = [this](Kind kind, const sdbus::ObjectPath &device, std::string code) {
		if(!from_bluez()) throw rejected();
		ask_({kind, device, std::move(code)}, {});
	};

	object_->addVTable(
		sdbus::registerMethod("Release").implementedAs([this]() {
			if(from_bluez()) cancel_();
		}),
		sdbus::registerMethod("Cancel").implementedAs([this]() {
			if(from_bluez()) cancel_();
		}),
		sdbus::registerMethod("RequestPinCode").implementedAs(
			[this](sdbus::Result<std::string> &&result, sdbus::ObjectPath device) {
				if(!from_bluez()) {
					result.returnError(rejected());
					return;
				}
				auto reply = std::make_shared<sdbus::Result<std::string>>(std::move(result));
				ask_({Kind::Pin, device, {}}, [reply](bool accepted, const std::string &v) {
					if(accepted && valid_pin(v)) reply->returnResults(v);
					else reply->returnError(rejected());
				});
			}),
		sdbus::registerMethod("RequestPasskey").implementedAs(
			[this](sdbus::Result<uint32_t> &&result, sdbus::ObjectPath device) {
				if(!from_bluez()) {
					result.returnError(rejected());
					return;
				}
				auto reply = std::make_shared<sdbus::Result<uint32_t>>(std::move(result));
				ask_({Kind::Passkey, device, {}}, [reply](bool accepted, const std::string &v) {
					if(accepted && valid_passkey(v))
						reply->returnResults(static_cast<uint32_t>(std::stoul(v)));
					else reply->returnError(rejected());
				});
			}),
		sdbus::registerMethod("DisplayPinCode").implementedAs(
			[show](sdbus::ObjectPath device, std::string pin) {
				show(Kind::ShowPin, device, printable(pin));
			}),
		sdbus::registerMethod("DisplayPasskey").implementedAs(
			[show](sdbus::ObjectPath device, uint32_t passkey, uint16_t) {
				show(Kind::ShowPasskey, device, passkey_text(passkey));
			}),
		sdbus::registerMethod("RequestConfirmation").implementedAs(
			[yes_no](sdbus::Result<> &&result, sdbus::ObjectPath device, uint32_t passkey) {
				yes_no(Kind::Confirm, device, passkey_text(passkey), std::move(result));
			}),
		sdbus::registerMethod("RequestAuthorization").implementedAs(
			[yes_no](sdbus::Result<> &&result, sdbus::ObjectPath device) {
				yes_no(Kind::Authorize, device, {}, std::move(result));
			}),
		sdbus::registerMethod("AuthorizeService").implementedAs(
			[yes_no](sdbus::Result<> &&result, sdbus::ObjectPath device, std::string) {
				yes_no(Kind::Authorize, device, {}, std::move(result));
			})
	).forInterface(AGENT_IFACE);
}

Agent::~Agent() = default; /* BlueZ forgets the agent when the program leaves the bus */

bool Agent::from_bluez() {
	try {
		const char *sender = object_->getCurrentlyProcessedMessage().getSender();
		std::string owner;
		daemon_->callMethod("GetNameOwner").onInterface("org.freedesktop.DBus")
			.withTimeout(READ_TIMEOUT).withArguments(std::string(SERVICE)).storeResultsTo(owner);
		return sender && owner == sender;
	} catch(const sdbus::Error &) {
		return false;
	}
}

bool Agent::enroll() {
	const sdbus::ObjectPath path{AGENT_PATH};
	try {
		manager_->callMethod("RegisterAgent").onInterface("org.bluez.AgentManager1")
			.withTimeout(READ_TIMEOUT).withArguments(path, std::string("KeyboardDisplay"));
	} catch(const sdbus::Error &e) {
		if(std::string(e.getName()) != "org.bluez.Error.AlreadyExists") return false;
	}
	try {
		manager_->callMethod("RequestDefaultAgent").onInterface("org.bluez.AgentManager1")
			.withTimeout(READ_TIMEOUT).withArguments(path);
	} catch(const sdbus::Error &) {
		/* pairing started here still reaches this agent */
	}
	return true;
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
