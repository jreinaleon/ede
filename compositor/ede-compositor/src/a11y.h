// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
// Accessibility of the input: sticky, slow and bounce keys, mouse keys, the notice of the
// lock keys (a11y.c), the screen magnifier (magnifier.c) and the keyboard monitor for
// screen readers (a11y_bus.c). Everything is off until the configuration turns it on.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include <wayland-server-core.h>
#include <xkbcommon/xkbcommon.h>

struct server;
struct keyboard;
struct output;
struct wlr_buffer;
struct wlr_swapchain;

constexpr int A11Y_PENDING_MAX = 8; // slow keys held at once
constexpr int A11Y_KEYCODES = 768;

struct a11y_pending {
	bool used;
	uint32_t keycode;
	struct keyboard *keyboard;
	struct wl_event_source *timer;
};

struct a11y {
	// settings
	bool sticky_keys;
	bool mouse_keys;
	bool toggle_notice;
	int slow_keys_ms;   // 0: off
	int bounce_keys_ms; // 0: off
	int mouse_speed;    // pixels per second at full speed

	// sticky keys: modifiers waiting for the next key, and held until pressed again
	uint32_t latched, locked;
	uint32_t candidate; // keycode + 1 of a modifier down with nothing pressed since
	bool super_tapped;  // the release being handled only latched Super

	// slow and bounce keys
	struct a11y_pending pending[A11Y_PENDING_MAX];
	uint32_t last_release[A11Y_KEYCODES]; // ms, 0: never
	bool dropped[A11Y_KEYCODES];          // the press was not sent: nor is the release

	// mouse keys
	uint32_t button;        // BTN_* that 5, 0 and + use
	bool holding;           // the button was pressed by 0
	uint32_t held_keycode;  // keycode + 1 of the direction key down
	int dx, dy;
	int speed_steps;
	struct wl_event_source *mouse_timer;

	uint32_t locks_shown; // lock modifiers the last notice was about

	// magnifier
	float zoom;      // 1: off
	float zoom_step; // factor of zoom-in and zoom-out

	struct a11y_bus *bus; // nullptr without a session bus
};

void a11y_init(struct server *server);
void a11y_finish(struct server *server);
// `set` of keyboard.sticky_keys and its family and of magnifier.*: nullptr or the reason for
// `error `. a11y_is_key() says whether the key is one of these.
bool a11y_is_key(const char *key);
const char *a11y_set(struct server *server, const char *key, const char *value);
// The toggles of the key bindings.
enum a11y_toggle { A11Y_STICKY, A11Y_SLOW, A11Y_BOUNCE, A11Y_MOUSE };
void a11y_toggle(struct server *server, enum a11y_toggle which);

// A key of a keyboard: filters it and hands what is left to input_process_key().
void a11y_key(struct keyboard *keyboard, uint32_t time, uint32_t keycode, bool pressed);
void a11y_keyboard_gone(struct keyboard *keyboard);
void a11y_button_released(struct server *server); // a click also uses up latched modifiers
void a11y_modifiers(struct keyboard *keyboard);   // the lock keys may have changed

// magnifier.c
void magnifier_set(struct server *server, float zoom);
void magnifier_moved(struct server *server); // the pointer moved: the view follows it
// Draws a magnified frame of the output; false if this output is not magnified now.
bool magnifier_frame(struct output *output);
void magnifier_output_finish(struct output *output);

// a11y_bus.c: org.freedesktop.a11y.Manager on the session bus, for screen readers
void a11y_bus_init(struct server *server);
void a11y_bus_finish(struct server *server);
// Tells the watchers about a key. True if a screen reader grabbed it: nothing else gets it.
bool a11y_bus_key(struct keyboard *keyboard, uint32_t keycode, bool pressed);
void a11y_bus_pointer_moved(struct server *server);
