// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
// Keys for people who cannot use a keyboard as it is (the AccessX set):
//   sticky keys: a modifier pressed and released alone applies to the next key; pressed
//                twice it stays until pressed a third time.
//   slow keys:   a key counts only after it was held for a while.
//   bounce keys: a second press of a key right after its release is ignored.
//   mouse keys:  with Num Lock off the number pad moves the pointer and clicks.
// Modifiers are not delayed or dropped: their state is the keyboard's, not ours.

#include <stdlib.h>
#include <string.h>

#include <linux/input-event-codes.h>
#include <wlr/interfaces/wlr_keyboard.h>
#include <wlr/types/wlr_keyboard.h>
#include <wlr/util/log.h>

#include "a11y.h"
#include "server.h"

static constexpr int MOUSE_TICK_MS = 16;
static constexpr int MOUSE_ACCEL_TICKS = 50; // ticks until full speed
static constexpr int NOTICE_MS = 1000;

static bool is_modifier(xkb_keysym_t sym)
{
	return (sym >= XKB_KEY_Shift_L && sym <= XKB_KEY_Hyper_R) ||
		sym == XKB_KEY_ISO_Level3_Shift || sym == XKB_KEY_Num_Lock;
}

// The modifier bit a key latches; 0 if none (lock keys latch nothing).
static uint32_t sticky_bit(xkb_keysym_t sym)
{
	switch (sym) {
	case XKB_KEY_Shift_L:
	case XKB_KEY_Shift_R:
		return WLR_MODIFIER_SHIFT;
	case XKB_KEY_Control_L:
	case XKB_KEY_Control_R:
		return WLR_MODIFIER_CTRL;
	case XKB_KEY_Alt_L:
	case XKB_KEY_Alt_R:
	case XKB_KEY_Meta_L:
	case XKB_KEY_Meta_R:
		return WLR_MODIFIER_ALT;
	case XKB_KEY_Super_L:
	case XKB_KEY_Super_R:
		return WLR_MODIFIER_LOGO;
	case XKB_KEY_ISO_Level3_Shift:
		return WLR_MODIFIER_MOD5;
	default:
		return 0;
	}
}

// Gives the keyboard (and so the focused client) the latched and locked modifiers.
static void sticky_apply(struct keyboard *keyboard, uint32_t cleared)
{
	struct wlr_keyboard *wlr = keyboard->wlr_keyboard;
	struct a11y *a11y = &keyboard->server->a11y;
	wlr_keyboard_notify_modifiers(wlr, wlr->modifiers.depressed,
		(wlr->modifiers.latched & ~cleared) | a11y->latched,
		(wlr->modifiers.locked & ~cleared) | a11y->locked, wlr->modifiers.group);
}

static void sticky_release_all(struct server *server, bool latched_only)
{
	struct a11y *a11y = &server->a11y;
	uint32_t cleared = a11y->latched | (latched_only ? 0 : a11y->locked);
	if (cleared == 0) {
		return;
	}
	a11y->latched = 0;
	if (!latched_only) {
		a11y->locked = 0;
	}
	struct keyboard *keyboard;
	wl_list_for_each(keyboard, &server->keyboards, link) {
		sticky_apply(keyboard, cleared);
	}
}

void a11y_button_released(struct server *server)
{
	sticky_release_all(server, true);
}

// The key, after the filters: to the bindings and the focused client, with sticky keys.
static void deliver(struct keyboard *keyboard, uint32_t time, uint32_t keycode, bool pressed)
{
	struct server *server = keyboard->server;
	struct a11y *a11y = &server->a11y;
	const xkb_keysym_t *syms;
	int nsyms = xkb_state_key_get_syms(keyboard->wlr_keyboard->xkb_state, keycode + 8, &syms);
	uint32_t bit = nsyms > 0 ? sticky_bit(syms[0]) : 0;
	bool modifier = nsyms > 0 && is_modifier(syms[0]);
	bool apply = false;
	uint32_t cleared = 0;

	a11y->super_tapped = false;
	if (a11y->sticky_keys) {
		if (pressed) {
			a11y->candidate = bit != 0 ? keycode + 1 : 0;
		} else if (bit != 0 && a11y->candidate == keycode + 1) {
			a11y->candidate = 0;
			if (a11y->locked & bit) {
				a11y->locked &= ~bit;
				cleared = bit;
			} else if (a11y->latched & bit) {
				a11y->latched &= ~bit;
				// A second tap of Super runs its own binding (the start menu) instead of
				// locking it.
				if (bit == WLR_MODIFIER_LOGO) {
					cleared = bit;
				} else {
					a11y->locked |= bit;
				}
			} else {
				a11y->latched |= bit;
				a11y->super_tapped = bit == WLR_MODIFIER_LOGO;
			}
			apply = true;
		}
	}

	input_process_key(keyboard, time, keycode, pressed);

	// After the client has the key: a latch lasts for one key.
	if (pressed && !modifier && a11y->latched != 0) {
		cleared = a11y->latched;
		a11y->latched = 0;
		apply = true;
	}
	if (apply) {
		sticky_apply(keyboard, cleared);
	}
}

// ---- mouse keys ----

static void mouse_stop(struct a11y *a11y)
{
	a11y->held_keycode = 0;
	a11y->speed_steps = 0;
	if (a11y->mouse_timer != nullptr) {
		wl_event_source_timer_update(a11y->mouse_timer, 0);
	}
}

static int mouse_tick(void *data)
{
	struct server *server = data;
	struct a11y *a11y = &server->a11y;
	if (a11y->held_keycode == 0) {
		return 0;
	}
	if (a11y->speed_steps < MOUSE_ACCEL_TICKS) {
		a11y->speed_steps++;
	}
	double step = a11y->mouse_speed * (MOUSE_TICK_MS / 1000.0) *
		a11y->speed_steps / MOUSE_ACCEL_TICKS;
	step = step < 1 ? 1 : step;
	input_move_pointer(server, a11y->dx * step, a11y->dy * step);
	wl_event_source_timer_update(a11y->mouse_timer, MOUSE_TICK_MS);
	return 0;
}

static void click(struct server *server, uint32_t time, uint32_t button, int times)
{
	for (int i = 0; i < times; i++) {
		input_button(server, time, button, true);
		input_button(server, time, button, false);
	}
}

// Returns true if the key was a mouse key.
static bool mouse_key(struct keyboard *keyboard, uint32_t time, uint32_t keycode, bool pressed)
{
	struct server *server = keyboard->server;
	struct a11y *a11y = &server->a11y;
	if (!pressed && a11y->held_keycode == keycode + 1) {
		mouse_stop(a11y);
	}
	if (xkb_state_mod_name_is_active(keyboard->wlr_keyboard->xkb_state, XKB_MOD_NAME_NUM,
			XKB_STATE_MODS_EFFECTIVE) > 0) {
		return false;
	}
	const xkb_keysym_t *syms;
	if (xkb_state_key_get_syms(keyboard->wlr_keyboard->xkb_state, keycode + 8, &syms) < 1) {
		return false;
	}
	int dx = 0;
	int dy = 0;
	switch (syms[0]) {
	case XKB_KEY_KP_Home: dx = -1; dy = -1; break;
	case XKB_KEY_KP_Up: dy = -1; break;
	case XKB_KEY_KP_Prior: dx = 1; dy = -1; break;
	case XKB_KEY_KP_Left: dx = -1; break;
	case XKB_KEY_KP_Right: dx = 1; break;
	case XKB_KEY_KP_End: dx = -1; dy = 1; break;
	case XKB_KEY_KP_Down: dy = 1; break;
	case XKB_KEY_KP_Next: dx = 1; dy = 1; break;
	case XKB_KEY_KP_Begin: // 5: click
		if (pressed) {
			click(server, time, a11y->button, 1);
		}
		return true;
	case XKB_KEY_KP_Add: // double click
		if (pressed) {
			click(server, time, a11y->button, 2);
		}
		return true;
	case XKB_KEY_KP_Insert: // 0: hold the button, to drag
		if (pressed && !a11y->holding) {
			a11y->holding = true;
			input_button(server, time, a11y->button, true);
		}
		return true;
	case XKB_KEY_KP_Delete: // .: let it go
		if (pressed && a11y->holding) {
			a11y->holding = false;
			input_button(server, time, a11y->button, false);
		}
		return true;
	case XKB_KEY_KP_Divide:
	case XKB_KEY_KP_Multiply:
	case XKB_KEY_KP_Subtract:
		if (pressed) {
			if (a11y->holding) {
				a11y->holding = false;
				input_button(server, time, a11y->button, false);
			}
			a11y->button = syms[0] == XKB_KEY_KP_Divide ? BTN_LEFT :
				syms[0] == XKB_KEY_KP_Multiply ? BTN_MIDDLE : BTN_RIGHT;
		}
		return true;
	default:
		return false;
	}
	if (pressed && a11y->mouse_timer != nullptr) {
		a11y->held_keycode = keycode + 1;
		a11y->dx = dx;
		a11y->dy = dy;
		a11y->speed_steps = 0;
		input_move_pointer(server, dx, dy); // a tap moves one pixel
		wl_event_source_timer_update(a11y->mouse_timer, MOUSE_TICK_MS * 8);
	}
	return true;
}

// ---- slow and bounce keys ----

static struct a11y_pending *find_pending(struct a11y *a11y, struct keyboard *keyboard,
	uint32_t keycode)
{
	for (int i = 0; i < A11Y_PENDING_MAX; i++) {
		struct a11y_pending *pending = &a11y->pending[i];
		if (pending->used && pending->keyboard == keyboard && pending->keycode == keycode) {
			return pending;
		}
	}
	return nullptr;
}

static void drop_pending(struct a11y_pending *pending)
{
	if (pending->timer != nullptr) {
		wl_event_source_remove(pending->timer);
	}
	*pending = (struct a11y_pending){};
}

static int slow_timeout(void *data)
{
	struct a11y_pending *pending = data;
	struct keyboard *keyboard = pending->keyboard;
	uint32_t keycode = pending->keycode;
	drop_pending(pending);
	deliver(keyboard, input_now_ms(), keycode, true);
	return 0;
}

static bool hold_back(struct keyboard *keyboard, uint32_t keycode)
{
	struct server *server = keyboard->server;
	struct a11y *a11y = &server->a11y;
	for (int i = 0; i < A11Y_PENDING_MAX; i++) {
		struct a11y_pending *pending = &a11y->pending[i];
		if (pending->used) {
			continue;
		}
		pending->timer = wl_event_loop_add_timer(wl_display_get_event_loop(server->display),
			slow_timeout, pending);
		if (pending->timer == nullptr) {
			return false;
		}
		pending->used = true;
		pending->keyboard = keyboard;
		pending->keycode = keycode;
		wl_event_source_timer_update(pending->timer, a11y->slow_keys_ms);
		return true;
	}
	return false; // more keys than fingers: let it through
}

void a11y_key(struct keyboard *keyboard, uint32_t time, uint32_t keycode, bool pressed)
{
	struct server *server = keyboard->server;
	struct a11y *a11y = &server->a11y;
	// A screen reader sees the keys as they are typed, before any filter.
	if (a11y_bus_key(keyboard, keycode, pressed)) {
		return;
	}
	if (keycode >= A11Y_KEYCODES) {
		deliver(keyboard, time, keycode, pressed);
		return;
	}
	if (a11y->mouse_keys && server->input_enabled && !lock_active(server) &&
	    mouse_key(keyboard, time, keycode, pressed)) {
		return;
	}
	const xkb_keysym_t *syms;
	int nsyms = xkb_state_key_get_syms(keyboard->wlr_keyboard->xkb_state, keycode + 8, &syms);
	bool modifier = nsyms > 0 && is_modifier(syms[0]);

	if (pressed) {
		a11y->dropped[keycode] = false;
		if (!modifier && a11y->bounce_keys_ms > 0 && a11y->last_release[keycode] != 0 &&
		    time - a11y->last_release[keycode] < (uint32_t)a11y->bounce_keys_ms) {
			a11y->dropped[keycode] = true;
			return;
		}
		if (!modifier && a11y->slow_keys_ms > 0 && hold_back(keyboard, keycode)) {
			return;
		}
	} else {
		if (a11y->dropped[keycode]) {
			a11y->dropped[keycode] = false;
			return;
		}
		struct a11y_pending *pending = find_pending(a11y, keyboard, keycode);
		if (pending != nullptr) { // released too soon: the key never happened
			drop_pending(pending);
			return;
		}
		a11y->last_release[keycode] = time;
	}
	deliver(keyboard, time, keycode, pressed);
}

void a11y_keyboard_gone(struct keyboard *keyboard)
{
	struct a11y *a11y = &keyboard->server->a11y;
	for (int i = 0; i < A11Y_PENDING_MAX; i++) {
		if (a11y->pending[i].used && a11y->pending[i].keyboard == keyboard) {
			drop_pending(&a11y->pending[i]);
		}
	}
	mouse_stop(a11y);
}

// ---- notices ----

void a11y_modifiers(struct keyboard *keyboard)
{
	struct server *server = keyboard->server;
	struct a11y *a11y = &server->a11y;
	uint32_t locks = keyboard->wlr_keyboard->modifiers.locked &
		(WLR_MODIFIER_CAPS | WLR_MODIFIER_MOD2);
	uint32_t changed = locks ^ a11y->locks_shown;
	a11y->locks_shown = locks;
	if (!a11y->toggle_notice || changed == 0) {
		return;
	}
	if (changed & WLR_MODIFIER_CAPS) {
		notice_show(server, locks & WLR_MODIFIER_CAPS ? "Caps Lock on" : "Caps Lock off",
			NOTICE_MS);
	} else {
		notice_show(server, locks & WLR_MODIFIER_MOD2 ? "Num Lock on" : "Num Lock off",
			NOTICE_MS);
	}
}

// ---- settings ----

static void set_sticky(struct server *server, bool on)
{
	server->a11y.sticky_keys = on;
	if (!on) {
		sticky_release_all(server, false);
		server->a11y.candidate = 0;
	}
}

static void set_mouse(struct server *server, bool on)
{
	struct a11y *a11y = &server->a11y;
	a11y->mouse_keys = on;
	if (!on) {
		mouse_stop(a11y);
		if (a11y->holding) {
			a11y->holding = false;
			input_button(server, input_now_ms(), a11y->button, false);
		}
	}
}

void a11y_toggle(struct server *server, enum a11y_toggle which)
{
	// The times of slow and bounce keys when they are turned on from a key with none set.
	constexpr int SLOW_DEFAULT_MS = 300;
	constexpr int BOUNCE_DEFAULT_MS = 300;
	struct a11y *a11y = &server->a11y;
	const char *text;
	switch (which) {
	case A11Y_STICKY:
		set_sticky(server, !a11y->sticky_keys);
		text = a11y->sticky_keys ? "Sticky keys on" : "Sticky keys off";
		break;
	case A11Y_SLOW:
		a11y->slow_keys_ms = a11y->slow_keys_ms > 0 ? 0 : SLOW_DEFAULT_MS;
		text = a11y->slow_keys_ms > 0 ? "Slow keys on" : "Slow keys off";
		break;
	case A11Y_BOUNCE:
		a11y->bounce_keys_ms = a11y->bounce_keys_ms > 0 ? 0 : BOUNCE_DEFAULT_MS;
		text = a11y->bounce_keys_ms > 0 ? "Bounce keys on" : "Bounce keys off";
		break;
	default:
		set_mouse(server, !a11y->mouse_keys);
		text = a11y->mouse_keys ? "Mouse keys on" : "Mouse keys off";
		break;
	}
	notice_show(server, text, NOTICE_MS);
}

bool a11y_is_key(const char *key)
{
	static const char *const keys[] = {"keyboard.sticky_keys", "keyboard.slow_keys_ms",
		"keyboard.bounce_keys_ms", "keyboard.mouse_keys", "keyboard.mouse_keys_speed",
		"keyboard.toggle_notice", "magnifier.factor", "magnifier.step"};
	for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
		if (strcmp(key, keys[i]) == 0) {
			return true;
		}
	}
	return false;
}

// A number from min to max (with decimals if asked); false if the text is not one.
static bool number(const char *value, double min, double max, bool decimals, double *out)
{
	const char *digits = decimals ? "0123456789." : "0123456789";
	size_t length = strlen(value);
	if (length == 0 || length > 8 || strspn(value, digits) != length) {
		return false;
	}
	char *end = nullptr;
	double n = strtod(value, &end);
	if (*end != '\0' || n < min || n > max) {
		return false;
	}
	*out = n;
	return true;
}

const char *a11y_set(struct server *server, const char *key, const char *value)
{
	struct a11y *a11y = &server->a11y;
	double n = 0;
	if (strcmp(key, "magnifier.factor") == 0) {
		if (!number(value, 1, 16, true, &n)) {
			return "bad value";
		}
		magnifier_set(server, (float)n);
	} else if (strcmp(key, "magnifier.step") == 0) {
		if (!number(value, 1.1, 4, true, &n)) {
			return "bad value";
		}
		a11y->zoom_step = (float)n;
	} else if (strcmp(key, "keyboard.slow_keys_ms") == 0 ||
		   strcmp(key, "keyboard.bounce_keys_ms") == 0) {
		if (!number(value, 0, 5000, false, &n)) {
			return "bad value";
		}
		*(key[9] == 's' ? &a11y->slow_keys_ms : &a11y->bounce_keys_ms) = (int)n;
	} else if (strcmp(key, "keyboard.mouse_keys_speed") == 0) {
		if (!number(value, 100, 3000, false, &n)) {
			return "bad value";
		}
		a11y->mouse_speed = (int)n;
	} else {
		if (!number(value, 0, 1, false, &n)) {
			return "bad value";
		}
		if (strcmp(key, "keyboard.sticky_keys") == 0) {
			set_sticky(server, n > 0);
		} else if (strcmp(key, "keyboard.mouse_keys") == 0) {
			set_mouse(server, n > 0);
		} else {
			a11y->toggle_notice = n > 0;
		}
	}
	return nullptr;
}

void a11y_init(struct server *server)
{
	struct a11y *a11y = &server->a11y;
	a11y->zoom = 1.0f;
	a11y->zoom_step = 1.5f; // safeguard; magnifier.step changes it
	a11y->mouse_speed = 800;
	a11y->button = BTN_LEFT;
	a11y->mouse_timer = wl_event_loop_add_timer(wl_display_get_event_loop(server->display),
		mouse_tick, server);
	if (a11y->mouse_timer == nullptr) {
		wlr_log(WLR_ERROR, "no timer: mouse keys will not move the pointer");
	}
}

void a11y_finish(struct server *server)
{
	struct a11y *a11y = &server->a11y;
	for (int i = 0; i < A11Y_PENDING_MAX; i++) {
		if (a11y->pending[i].used) {
			drop_pending(&a11y->pending[i]);
		}
	}
	if (a11y->mouse_timer != nullptr) {
		wl_event_source_remove(a11y->mouse_timer);
		a11y->mouse_timer = nullptr;
	}
}
