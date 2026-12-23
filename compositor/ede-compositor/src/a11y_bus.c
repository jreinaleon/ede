// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
// org.freedesktop.a11y.Manager on the session bus: the way a screen reader (Orca) sees and
// takes keys under Wayland, where no client may read the keyboard by itself.
// KeyboardMonitor and PointerLocator, as mutter defines them (org.freedesktop.a11y.xml).
// Only the connection that owns org.gnome.Orca.KeyboardMonitor is answered. Without a
// session bus none of this exists and the compositor works as before.

#include <errno.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>

#include <systemd/sd-bus.h>
#include <wlr/types/wlr_compositor.h>
#include <wlr/types/wlr_keyboard.h>
#include <wlr/util/log.h>

#include "a11y.h"
#include "server.h"

#define MANAGER_NAME "org.freedesktop.a11y.Manager"
#define MANAGER_PATH "/org/freedesktop/a11y/Manager"
#define MONITOR_INTERFACE "org.freedesktop.a11y.KeyboardMonitor"
#define LOCATOR_INTERFACE "org.freedesktop.a11y.PointerLocator"
#define ALLOWED_NAME "org.gnome.Orca.KeyboardMonitor"

static constexpr int MAX_CLIENTS = 4;
static constexpr int MAX_MODIFIERS = 16;
static constexpr int MAX_STROKES = 512;
static constexpr int NAME_LENGTH = 256;

struct stroke {
	uint32_t sym, modifiers;
};

struct client {
	bool used;
	char name[NAME_LENGTH]; // unique bus name
	bool grab_all, watch_all;
	bool wants_pointer; // one PointerPositionChanged is owed
	uint32_t modifiers[MAX_MODIFIERS];
	int n_modifiers;
	struct stroke *strokes;
	int n_strokes;
};

struct a11y_bus {
	struct server *server;
	sd_bus *bus;
	struct wl_event_source *io, *timer;
	char allowed[NAME_LENGTH]; // unique name of the screen reader, empty if none
	struct client clients[MAX_CLIENTS];
	bool grabbed[A11Y_KEYCODES];  // the press was taken: so is the release
	bool modifier_down[A11Y_KEYCODES]; // a grabbed modifier of the reader is held
	// A screen reader key tapped alone: pressed again soon, it does its normal job.
	uint32_t last_tap_keycode, last_tap_ms;
	bool tap_alone;
	bool passing[A11Y_KEYCODES];
};

// ---- event loop ----

static void watch_events(struct a11y_bus *bus)
{
	int events = sd_bus_get_events(bus->bus);
	if (events < 0) {
		return;
	}
	wl_event_source_fd_update(bus->io,
		(events & POLLIN ? WL_EVENT_READABLE : 0) | (events & POLLOUT ? WL_EVENT_WRITABLE : 0));
	uint64_t at = 0;
	int ms = 0;
	if (sd_bus_get_timeout(bus->bus, &at) >= 0 && at != UINT64_MAX) {
		struct timespec now = {};
		clock_gettime(CLOCK_MONOTONIC, &now);
		uint64_t now_us = (uint64_t)now.tv_sec * 1000000 + (uint64_t)now.tv_nsec / 1000;
		ms = at > now_us ? (int)((at - now_us) / 1000) + 1 : 1;
	}
	wl_event_source_timer_update(bus->timer, ms);
}

static void process(struct a11y_bus *bus)
{
	int r;
	do {
		r = sd_bus_process(bus->bus, nullptr);
	} while (r > 0);
	if (r < 0) { // the bus went away: nothing to serve
		wlr_log(WLR_INFO, "session bus lost: no keyboard monitor");
		a11y_bus_finish(bus->server);
		return;
	}
	watch_events(bus);
}

static int on_io(int, uint32_t, void *data)
{
	process(data);
	return 0;
}

static int on_timer(void *data)
{
	process(data);
	return 0;
}

// ---- clients ----

static void client_free(struct client *client)
{
	free(client->strokes);
	*client = (struct client){};
}

static struct client *find_client(struct a11y_bus *bus, const char *name, bool create)
{
	struct client *free_slot = nullptr;
	for (int i = 0; i < MAX_CLIENTS; i++) {
		struct client *client = &bus->clients[i];
		if (client->used && strcmp(client->name, name) == 0) {
			return client;
		}
		if (!client->used && free_slot == nullptr) {
			free_slot = client;
		}
	}
	if (!create || free_slot == nullptr || strlen(name) >= NAME_LENGTH) {
		return nullptr;
	}
	free_slot->used = true;
	memcpy(free_slot->name, name, strlen(name) + 1);
	return free_slot;
}

// The client that calls, if it may: the reply is the error otherwise.
static struct client *caller(struct a11y_bus *bus, sd_bus_message *m, sd_bus_error *error)
{
	const char *sender = sd_bus_message_get_sender(m);
	if (sender == nullptr || bus->allowed[0] == '\0' || strcmp(sender, bus->allowed) != 0) {
		sd_bus_error_set(error, SD_BUS_ERROR_ACCESS_DENIED, "Access denied");
		return nullptr;
	}
	struct client *client = find_client(bus, sender, true);
	if (client == nullptr) {
		sd_bus_error_set(error, SD_BUS_ERROR_LIMITS_EXCEEDED, "Too many clients");
	}
	return client;
}

static int flag_method(sd_bus_message *m, void *data, sd_bus_error *error)
{
	struct client *client = caller(data, m, error);
	if (client == nullptr) {
		return -EACCES;
	}
	const char *member = sd_bus_message_get_member(m);
	if (strcmp(member, "GrabKeyboard") == 0) {
		client->grab_all = true;
	} else if (strcmp(member, "UngrabKeyboard") == 0) {
		client->grab_all = false;
	} else if (strcmp(member, "WatchKeyboard") == 0) {
		client->watch_all = true;
	} else {
		client->watch_all = false;
	}
	return sd_bus_reply_method_return(m, "");
}

static int set_key_grabs(sd_bus_message *m, void *data, sd_bus_error *error)
{
	struct client *client = caller(data, m, error);
	if (client == nullptr) {
		return -EACCES;
	}
	struct stroke *strokes = calloc(MAX_STROKES, sizeof(*strokes));
	if (strokes == nullptr) {
		return -ENOMEM;
	}
	uint32_t modifiers[MAX_MODIFIERS];
	int n_modifiers = 0;
	int n_strokes = 0;
	uint32_t sym = 0;
	uint32_t mask = 0;
	int r = sd_bus_message_enter_container(m, 'a', "u");
	while (r >= 0 && (r = sd_bus_message_read(m, "u", &sym)) > 0) {
		if (n_modifiers < MAX_MODIFIERS) {
			modifiers[n_modifiers++] = sym;
		}
	}
	if (r >= 0) {
		r = sd_bus_message_exit_container(m);
	}
	if (r >= 0) {
		r = sd_bus_message_enter_container(m, 'a', "(uu)");
	}
	while (r >= 0 && (r = sd_bus_message_read(m, "(uu)", &sym, &mask)) > 0) {
		if (n_strokes < MAX_STROKES) {
			strokes[n_strokes++] = (struct stroke){sym, mask};
		}
	}
	if (r >= 0) {
		r = sd_bus_message_exit_container(m);
	}
	if (r < 0) {
		free(strokes);
		return r;
	}
	free(client->strokes);
	client->strokes = strokes;
	client->n_strokes = n_strokes;
	memcpy(client->modifiers, modifiers, sizeof(modifiers[0]) * (size_t)n_modifiers);
	client->n_modifiers = n_modifiers;
	return sd_bus_reply_method_return(m, "");
}

// ---- pointer ----

static int query_pointer(sd_bus_message *m, void *data, sd_bus_error *error)
{
	struct a11y_bus *bus = data;
	struct client *client = caller(bus, m, error);
	if (client == nullptr) {
		return -EACCES;
	}
	client->wants_pointer = true;
	struct server *server = bus->server;
	struct wlr_surface *surface = nullptr;
	double sx = 0;
	double sy = 0;
	struct layer *layer = nullptr;
	if (!lock_active(server)) {
		scene_pick(server, server->cursor->x, server->cursor->y, &surface, &sx, &sy, &layer);
	}
	pid_t pid = 0;
	if (surface != nullptr) {
		wl_client_get_credentials(wl_resource_get_client(surface->resource), &pid,
			nullptr, nullptr);
	}
	if (pid <= 0) {
		return sd_bus_error_set(error, "org.freedesktop.a11y.UnknownToplevel",
			"Cannot get client a11y information");
	}
	return sd_bus_reply_method_return(m, "a{sv}dd", 1, "pid", "i", (int32_t)pid, sx, sy);
}

void a11y_bus_pointer_moved(struct server *server)
{
	struct a11y_bus *bus = server->a11y.bus;
	if (bus == nullptr) {
		return;
	}
	bool sent = false;
	for (int i = 0; i < MAX_CLIENTS; i++) {
		struct client *client = &bus->clients[i];
		if (!client->used || !client->wants_pointer) {
			continue;
		}
		client->wants_pointer = false;
		sd_bus_message *m = nullptr;
		if (sd_bus_message_new_signal(bus->bus, &m, MANAGER_PATH, LOCATOR_INTERFACE,
				"PointerPositionChanged") >= 0 &&
		    sd_bus_message_set_destination(m, client->name) >= 0) {
			sd_bus_send(bus->bus, m, nullptr);
			sent = true;
		}
		sd_bus_message_unref(m);
	}
	if (sent) {
		watch_events(bus);
	}
}

// ---- keys ----

static bool is_reader_modifier(const struct client *client, uint32_t sym)
{
	for (int i = 0; i < client->n_modifiers; i++) {
		if (client->modifiers[i] == sym) {
			return true;
		}
	}
	return false;
}

static bool grabs(const struct client *client, uint32_t sym, uint32_t state, bool modifier_held)
{
	if (client->grab_all || is_reader_modifier(client, sym) ||
	    (modifier_held && client->n_modifiers > 0)) {
		return true;
	}
	for (int i = 0; i < client->n_strokes; i++) {
		if (client->strokes[i].sym == sym && client->strokes[i].modifiers == state) {
			return true;
		}
	}
	return false;
}

static void notify(struct a11y_bus *bus, const struct client *client, bool released,
	uint32_t state, uint32_t sym, uint32_t unichar, uint32_t code)
{
	sd_bus_message *m = nullptr;
	if (sd_bus_message_new_signal(bus->bus, &m, MANAGER_PATH, MONITOR_INTERFACE, "KeyEvent") >= 0 &&
	    sd_bus_message_set_destination(m, client->name) >= 0 &&
	    sd_bus_message_append(m, "buuuq", (int)released, state, sym, unichar,
		(unsigned)code) >= 0) {
		sd_bus_send(bus->bus, m, nullptr);
	}
	sd_bus_message_unref(m);
}

bool a11y_bus_key(struct keyboard *keyboard, uint32_t keycode, bool pressed)
{
	struct server *server = keyboard->server;
	struct a11y_bus *bus = server->a11y.bus;
	if (bus == nullptr || keycode >= A11Y_KEYCODES) {
		return false;
	}
	// The reader must not hear what is typed on the lock screen (the password).
	if (lock_active(server)) {
		return false;
	}
	struct xkb_state *xkb = keyboard->wlr_keyboard->xkb_state;
	const xkb_keysym_t *syms;
	if (xkb_state_key_get_syms(xkb, keycode + 8, &syms) < 1) {
		return false;
	}
	uint32_t sym = syms[0];
	uint32_t state = wlr_keyboard_get_modifiers(keyboard->wlr_keyboard);
	uint32_t unichar = xkb_state_key_get_utf32(xkb, keycode + 8);
	bool held = false;
	for (int i = 0; i < A11Y_KEYCODES && !held; i++) {
		held = bus->modifier_down[i];
	}

	bool taken = false;
	bool reader_modifier = false;
	bool sent = false;
	for (int i = 0; i < MAX_CLIENTS; i++) {
		struct client *client = &bus->clients[i];
		if (!client->used) {
			continue;
		}
		bool grab = grabs(client, sym, state, held);
		if (client->watch_all || grab) {
			notify(bus, client, !pressed, state, sym, unichar, keycode + 8);
			sent = true;
		}
		taken = taken || grab;
		reader_modifier = reader_modifier || is_reader_modifier(client, sym);
	}
	if (sent) {
		watch_events(bus);
	}

	uint32_t now = input_now_ms();
	if (pressed) {
		bus->tap_alone = reader_modifier;
		if (reader_modifier) {
			uint32_t delay = (uint32_t)server->keyboard_config.repeat_delay;
			if (bus->last_tap_keycode == keycode && now - bus->last_tap_ms < delay) {
				bus->passing[keycode] = true; // the second tap works as usual
				bus->last_tap_keycode = 0;
				bus->tap_alone = false;
				return false;
			}
			bus->modifier_down[keycode] = true;
		}
		bus->grabbed[keycode] = taken;
		return taken;
	}
	bus->modifier_down[keycode] = false;
	if (bus->passing[keycode]) {
		bus->passing[keycode] = false;
		return false;
	}
	if (reader_modifier && bus->tap_alone) {
		bus->last_tap_keycode = keycode;
		bus->last_tap_ms = now;
	}
	bool was = bus->grabbed[keycode];
	bus->grabbed[keycode] = false;
	return was;
}

// ---- bus ----

static int name_owner_changed(sd_bus_message *m, void *data, sd_bus_error *)
{
	struct a11y_bus *bus = data;
	const char *name = nullptr;
	const char *old_owner = nullptr;
	const char *new_owner = nullptr;
	if (sd_bus_message_read(m, "sss", &name, &old_owner, &new_owner) < 0) {
		return 0;
	}
	if (strcmp(name, ALLOWED_NAME) == 0) {
		snprintf(bus->allowed, sizeof(bus->allowed), "%s", new_owner);
	}
	// A client that left, or that is no longer the screen reader, loses its grabs.
	if (new_owner[0] == '\0' || strcmp(name, ALLOWED_NAME) == 0) {
		struct client *client = find_client(bus,
			strcmp(name, ALLOWED_NAME) == 0 ? old_owner : name, false);
		if (client != nullptr) {
			client_free(client);
			memset(bus->modifier_down, 0, sizeof(bus->modifier_down));
		}
	}
	return 0;
}

static int got_owner(sd_bus_message *m, void *data, sd_bus_error *)
{
	struct a11y_bus *bus = data;
	const char *owner = nullptr;
	if (!sd_bus_message_is_method_error(m, nullptr) && sd_bus_message_read(m, "s", &owner) >= 0) {
		snprintf(bus->allowed, sizeof(bus->allowed), "%s", owner);
	}
	return 0;
}

static int got_name(sd_bus_message *m, void *, sd_bus_error *)
{
	if (sd_bus_message_is_method_error(m, nullptr)) {
		wlr_log(WLR_INFO, "%s is taken: screen readers cannot reach the keyboard", MANAGER_NAME);
	}
	return 0;
}

static const sd_bus_vtable monitor_vtable[] = {
	SD_BUS_VTABLE_START(0),
	SD_BUS_METHOD("GrabKeyboard", "", "", flag_method, SD_BUS_VTABLE_UNPRIVILEGED),
	SD_BUS_METHOD("UngrabKeyboard", "", "", flag_method, SD_BUS_VTABLE_UNPRIVILEGED),
	SD_BUS_METHOD("WatchKeyboard", "", "", flag_method, SD_BUS_VTABLE_UNPRIVILEGED),
	SD_BUS_METHOD("UnwatchKeyboard", "", "", flag_method, SD_BUS_VTABLE_UNPRIVILEGED),
	SD_BUS_METHOD("SetKeyGrabs", "aua(uu)", "", set_key_grabs, SD_BUS_VTABLE_UNPRIVILEGED),
	SD_BUS_SIGNAL("KeyEvent", "buuuq", 0),
	SD_BUS_VTABLE_END,
};

static const sd_bus_vtable locator_vtable[] = {
	SD_BUS_VTABLE_START(0),
	SD_BUS_METHOD("QueryPointer", "", "a{sv}dd", query_pointer, SD_BUS_VTABLE_UNPRIVILEGED),
	SD_BUS_SIGNAL("PointerPositionChanged", "", 0),
	SD_BUS_VTABLE_END,
};

void a11y_bus_init(struct server *server)
{
	struct a11y_bus *bus = calloc(1, sizeof(*bus));
	if (bus == nullptr) {
		wlr_log_errno(WLR_ERROR, "calloc");
		return;
	}
	bus->server = server;
	server->a11y.bus = bus;
	struct wl_event_loop *loop = wl_display_get_event_loop(server->display);
	if (sd_bus_open_user(&bus->bus) < 0) {
		wlr_log(WLR_INFO, "no session bus: no keyboard monitor for screen readers");
		a11y_bus_finish(server);
		return;
	}
	int fd = sd_bus_get_fd(bus->bus);
	bus->io = fd < 0 ? nullptr : wl_event_loop_add_fd(loop, fd, WL_EVENT_READABLE, on_io, bus);
	bus->timer = wl_event_loop_add_timer(loop, on_timer, bus);
	if (bus->io == nullptr || bus->timer == nullptr ||
	    sd_bus_add_object_vtable(bus->bus, nullptr, MANAGER_PATH, MONITOR_INTERFACE,
		monitor_vtable, bus) < 0 ||
	    sd_bus_add_object_vtable(bus->bus, nullptr, MANAGER_PATH, LOCATOR_INTERFACE,
		locator_vtable, bus) < 0 ||
	    sd_bus_match_signal_async(bus->bus, nullptr, "org.freedesktop.DBus",
		"/org/freedesktop/DBus", "org.freedesktop.DBus", "NameOwnerChanged",
		name_owner_changed, nullptr, bus) < 0 ||
	    sd_bus_call_method_async(bus->bus, nullptr, "org.freedesktop.DBus",
		"/org/freedesktop/DBus", "org.freedesktop.DBus", "GetNameOwner", got_owner, bus,
		"s", ALLOWED_NAME) < 0 ||
	    sd_bus_request_name_async(bus->bus, nullptr, MANAGER_NAME, 0, got_name, bus) < 0) {
		wlr_log(WLR_ERROR, "cannot set up the keyboard monitor for screen readers");
		a11y_bus_finish(server);
		return;
	}
	process(bus);
}

void a11y_bus_finish(struct server *server)
{
	struct a11y_bus *bus = server->a11y.bus;
	if (bus == nullptr) {
		return;
	}
	server->a11y.bus = nullptr;
	for (int i = 0; i < MAX_CLIENTS; i++) {
		client_free(&bus->clients[i]);
	}
	if (bus->io != nullptr) {
		wl_event_source_remove(bus->io);
	}
	if (bus->timer != nullptr) {
		wl_event_source_remove(bus->timer);
	}
	sd_bus_flush_close_unref(bus->bus);
	free(bus);
}
