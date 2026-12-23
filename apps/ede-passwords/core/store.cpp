// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "store.h"

#include <libsecret/secret.h>

#include <algorithm>
#include <cstring>
#include <memory>
#include <sys/random.h>
#include <utility>

namespace keys {

namespace {

constexpr const char *BUS_NAME = "org.freedesktop.secrets";
constexpr const char *SERVICE_PATH = "/org/freedesktop/secrets";
constexpr const char *SESSION_PATH = "/org/freedesktop/secrets/collection/session";

std::string take(gchar *text) {
	std::string out = text ? text : "";
	g_free(text);
	return out;
}

template <class T> struct Ref {
	T *p = nullptr;
	Ref() = default;
	explicit Ref(T *owned) : p(owned) {}
	Ref(const Ref &o) : p(o.p) {
		if (p) g_object_ref(p);
	}
	Ref &operator=(Ref o) {
		std::swap(p, o.p);
		return *this;
	}
	~Ref() {
		if (p) g_object_unref(p);
	}
};

// what GLib and libsecret hand out, each with its own way of being released
using Table = std::unique_ptr<GHashTable, void (*)(GHashTable *)>;
using Value = std::unique_ptr<SecretValue, void (*)(gpointer)>;
using List = std::unique_ptr<GList, void (*)(GList *)>;

// a list of objects the caller holds a reference to
List objects(GList *list) {
	return List(list, [](GList *l) { g_list_free_full(l, g_object_unref); });
}

Error error_of(GError *error) {
	Error out;
	if (!error) {
		out.cancelled = true;
		return out;
	}
	out.cancelled = g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED);
	out.unavailable = g_error_matches(error, G_DBUS_ERROR, G_DBUS_ERROR_SERVICE_UNKNOWN) ||
	                  g_error_matches(error, G_DBUS_ERROR, G_DBUS_ERROR_NAME_HAS_NO_OWNER) ||
	                  g_error_matches(error, G_DBUS_ERROR, G_DBUS_ERROR_SPAWN_SERVICE_NOT_FOUND) ||
	                  (error->domain == G_IO_ERROR && error->code == G_IO_ERROR_NOT_FOUND);
	out.unsupported = g_error_matches(error, G_DBUS_ERROR, G_DBUS_ERROR_UNKNOWN_METHOD) ||
	                  g_error_matches(error, G_DBUS_ERROR, G_DBUS_ERROR_UNKNOWN_INTERFACE) ||
	                  g_error_matches(error, G_DBUS_ERROR, G_DBUS_ERROR_NOT_SUPPORTED);
	g_dbus_error_strip_remote_error(error);
	out.message = error->message;
	g_error_free(error);
	return out;
}

}  // namespace

struct Store::State {
	bool alive = true;
	int pending = 0;
	Ref<SecretService> service;
	Ref<GDBusConnection> bus;
	Ref<GCancellable> cancel{g_cancellable_new()};
	std::map<std::string, Ref<SecretCollection>> keyrings;
	std::map<std::string, Ref<SecretItem>> items;
	std::function<void()> changed;
	guint subscription = 0, owner_subscription = 0;
};

namespace {

using Shared = std::shared_ptr<Store::State>;
using Callback = std::function<void(GObject *, GAsyncResult *)>;

// one asynchronous call: its GAsyncReadyCallback finds what to do, unless the store is gone
struct Call {
	Shared state;
	Callback then;
};

Call *call(const Shared &state, Callback then) {
	state->pending++;
	return new Call{state, std::move(then)};
}

void ready(GObject *source, GAsyncResult *result, gpointer data) {
	std::unique_ptr<Call> c(static_cast<Call *>(data));
	c->state->pending--;
	if (c->state->alive) c->then(source, result);
}

void finish(const Done &done, GError *error, bool ok) {
	if (error || !ok) {
		const Error e = error_of(error);
		done(&e);
	} else
		done(nullptr);
}

void missing(const Done &done) {
	Error e;
	e.message = "No such object";
	done(&e);
}

void signal_cb(GDBusConnection *, const gchar *, const gchar *, const gchar *, const gchar *, GVariant *,
               gpointer data) {
	auto *state = static_cast<Store::State *>(data);
	if (state->alive && state->changed) state->changed();
}

SecretValue *value_of(const std::string &password) {
	return secret_value_new(password.data(), static_cast<gssize>(password.size()), "text/plain");
}

GHashTable *table_of(const Attributes &attributes) {
	GHashTable *table = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
	for (const auto &[key, value] : attributes)
		g_hash_table_insert(table, g_strdup(key.c_str()), g_strdup(value.c_str()));
	return table;
}

bool valid(const std::string &text) { return g_utf8_validate_len(text.data(), text.size(), nullptr); }

// a service may hand out anything; FLTK needs UTF-8
std::string printable(const std::string &text) {
	std::string out = take(g_utf8_make_valid(text.data(), static_cast<gssize>(text.size())));
	std::replace_if(out.begin(), out.end(), [](char c) { return c == '\n' || c == '\t' || c == '\r'; }, ' ');
	return out;
}

std::vector<Keyring> snapshot(const Shared &s, const std::string &default_path) {
	std::vector<Keyring> out;
	s->keyrings.clear();
	s->items.clear();
	const List collections = objects(secret_service_get_collections(s->service.p));
	for (GList *c = collections.get(); c; c = c->next) {
		auto *collection = SECRET_COLLECTION(c->data);
		Keyring ring;
		ring.path = g_dbus_proxy_get_object_path(G_DBUS_PROXY(collection));
		ring.label = printable(take(secret_collection_get_label(collection)));
		ring.locked = secret_collection_get_locked(collection);
		ring.is_default = ring.path == default_path;
		ring.temporary = ring.path == SESSION_PATH;
		s->keyrings.emplace(ring.path, Ref<SecretCollection>(SECRET_COLLECTION(g_object_ref(collection))));
		const List items = objects(secret_collection_get_items(collection));
		for (GList *i = items.get(); i; i = i->next) {
			auto *item = SECRET_ITEM(i->data);
			Item it;
			it.path = g_dbus_proxy_get_object_path(G_DBUS_PROXY(item));
			it.label = printable(take(secret_item_get_label(item)));
			it.created = secret_item_get_created(item);
			it.modified = secret_item_get_modified(item);
			const Table attributes(secret_item_get_attributes(item), g_hash_table_unref);
			GHashTableIter iter;
			gpointer key, value;
			g_hash_table_iter_init(&iter, attributes.get());
			while (g_hash_table_iter_next(&iter, &key, &value))
				it.attributes.emplace(static_cast<const char *>(key), static_cast<const char *>(value));
			s->items.emplace(it.path, Ref<SecretItem>(SECRET_ITEM(g_object_ref(item))));
			ring.items.push_back(std::move(it));
		}
		std::sort(ring.items.begin(), ring.items.end(), [](const Item &a, const Item &b) {
			const int order = g_utf8_collate(a.label.c_str(), b.label.c_str());
			return order != 0 ? order < 0 : a.path < b.path;
		});
		out.push_back(std::move(ring));
	}
	std::sort(out.begin(), out.end(), [](const Keyring &a, const Keyring &b) {
		if (a.temporary != b.temporary) return b.temporary;
		if (a.is_default != b.is_default) return a.is_default;
		const int order = g_utf8_collate(a.label.c_str(), b.label.c_str());
		return order != 0 ? order < 0 : a.path < b.path;
	});
	return out;
}

}  // namespace

Secret::~Secret() { wipe(value); }

Store::Store() : state_(std::make_shared<State>()) {
	state_->bus = Ref<GDBusConnection>(g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, nullptr));
	if (!state_->bus.p) return;
	g_dbus_connection_set_exit_on_close(state_->bus.p, FALSE);
	state_->subscription = g_dbus_connection_signal_subscribe(state_->bus.p, BUS_NAME, nullptr, nullptr, nullptr,
	                                                          nullptr, G_DBUS_SIGNAL_FLAGS_NONE, signal_cb,
	                                                          state_.get(), nullptr);
	state_->owner_subscription = g_dbus_connection_signal_subscribe(
	    state_->bus.p, "org.freedesktop.DBus", "org.freedesktop.DBus", "NameOwnerChanged", nullptr, BUS_NAME,
	    G_DBUS_SIGNAL_FLAGS_NONE, signal_cb, state_.get(), nullptr);
}

Store::~Store() {
	state_->alive = false;
	state_->changed = nullptr;
	g_cancellable_cancel(state_->cancel.p);
	if (state_->bus.p) {
		g_dbus_connection_signal_unsubscribe(state_->bus.p, state_->subscription);
		g_dbus_connection_signal_unsubscribe(state_->bus.p, state_->owner_subscription);
	}
}

void Store::pump() {
	for (int i = 0; i < 100 && g_main_context_iteration(nullptr, FALSE); i++) {
	}
}

void Store::on_change(std::function<void()> changed) { state_->changed = std::move(changed); }

bool Store::busy() const { return state_->pending > 0; }

void Store::load(std::function<void(const Error *, std::vector<Keyring>)> done) {
	Shared s = state_;
	// a new object each time: what it holds is what the service has now
	secret_service_open(
	    SECRET_TYPE_SERVICE, nullptr,
	    static_cast<SecretServiceFlags>(SECRET_SERVICE_OPEN_SESSION | SECRET_SERVICE_LOAD_COLLECTIONS),
	    s->cancel.p, ready, call(s, [s, done](GObject *, GAsyncResult *result) {
		    GError *error = nullptr;
		    SecretService *service = secret_service_open_finish(result, &error);
		    if (!service) {
			    const Error e = error_of(error);
			    done(&e, {});
			    return;
		    }
		    s->service = Ref<SecretService>(service);
		    // which keyring programs save in; there may be none
		    secret_collection_for_alias(
		        service, SECRET_COLLECTION_DEFAULT, SECRET_COLLECTION_NONE, s->cancel.p, ready,
		        call(s, [s, done](GObject *, GAsyncResult *answer) {
			        GError *failed = nullptr;
			        SecretCollection *usual = secret_collection_for_alias_finish(answer, &failed);
			        if (failed) g_error_free(failed);
			        std::string path;
			        if (usual) {
				        path = g_dbus_proxy_get_object_path(G_DBUS_PROXY(usual));
				        g_object_unref(usual);
			        }
			        done(nullptr, snapshot(s, path));
		        }));
	    }));
}

void Store::secret(const std::string &item, std::function<void(const Error *, const Secret &)> done) {
	const auto it = state_->items.find(item);
	if (it == state_->items.end()) {
		Error e;
		e.message = "No such object";
		done(&e, Secret());
		return;
	}
	Ref<SecretItem> ref = it->second;
	secret_item_load_secret(ref.p, state_->cancel.p, ready,
	                        call(state_, [ref, done](GObject *, GAsyncResult *result) {
		                        GError *error = nullptr;
		                        const gboolean ok = secret_item_load_secret_finish(ref.p, result, &error);
		                        SecretValue *value = ok ? secret_item_get_secret(ref.p) : nullptr;
		                        if (!value) {
			                        const Error e = error_of(error);
			                        done(&e, Secret());
			                        return;
		                        }
		                        gsize length = 0;
		                        const gchar *data = secret_value_get(value, &length);
		                        Secret secret;
		                        const Value owned(value, secret_value_unref);
		                        if (data) secret.value.assign(data, length);
		                        secret.text = secret.value.find('\0') == std::string::npos && valid(secret.value);
		                        done(nullptr, secret);
	                        }));
}

void Store::add(const std::string &keyring, const std::string &label, const Attributes &attributes,
                const std::string &password, Done done) {
	const auto it = state_->keyrings.find(keyring);
	if (it == state_->keyrings.end()) return missing(done);
	const Table table(table_of(attributes), g_hash_table_unref);
	const Value value(value_of(password), secret_value_unref);
	secret_item_create(it->second.p, nullptr, table.get(), label.c_str(), value.get(), SECRET_ITEM_CREATE_NONE, state_->cancel.p,
	                   ready, call(state_, [done](GObject *, GAsyncResult *result) {
		                   GError *error = nullptr;
		                   SecretItem *item = secret_item_create_finish(result, &error);
		                   finish(done, error, item != nullptr);
		                   if (item) g_object_unref(item);
	                   }));
}

void Store::change(const std::string &item, const std::string &label, const Attributes *attributes,
                   const std::string *password, Done done) {
	const auto it = state_->items.find(item);
	if (it == state_->items.end()) return missing(done);
	Shared s = state_;
	Ref<SecretItem> ref = it->second;
	// one step after the other: the name, the attributes, the password
	std::shared_ptr<SecretValue> value;
	if (password) value = std::shared_ptr<SecretValue>(value_of(*password), secret_value_unref);
	std::shared_ptr<GHashTable> table;
	if (attributes) table = std::shared_ptr<GHashTable>(table_of(*attributes), g_hash_table_unref);

	auto set_password = [s, ref, value, done] {
		if (!value) return done(nullptr);
		secret_item_set_secret(ref.p, value.get(), s->cancel.p, ready,
		                       call(s, [ref, done](GObject *, GAsyncResult *result) {
			                       GError *error = nullptr;
			                       const gboolean ok = secret_item_set_secret_finish(ref.p, result, &error);
			                       finish(done, error, ok);
		                       }));
	};
	auto set_attributes = [s, ref, table, done, set_password] {
		if (!table) return set_password();
		secret_item_set_attributes(ref.p, nullptr, table.get(), s->cancel.p, ready,
		                           call(s, [ref, done, set_password](GObject *, GAsyncResult *result) {
			                           GError *error = nullptr;
			                           if (!secret_item_set_attributes_finish(ref.p, result, &error))
				                           return finish(done, error, false);
			                           set_password();
		                           }));
	};
	secret_item_set_label(ref.p, label.c_str(), s->cancel.p, ready,
	                      call(s, [ref, done, set_attributes](GObject *, GAsyncResult *result) {
		                      GError *error = nullptr;
		                      if (!secret_item_set_label_finish(ref.p, result, &error)) return finish(done, error, false);
		                      set_attributes();
	                      }));
}

void Store::remove(const std::string &item, Done done) {
	const auto it = state_->items.find(item);
	if (it == state_->items.end()) return missing(done);
	Ref<SecretItem> ref = it->second;
	secret_item_delete(ref.p, state_->cancel.p, ready, call(state_, [ref, done](GObject *, GAsyncResult *result) {
		                   GError *error = nullptr;
		                   const gboolean ok = secret_item_delete_finish(ref.p, result, &error);
		                   finish(done, error, ok);
	                   }));
}

void Store::lock(const std::string &keyring, Done done) {
	const auto it = state_->keyrings.find(keyring);
	if (it == state_->keyrings.end()) return missing(done);
	const List one(g_list_append(nullptr, it->second.p), g_list_free);
	secret_service_lock(state_->service.p, one.get(), state_->cancel.p, ready,
	                    call(state_, [done](GObject *source, GAsyncResult *result) {
		                    GError *error = nullptr;
		                    const gint count = secret_service_lock_finish(SECRET_SERVICE(source), result, nullptr, &error);
		                    finish(done, error, count > 0);
	                    }));
}

void Store::unlock(const std::string &keyring, Done done) {
	const auto it = state_->keyrings.find(keyring);
	if (it == state_->keyrings.end()) return missing(done);
	const List one(g_list_append(nullptr, it->second.p), g_list_free);
	secret_service_unlock(state_->service.p, one.get(), state_->cancel.p, ready,
	                      call(state_, [done](GObject *source, GAsyncResult *result) {
		                      GError *error = nullptr;
		                      const gint count =
		                          secret_service_unlock_finish(SECRET_SERVICE(source), result, nullptr, &error);
		                      finish(done, error, count > 0);
	                      }));
}

void Store::add_keyring(const std::string &label, bool as_default, Done done) {
	if (!state_->service.p) return missing(done);
	secret_collection_create(state_->service.p, label.c_str(), as_default ? SECRET_COLLECTION_DEFAULT : nullptr,
	                         SECRET_COLLECTION_CREATE_NONE,
	                         state_->cancel.p, ready, call(state_, [done](GObject *, GAsyncResult *result) {
		                         GError *error = nullptr;
		                         SecretCollection *made = secret_collection_create_finish(result, &error);
		                         finish(done, error, made != nullptr);
		                         if (made) g_object_unref(made);
	                         }));
}

void Store::remove_keyring(const std::string &keyring, Done done) {
	const auto it = state_->keyrings.find(keyring);
	if (it == state_->keyrings.end()) return missing(done);
	Ref<SecretCollection> ref = it->second;
	secret_collection_delete(ref.p, state_->cancel.p, ready,
	                         call(state_, [ref, done](GObject *, GAsyncResult *result) {
		                         GError *error = nullptr;
		                         const gboolean ok = secret_collection_delete_finish(ref.p, result, &error);
		                         finish(done, error, ok);
	                         }));
}

void Store::make_default(const std::string &keyring, Done done) {
	const auto it = state_->keyrings.find(keyring);
	if (it == state_->keyrings.end()) return missing(done);
	secret_service_set_alias(state_->service.p, SECRET_COLLECTION_DEFAULT, it->second.p, state_->cancel.p, ready,
	                         call(state_, [done](GObject *source, GAsyncResult *result) {
		                         GError *error = nullptr;
		                         const gboolean ok =
		                             secret_service_set_alias_finish(SECRET_SERVICE(source), result, &error);
		                         finish(done, error, ok);
	                         }));
}

namespace {

// a prompt of the service that libsecret does not run for us: wait for its Completed signal
struct Prompt {
	Shared state;
	Done done;
	guint subscription = 0;

	static void completed(GDBusConnection *bus, const gchar *, const gchar *, const gchar *, const gchar *,
	                      GVariant *parameters, gpointer data) {
		auto *self = static_cast<Prompt *>(data);
		gboolean dismissed = FALSE;
		GVariant *result = nullptr;
		g_variant_get(parameters, "(bv)", &dismissed, &result);
		if (result) g_variant_unref(result);
		self->end(bus, dismissed ? std::make_unique<Error>(Error{true, false, false, {}}) : nullptr);
	}

	void end(GDBusConnection *bus, std::unique_ptr<Error> error) {
		g_dbus_connection_signal_unsubscribe(bus, subscription);
		state->pending--;
		if (state->alive) done(error.get());
		delete this;
	}
};

}  // namespace

void Store::change_keyring_password(const std::string &keyring, Done done) {
	if (!state_->bus.p || !state_->keyrings.count(keyring)) return missing(done);
	Shared s = state_;
	g_dbus_connection_call(
	    s->bus.p, BUS_NAME, SERVICE_PATH, "org.gnome.keyring.InternalUnsupportedGuiltRiddenInterface",
	    "ChangeWithPrompt", g_variant_new("(o)", keyring.c_str()), G_VARIANT_TYPE("(o)"), G_DBUS_CALL_FLAGS_NONE, -1,
	    s->cancel.p, ready, call(s, [s, done](GObject *source, GAsyncResult *result) {
		    GError *error = nullptr;
		    GVariant *reply = g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), result, &error);
		    if (!reply) return finish(done, error, false);
		    const gchar *path = nullptr;
		    g_variant_get(reply, "(&o)", &path);
		    const std::string prompt = path;
		    g_variant_unref(reply);
		    auto *waiting = new Prompt{s, done};
		    s->pending++;
		    waiting->subscription = g_dbus_connection_signal_subscribe(
		        s->bus.p, BUS_NAME, "org.freedesktop.Secret.Prompt", "Completed", prompt.c_str(), nullptr,
		        G_DBUS_SIGNAL_FLAGS_NONE, Prompt::completed, waiting, nullptr);
		    g_dbus_connection_call(s->bus.p, BUS_NAME, prompt.c_str(), "org.freedesktop.Secret.Prompt", "Prompt",
		                           g_variant_new("(s)", ""), nullptr, G_DBUS_CALL_FLAGS_NONE, -1, s->cancel.p, ready,
		                           call(s, [s, waiting](GObject *bus, GAsyncResult *answer) {
			                           GError *failed = nullptr;
			                           GVariant *v =
			                               g_dbus_connection_call_finish(G_DBUS_CONNECTION(bus), answer, &failed);
			                           if (v) return g_variant_unref(v);
			                           waiting->end(s->bus.p, std::make_unique<Error>(error_of(failed)));
		                           }));
	    }));
}

// ------------------------------------------------------------------ texts and attributes

namespace {
std::string first_of(const Attributes &attributes, std::initializer_list<const char *> names) {
	for (const char *name : names) {
		const auto it = attributes.find(name);
		if (it != attributes.end() && !it->second.empty()) return printable(it->second);
	}
	return {};
}

std::string folded(const std::string &text) {
	const std::string good = printable(text);
	return take(g_utf8_casefold(good.data(), static_cast<gssize>(good.size())));
}
}  // namespace

std::string user_of(const Attributes &a) {
	return first_of(a, {USER_KEY, "username_value", "user", "account", "login", "email"});
}

std::string address_of(const Attributes &a) {
	return first_of(a, {ADDRESS_KEY, "URL", "origin_url", "signon_realm", "server", "host", "domain", "service"});
}

bool own_item(const Attributes &a) {
	const auto it = a.find(SCHEMA_KEY);
	return it != a.end() && it->second == OWN_SCHEMA;
}

bool matches(const Item &item, const std::string &filter) {
	std::string all = item.label;
	for (const auto &[key, value] : item.attributes)
		if (key != SCHEMA_KEY) all += '\n' + value;
	all = folded(all);
	const std::string wanted = folded(filter);
	for (std::size_t from = 0; from < wanted.size();) {
		const std::size_t to = std::min(wanted.find(' ', from), wanted.size());
		if (to > from && all.find(wanted.substr(from, to - from)) == std::string::npos) return false;
		from = to + 1;
	}
	return true;
}

std::string generate(std::size_t length) {
	// no l, I, 1, O or 0: they are mistaken for one another when typed by hand
	static constexpr char ALPHABET[] =
	    "abcdefghijkmnopqrstuvwxyzABCDEFGHJKLMNPQRSTUVWXYZ23456789-_.:;+=!?#%&*";
	constexpr unsigned SIZE = sizeof(ALPHABET) - 1;
	constexpr unsigned LIMIT = 256 - 256 % SIZE;  // no character more likely than another
	std::string out;
	while (out.size() < length) {
		unsigned char bytes[64];
		if (getrandom(bytes, sizeof(bytes), 0) != static_cast<ssize_t>(sizeof(bytes))) return {};
		for (unsigned char b : bytes)
			if (b < LIMIT && out.size() < length) out += ALPHABET[b % SIZE];
		explicit_bzero(bytes, sizeof(bytes));
	}
	return out;
}

void wipe(std::string &text) {
	if (!text.empty()) explicit_bzero(text.data(), text.size());
	text.clear();
}

}  // namespace keys
