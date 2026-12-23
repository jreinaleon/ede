// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Against a real Secret Service (tests/run-with-keyring.sh): never run it on a user's own keyring.

#include "store.h"

#include <cstdio>
#include <cstdlib>
#include <optional>
#include <unistd.h>

namespace {

int failures = 0;
#define CHECK(x) \
	do { \
		if (!(x)) { \
			std::printf("FAILED line %d: %s\n", __LINE__, #x); \
			failures++; \
		} \
	} while (0)

void wait(keys::Store &store, const bool &done) {
	for (int i = 0; i < 2000 && !done; i++) {
		store.pump();
		usleep(5000);
	}
	if (!done) {
		std::printf("FAILED: no answer\n");
		std::exit(1);
	}
}

std::vector<keys::Keyring> load(keys::Store &store) {
	bool done = false;
	std::vector<keys::Keyring> out;
	store.load([&](const keys::Error *error, std::vector<keys::Keyring> found) {
		CHECK(!error);
		out = std::move(found);
		done = true;
	});
	wait(store, done);
	return out;
}

bool act(keys::Store &store, const std::function<void(keys::Done)> &action) {
	bool done = false, ok = false;
	action([&](const keys::Error *error) {
		if (error) std::printf("  service says: %s\n", error->message.c_str());
		ok = !error;
		done = true;
	});
	wait(store, done);
	return ok;
}

std::string read(keys::Store &store, const std::string &item) {
	bool done = false;
	std::string out;
	store.secret(item, [&](const keys::Error *error, const keys::Secret &secret) {
		CHECK(!error);
		CHECK(secret.text);
		out = secret.value;
		done = true;
	});
	wait(store, done);
	return out;
}

const keys::Keyring *default_of(const std::vector<keys::Keyring> &rings) {
	for (const auto &r : rings)
		if (r.is_default) return &r;
	return nullptr;
}

const keys::Item *named(const keys::Keyring &ring, const std::string &label) {
	for (const auto &i : ring.items)
		if (i.label == label) return &i;
	return nullptr;
}

void test_texts() {
	keys::Item item;
	item.label = "Correo de la oficina";
	item.attributes = {{keys::SCHEMA_KEY, keys::OWN_SCHEMA}, {"user", "ANA@example.org"}, {"server", "imap.example.org"}};
	CHECK(keys::user_of(item.attributes) == "ANA@example.org");
	CHECK(keys::address_of(item.attributes) == "imap.example.org");
	CHECK(keys::own_item(item.attributes));
	CHECK(keys::matches(item, ""));
	CHECK(keys::matches(item, "OFICINA ana"));
	CHECK(keys::matches(item, "  imap "));
	CHECK(!keys::matches(item, "oficina bank"));
	CHECK(!keys::matches(item, "equinoxproject"));
	const std::string a = keys::generate(20), b = keys::generate(20);
	CHECK(a.size() == 20 && b.size() == 20 && a != b);
	CHECK(keys::generate(500).find_first_of("lI1O0 ") == std::string::npos);
}

}  // namespace

int main() {
	test_texts();

	keys::Store store;
	auto rings = load(store);
	const keys::Keyring *ring = default_of(rings);
	CHECK(ring && !ring->locked && !ring->temporary);
	if (!ring) return 1;
	const std::string path = ring->path;

	const keys::Attributes attributes{{keys::SCHEMA_KEY, keys::OWN_SCHEMA}, {keys::USER_KEY, "ana"}};
	CHECK(act(store, [&](keys::Done d) { store.add(path, "First", attributes, "p4ss \xc3\xb1", d); }));
	// the same attributes do not replace the first one
	CHECK(act(store, [&](keys::Done d) { store.add(path, "Second", attributes, "other", d); }));
	rings = load(store);
	ring = default_of(rings);
	CHECK(ring && ring->items.size() == 2);
	const keys::Item *first = ring ? named(*ring, "First") : nullptr;
	CHECK(first && keys::user_of(first->attributes) == "ana" && first->modified > 0);
	if (!first) return 1;
	std::string item = first->path;
	CHECK(read(store, item) == "p4ss \xc3\xb1");

	const keys::Attributes changed{{keys::SCHEMA_KEY, keys::OWN_SCHEMA}, {keys::ADDRESS_KEY, "example.org"}};
	const std::string password = "new one";
	CHECK(act(store, [&](keys::Done d) { store.change(item, "Renamed", &changed, &password, d); }));
	rings = load(store);
	first = named(*default_of(rings), "Renamed");
	CHECK(first && first->path == item && keys::address_of(first->attributes) == "example.org" &&
	      keys::user_of(first->attributes).empty());
	CHECK(read(store, item) == "new one");
	// only the name
	CHECK(act(store, [&](keys::Done d) { store.change(item, "Again", nullptr, nullptr, d); }));
	load(store);
	CHECK(read(store, item) == "new one");

	CHECK(act(store, [&](keys::Done d) { store.remove(item, d); }));
	rings = load(store);
	CHECK(default_of(rings)->items.size() == 1);
	CHECK(!act(store, [&](keys::Done d) { store.remove(item, d); }));

	CHECK(act(store, [&](keys::Done d) { store.lock(path, d); }));
	rings = load(store);
	CHECK(default_of(rings) && default_of(rings)->locked);

	std::printf("%s\n", failures ? "test_store: FAILED" : "test_store: ok");
	return failures ? 1 : 0;
}
