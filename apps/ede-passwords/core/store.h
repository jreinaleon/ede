// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * The keyrings of the Secret Service (org.freedesktop.secrets: gnome-keyring, KWallet,
 * KeePassXC...) through libsecret. No window and no user texts.
 *
 * Everything is asynchronous: the service may ask the user for a password before it answers.
 * The answers arrive when the default GLib main context is run (pump()).
 */
#ifndef EDE_PASSWORDS_STORE_H
#define EDE_PASSWORDS_STORE_H

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace keys {

using Attributes = std::map<std::string, std::string>;

struct Item {
	std::string path;  // D-Bus object
	std::string label;
	Attributes attributes;
	std::uint64_t created = 0, modified = 0;  // seconds since 1970; 0: unknown
};

struct Keyring {
	std::string path;
	std::string label;
	bool locked = false;
	bool is_default = false;
	bool temporary = false;  // the "session" keyring, gone at logout
	std::vector<Item> items;
};

struct Error {
	bool cancelled = false;  // the user closed the service's password window
	bool unavailable = false;  // there is no Secret Service
	bool unsupported = false;  // this service can't do that
	std::string message;  // what the service said
};

// a password as the service keeps it; wiped when it goes
struct Secret {
	std::string value;
	bool text = true;  // false: binary data, which can't be shown or typed
	Secret() = default;
	Secret(const Secret &) = default;
	Secret &operator=(const Secret &) = default;
	~Secret();
};

using Done = std::function<void(const Error *error)>;  // nullptr: it worked

class Store {
public:
	Store();
	~Store();  // pending answers are dropped
	Store(const Store &) = delete;
	Store &operator=(const Store &) = delete;

	// runs what has arrived; call it often. \p changed is called when the service says so.
	void pump();
	void on_change(std::function<void()> changed);
	bool busy() const;  // an answer is still awaited

	// reads every keyring; the other calls use what the last reading found
	void load(std::function<void(const Error *, std::vector<Keyring>)> done);
	void secret(const std::string &item, std::function<void(const Error *, const Secret &)> done);

	void add(const std::string &keyring, const std::string &label, const Attributes &attributes,
	         const std::string &password, Done done);
	// an empty \p password pointer keeps the old one; \p attributes likewise
	void change(const std::string &item, const std::string &label, const Attributes *attributes,
	            const std::string *password, Done done);
	void remove(const std::string &item, Done done);

	void lock(const std::string &keyring, Done done);
	void unlock(const std::string &keyring, Done done);
	void add_keyring(const std::string &label, bool as_default, Done done);
	void remove_keyring(const std::string &keyring, Done done);
	void make_default(const std::string &keyring, Done done);
	// the service asks for the old and the new password itself (gnome-keyring only)
	void change_keyring_password(const std::string &keyring, Done done);

	struct State;

private:
	std::shared_ptr<State> state_;
};

// the attributes of the passwords made by hand here
constexpr const char *OWN_SCHEMA = "org.equinoxproject.ede.Password";
constexpr const char *SCHEMA_KEY = "xdg:schema";
constexpr const char *USER_KEY = "username";
constexpr const char *ADDRESS_KEY = "url";

// who the password is for and where it is used, from the names programs commonly give them
std::string user_of(const Attributes &attributes);
std::string address_of(const Attributes &attributes);
// made here: its attributes may be edited; those of other programs are what they search by
bool own_item(const Attributes &attributes);
// every word of \p filter is in the name or in an attribute, whatever the case (UTF-8)
bool matches(const Item &item, const std::string &filter);

// a random password of \p length characters with letters, digits and signs; empty on failure
std::string generate(std::size_t length);
void wipe(std::string &text);

}  // namespace keys
#endif
