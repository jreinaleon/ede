// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * Without arguments: the text functions and the order of the devices. With --bus: the client and
 * the agent against the fake BlueZ of test.py, on the bus of DBUS_SYSTEM_BUS_ADDRESS.
 */

#include "BluetoothClient.h"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <thread>

using namespace edblue;

static int failures;

#define CHECK(x) \
	do { \
		if(!(x)) { \
			std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); \
			failures++; \
		} \
	} while(0)

static void text_tests() {
	CHECK(printable("Caf\xc3\xa9") == "Caf\xc3\xa9");
	CHECK(printable(std::string("a\x1b\nb", 4)) == "a??b");
	CHECK(printable("\xff\xed\xa0\x80") == "????");
	CHECK(valid_pin("0000") && !valid_pin("") && !valid_pin(std::string(17, '1')));
	CHECK(valid_passkey("123456") && !valid_passkey("1234567") && !valid_passkey("12a") && !valid_passkey(""));
	CHECK(passkey_text(123) == "000123");

	Device connected, paired, near, far, unseen;
	connected.connected = connected.paired = true;
	paired.paired = true;
	near.in_range = far.in_range = true;
	near.name = "a";
	far.name = "b";
	CHECK(device_before(connected, paired));
	CHECK(device_before(paired, near));
	CHECK(device_before(near, far));
	CHECK(device_before(far, unseen));
}

/* runs the loop of the bus until the condition holds */
template <typename F> static bool wait_for(sdbus::IConnection &bus, F condition) {
	const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(10);
	while(!condition()) {
		if(std::chrono::steady_clock::now() > end) return false;
		while(bus.processPendingEvent()) {}
		std::this_thread::sleep_for(std::chrono::milliseconds(5));
	}
	return true;
}

static void bus_tests() {
	auto bus = sdbus::createSystemBusConnection();
	Client client(*bus);
	int changes = 0;
	client.on_changed([&]() { changes++; });

	std::vector<Question> questions;
	Answer answer;
	int cancelled = 0;
	Agent agent(*bus,
	            [&](const Question &q, Answer a) {
		            questions.push_back(q);
		            answer = std::move(a);
	            },
	            [&]() { cancelled++; });
	CHECK(agent.enroll());

	Snapshot s = client.read();
	CHECK(s.running && s.has_adapter && s.adapter.powered && s.adapter.name == "ede-test");
	CHECK(s.devices.size() == 1 && s.devices[0].paired && s.devices[0].battery == 80);
	const std::string headset = s.devices.empty() ? "" : s.devices[0].path;

	bool done = false;
	std::string error;
	const Client::Done report = [&](const std::string &e) {
		done = true;
		error = e;
	};
	auto finished = [&]() { return wait_for(*bus, [&]() { return done; }); };

	client.start_discovery(s.adapter.path, report);
	CHECK(finished() && error.empty());
	CHECK(wait_for(*bus, [&]() { return client.read().devices.size() == 5; }));
	CHECK(changes > 0);
	s = client.read();
	CHECK(s.adapter.discovering);
	const std::string phone = s.adapter.path + "/dev_AA_00_00_00_00_01";
	const std::string keyboard = s.adapter.path + "/dev_AA_00_00_00_00_02";
	const std::string speaker = s.adapter.path + "/dev_AA_00_00_00_00_03";
	const Device *unnamed = s.find(s.adapter.path + "/dev_AA_00_00_00_00_04");
	CHECK(unnamed && !unnamed->named && s.devices[0].path == headset);

	/* a passkey to confirm: refused, then accepted */
	for(bool accept : {false, true}) {
		done = false;
		questions.clear();
		client.pair(phone, report);
		CHECK(wait_for(*bus, [&]() { return !questions.empty(); }));
		if(questions.empty()) return;
		CHECK(questions[0].kind == Question::Kind::Confirm && questions[0].code == "004321" &&
		      questions[0].device == phone);
		answer(accept, {});
		CHECK(finished() && error.empty() == accept);
	}
	s = client.read();
	const Device *d = s.find(phone);
	CHECK(d && d->paired && d->trusted && d->connected);

	/* a passkey to type on the device */
	done = false;
	questions.clear();
	cancelled = 0;
	client.pair(keyboard, report);
	CHECK(finished() && error.empty());
	CHECK(!questions.empty() && questions[0].kind == Question::Kind::ShowPasskey &&
	      questions[0].code == "123456");
	CHECK(cancelled == 1);

	/* a PIN */
	done = false;
	questions.clear();
	client.pair(speaker, report);
	CHECK(wait_for(*bus, [&]() { return !questions.empty(); }));
	if(questions.empty()) return;
	CHECK(questions[0].kind == Question::Kind::Pin);
	answer(true, "0000");
	CHECK(finished() && error.empty());

	/* only BlueZ may ask */
	{
		auto other = sdbus::createSystemBusConnection();
		auto proxy = sdbus::createProxy(*other, sdbus::ServiceName{bus->getUniqueName()},
		                                sdbus::ObjectPath{"/org/ede/bluetooth/agent"});
		questions.clear();
		bool replied = false, refused = false;
		proxy->callMethodAsync("RequestAuthorization").onInterface("org.bluez.Agent1")
			.withArguments(sdbus::ObjectPath{phone})
			.uponReplyInvoke([&](std::optional<sdbus::Error> e) {
				replied = true;
				refused = e.has_value();
			});
		CHECK(wait_for(*bus, [&]() {
			while(other->processPendingEvent()) {}
			return replied;
		}));
		CHECK(refused && questions.empty());
	}

	done = false;
	client.disconnect(phone, report);
	CHECK(finished() && error.empty());
	done = false;
	client.set_powered(s.adapter.path, false, report);
	CHECK(finished() && error.empty() && !client.read().adapter.powered);
	done = false;
	client.remove(s.adapter.path, headset, report);
	CHECK(finished() && error.empty() && !client.read().find(headset));
}

int main(int argc, char **argv) {
	if(argc > 1 && std::strcmp(argv[1], "--bus") == 0) bus_tests();
	else text_tests();
	return failures ? 1 : 0;
}
