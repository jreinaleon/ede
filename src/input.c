// SPDX-License-Identifier: GPL-2.0-or-later
// Input: keyboards, pointers, cursor, seat and the safeguard shortcuts.
// Derived from tinywl (wlroots, CC0); behaviour cross-checked against dwl (read only).
//
// Nothing here is configurable on purpose: these are the safeguards that must work
// when no configuration arrives (docs/08-compositor.md, section 2). Configurable
// keys and mouse bindings come with the configuration in 8.1.2.

#include <stdlib.h>
#include <string.h>

#include <linux/input-event-codes.h>
#include <wlr/types/wlr_data_device.h>
#include <wlr/types/wlr_keyboard.h>
#include <wlr/types/wlr_pointer.h>
#include <wlr/types/wlr_virtual_keyboard_v1.h>
#include <wlr/types/wlr_virtual_pointer_v1.h>
#include <wlr/util/log.h>
#include <xkbcommon/xkbcommon.h>

#include "server.h"

// Safeguards: keyboard repeat and cursor size until the configuration says otherwise.
static constexpr int SAFE_REPEAT_RATE = 25;
static constexpr int SAFE_REPEAT_DELAY = 600;
static constexpr int SAFE_CURSOR_SIZE = 24;

void input_reset_cursor_mode(struct server *server)
{
	server->cursor_mode = CURSOR_PASSTHROUGH;
	server->grabbed_toplevel = nullptr;
	server->grab_by_compositor = false;
}

// ---- keyboard ----

static void update_capabilities(struct server *server)
{
	// There is always a cursor, even without a pointer device.
	uint32_t caps = WL_SEAT_CAPABILITY_POINTER;
	if (!wl_list_empty(&server->keyboards)) {
		caps |= WL_SEAT_CAPABILITY_KEYBOARD;
	}
	wlr_seat_set_capabilities(server->seat, caps);
}

static void keyboard_modifiers(struct wl_listener *listener, void *)
{
	struct keyboard *keyboard = wl_container_of(listener, keyboard, modifiers);
	wlr_seat_set_keyboard(keyboard->server->seat, keyboard->wlr_keyboard);
	wlr_seat_keyboard_notify_modifiers(keyboard->server->seat, &keyboard->wlr_keyboard->modifiers);
}

// Safeguard shortcuts (only on press, never repeated):
//   Ctrl+Alt+F1..F12   switch to that console (only on a real session)
//   Ctrl+Alt+Backspace leave the compositor
// Returns true when the key was consumed.
static bool safeguard_key(struct server *server, xkb_keysym_t sym, uint32_t modifiers)
{
	constexpr uint32_t need = WLR_MODIFIER_CTRL | WLR_MODIFIER_ALT;
	if ((modifiers & need) != need) {
		return false;
	}
	if (sym == XKB_KEY_BackSpace) {
		wlr_log(WLR_INFO, "Ctrl+Alt+Backspace: leaving");
		wl_display_terminate(server->display);
		return true;
	}
	unsigned vt = 0;
	if (sym >= XKB_KEY_XF86Switch_VT_1 && sym <= XKB_KEY_XF86Switch_VT_12) {
		vt = sym - XKB_KEY_XF86Switch_VT_1 + 1;
	} else if (sym >= XKB_KEY_F1 && sym <= XKB_KEY_F12) {
		vt = sym - XKB_KEY_F1 + 1;
	}
	if (vt == 0 || server->session == nullptr) {
		return false;
	}
	wlr_log(WLR_INFO, "switching to console %u", vt);
	if (!wlr_session_change_vt(server->session, vt)) {
		wlr_log(WLR_ERROR, "cannot switch to console %u", vt);
	}
	return true;
}

static void keyboard_key(struct wl_listener *listener, void *data)
{
	struct keyboard *keyboard = wl_container_of(listener, keyboard, key);
	struct server *server = keyboard->server;
	struct wlr_keyboard_key_event *event = data;
	struct wlr_seat *seat = server->seat;
	bool pressed = event->state == WL_KEYBOARD_KEY_STATE_PRESSED;
	// The keycode may come from a virtual keyboard: never index out of range.
	bool tracked = event->keycode < sizeof(server->consumed) / sizeof(server->consumed[0]);

	if (pressed) {
		// A stale flag (a console switch can eat the release) must not hide this press.
		if (tracked) {
			server->consumed[event->keycode] = false;
		}
		const xkb_keysym_t *syms;
		int nsyms = xkb_state_key_get_syms(keyboard->wlr_keyboard->xkb_state,
			event->keycode + 8, &syms);
		uint32_t modifiers = wlr_keyboard_get_modifiers(keyboard->wlr_keyboard);
		for (int i = 0; i < nsyms; i++) {
			if (safeguard_key(server, syms[i], modifiers)) {
				if (tracked) {
					server->consumed[event->keycode] = true;
				}
				return;
			}
		}
	} else if (tracked && server->consumed[event->keycode]) {
		server->consumed[event->keycode] = false;
		return;
	}

	wlr_seat_set_keyboard(seat, keyboard->wlr_keyboard);
	wlr_seat_keyboard_notify_key(seat, event->time_msec, event->keycode, event->state);
}

static void keyboard_destroy(struct wl_listener *listener, void *)
{
	struct keyboard *keyboard = wl_container_of(listener, keyboard, destroy);
	struct server *server = keyboard->server;
	wl_list_remove(&keyboard->modifiers.link);
	wl_list_remove(&keyboard->key.link);
	wl_list_remove(&keyboard->destroy.link);
	wl_list_remove(&keyboard->link);
	free(keyboard);
	update_capabilities(server);
}

static void server_new_keyboard(struct server *server, struct wlr_keyboard *wlr_keyboard,
	struct wlr_input_device *device, bool set_keymap)
{
	struct keyboard *keyboard = calloc(1, sizeof(*keyboard));
	if (keyboard == nullptr) {
		wlr_log_errno(WLR_ERROR, "calloc");
		return;
	}
	keyboard->server = server;
	keyboard->wlr_keyboard = wlr_keyboard;

	if (set_keymap) {
		// Safeguard: the basic keymap (XKB_DEFAULT_* variables or "us").
		struct xkb_context *context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
		struct xkb_keymap *keymap = context != nullptr
			? xkb_keymap_new_from_names(context, nullptr, XKB_KEYMAP_COMPILE_NO_FLAGS)
			: nullptr;
		if (keymap == nullptr) {
			wlr_log(WLR_ERROR, "cannot compile the keymap: keyboard ignored");
			xkb_context_unref(context);
			free(keyboard);
			return;
		}
		wlr_keyboard_set_keymap(wlr_keyboard, keymap);
		xkb_keymap_unref(keymap);
		xkb_context_unref(context);
		wlr_keyboard_set_repeat_info(wlr_keyboard, SAFE_REPEAT_RATE, SAFE_REPEAT_DELAY);
	}

	keyboard->modifiers.notify = keyboard_modifiers;
	wl_signal_add(&wlr_keyboard->events.modifiers, &keyboard->modifiers);
	keyboard->key.notify = keyboard_key;
	wl_signal_add(&wlr_keyboard->events.key, &keyboard->key);
	keyboard->destroy.notify = keyboard_destroy;
	wl_signal_add(&device->events.destroy, &keyboard->destroy);

	wlr_seat_set_keyboard(server->seat, wlr_keyboard);
	wl_list_insert(&server->keyboards, &keyboard->link);
	update_capabilities(server);
}

static void server_new_virtual_keyboard(struct wl_listener *listener, void *data)
{
	struct server *server = wl_container_of(listener, server, new_virtual_keyboard);
	struct wlr_virtual_keyboard_v1 *virtual_keyboard = data;
	server_new_keyboard(server, &virtual_keyboard->keyboard,
		&virtual_keyboard->keyboard.base, false);
}

static void server_new_virtual_pointer(struct wl_listener *listener, void *data)
{
	struct server *server = wl_container_of(listener, server, new_virtual_pointer);
	const struct wlr_virtual_pointer_v1_new_pointer_event *event = data;
	wlr_cursor_attach_input_device(server->cursor, &event->new_pointer->pointer.base);
}

static void server_new_input(struct wl_listener *listener, void *data)
{
	struct server *server = wl_container_of(listener, server, new_input);
	struct wlr_input_device *device = data;
	switch (device->type) {
	case WLR_INPUT_DEVICE_KEYBOARD:
		server_new_keyboard(server, wlr_keyboard_from_input_device(device), device, true);
		break;
	case WLR_INPUT_DEVICE_POINTER:
		wlr_cursor_attach_input_device(server->cursor, device);
		break;
	default:
		break;
	}
}

// ---- seat ----

static void seat_request_cursor(struct wl_listener *listener, void *data)
{
	struct server *server = wl_container_of(listener, server, request_cursor);
	const struct wlr_seat_pointer_request_set_cursor_event *event = data;
	// Only the client that has the pointer may set its image.
	if (server->seat->pointer_state.focused_client == event->seat_client) {
		wlr_cursor_set_surface(server->cursor, event->surface, event->hotspot_x, event->hotspot_y);
	}
}

static void seat_pointer_focus_change(struct wl_listener *listener, void *data)
{
	struct server *server = wl_container_of(listener, server, pointer_focus_change);
	const struct wlr_seat_pointer_focus_change_event *event = data;
	if (event->new_surface == nullptr) {
		wlr_cursor_set_xcursor(server->cursor, server->cursor_mgr, "default");
	}
}

static void seat_request_set_selection(struct wl_listener *listener, void *data)
{
	struct server *server = wl_container_of(listener, server, request_set_selection);
	const struct wlr_seat_request_set_selection_event *event = data;
	wlr_seat_set_selection(server->seat, event->source, event->serial);
}

// ---- cursor ----

static void process_cursor_move(struct server *server)
{
	struct toplevel *toplevel = server->grabbed_toplevel;
	wlr_scene_node_set_position(&toplevel->scene_tree->node,
		(int)(server->cursor->x - server->grab_x), (int)(server->cursor->y - server->grab_y));
}

static void process_cursor_resize(struct server *server)
{
	struct toplevel *toplevel = server->grabbed_toplevel;
	double border_x = server->cursor->x - server->grab_x;
	double border_y = server->cursor->y - server->grab_y;
	int new_left = server->grab_geobox.x;
	int new_right = server->grab_geobox.x + server->grab_geobox.width;
	int new_top = server->grab_geobox.y;
	int new_bottom = server->grab_geobox.y + server->grab_geobox.height;

	if (server->resize_edges & WLR_EDGE_TOP) {
		new_top = (int)border_y;
		if (new_top >= new_bottom) {
			new_top = new_bottom - 1;
		}
	} else if (server->resize_edges & WLR_EDGE_BOTTOM) {
		new_bottom = (int)border_y;
		if (new_bottom <= new_top) {
			new_bottom = new_top + 1;
		}
	}
	if (server->resize_edges & WLR_EDGE_LEFT) {
		new_left = (int)border_x;
		if (new_left >= new_right) {
			new_left = new_right - 1;
		}
	} else if (server->resize_edges & WLR_EDGE_RIGHT) {
		new_right = (int)border_x;
		if (new_right <= new_left) {
			new_right = new_left + 1;
		}
	}

	struct wlr_box *geo = &toplevel->xdg_toplevel->base->geometry;
	wlr_scene_node_set_position(&toplevel->scene_tree->node, new_left - geo->x, new_top - geo->y);
	wlr_xdg_toplevel_set_size(toplevel->xdg_toplevel, new_right - new_left, new_bottom - new_top);
}

static void process_cursor_motion(struct server *server, uint32_t time)
{
	if (server->cursor_mode == CURSOR_MOVE) {
		process_cursor_move(server);
		return;
	}
	if (server->cursor_mode == CURSOR_RESIZE) {
		process_cursor_resize(server);
		return;
	}

	double sx = 0;
	double sy = 0;
	struct wlr_surface *surface = nullptr;
	struct toplevel *toplevel = view_at(server, server->cursor->x, server->cursor->y,
		&surface, &sx, &sy);
	if (toplevel == nullptr) {
		wlr_cursor_set_xcursor(server->cursor, server->cursor_mgr, "default");
	}
	if (surface != nullptr) {
		wlr_seat_pointer_notify_enter(server->seat, surface, sx, sy);
		wlr_seat_pointer_notify_motion(server->seat, time, sx, sy);
	} else {
		wlr_seat_pointer_clear_focus(server->seat);
	}
}

static void server_cursor_motion(struct wl_listener *listener, void *data)
{
	struct server *server = wl_container_of(listener, server, cursor_motion);
	const struct wlr_pointer_motion_event *event = data;
	wlr_cursor_move(server->cursor, &event->pointer->base, event->delta_x, event->delta_y);
	process_cursor_motion(server, event->time_msec);
}

static void server_cursor_motion_absolute(struct wl_listener *listener, void *data)
{
	struct server *server = wl_container_of(listener, server, cursor_motion_absolute);
	const struct wlr_pointer_motion_absolute_event *event = data;
	wlr_cursor_warp_absolute(server->cursor, &event->pointer->base, event->x, event->y);
	process_cursor_motion(server, event->time_msec);
}

// Safeguard: Alt + left button moves the window under the cursor, Alt + right button
// resizes it from the nearest corner. Until the decorations of 8.1.4 there is no other
// way to handle a window with the mouse.
static bool begin_alt_grab(struct server *server, uint32_t button)
{
	struct wlr_keyboard *keyboard = wlr_seat_get_keyboard(server->seat);
	if (keyboard == nullptr || !(wlr_keyboard_get_modifiers(keyboard) & WLR_MODIFIER_ALT)) {
		return false;
	}
	if (button != BTN_LEFT && button != BTN_RIGHT) {
		return false;
	}
	double sx = 0;
	double sy = 0;
	struct wlr_surface *surface = nullptr;
	struct toplevel *toplevel = view_at(server, server->cursor->x, server->cursor->y,
		&surface, &sx, &sy);
	if (toplevel == nullptr) {
		return false;
	}
	view_focus(toplevel);
	if (button == BTN_LEFT) {
		view_begin_interactive(toplevel, CURSOR_MOVE, 0, true);
		return true;
	}
	struct wlr_box *geo = &toplevel->xdg_toplevel->base->geometry;
	double center_x = toplevel->scene_tree->node.x + geo->x + geo->width / 2.0;
	double center_y = toplevel->scene_tree->node.y + geo->y + geo->height / 2.0;
	uint32_t edges = (server->cursor->x < center_x ? WLR_EDGE_LEFT : WLR_EDGE_RIGHT) |
		(server->cursor->y < center_y ? WLR_EDGE_TOP : WLR_EDGE_BOTTOM);
	view_begin_interactive(toplevel, CURSOR_RESIZE, edges, true);
	return true;
}

static void server_cursor_button(struct wl_listener *listener, void *data)
{
	struct server *server = wl_container_of(listener, server, cursor_button);
	const struct wlr_pointer_button_event *event = data;

	if (event->state == WL_POINTER_BUTTON_STATE_RELEASED) {
		bool consumed = server->cursor_mode != CURSOR_PASSTHROUGH && server->grab_by_compositor;
		bool grabbing = server->cursor_mode != CURSOR_PASSTHROUGH;
		if (grabbing) {
			input_reset_cursor_mode(server);
		}
		if (consumed) {
			return; // the client never saw the press
		}
		wlr_seat_pointer_notify_button(server->seat, event->time_msec, event->button, event->state);
		return;
	}

	if (begin_alt_grab(server, event->button)) {
		return;
	}
	wlr_seat_pointer_notify_button(server->seat, event->time_msec, event->button, event->state);
	double sx = 0;
	double sy = 0;
	struct wlr_surface *surface = nullptr;
	view_focus(view_at(server, server->cursor->x, server->cursor->y, &surface, &sx, &sy));
}

static void server_cursor_axis(struct wl_listener *listener, void *data)
{
	struct server *server = wl_container_of(listener, server, cursor_axis);
	const struct wlr_pointer_axis_event *event = data;
	wlr_seat_pointer_notify_axis(server->seat, event->time_msec, event->orientation,
		event->delta, event->delta_discrete, event->source, event->relative_direction);
}

static void server_cursor_frame(struct wl_listener *listener, void *)
{
	struct server *server = wl_container_of(listener, server, cursor_frame);
	wlr_seat_pointer_notify_frame(server->seat);
}

// ---- setup ----

bool input_init(struct server *server)
{
	wl_list_init(&server->keyboards);
	server->cursor = wlr_cursor_create();
	if (server->cursor == nullptr) {
		wlr_log(WLR_ERROR, "cannot create the cursor");
		return false;
	}
	wlr_cursor_attach_output_layout(server->cursor, server->output_layout);
	server->cursor_mgr = wlr_xcursor_manager_create(nullptr, SAFE_CURSOR_SIZE);
	if (server->cursor_mgr == nullptr) {
		wlr_log(WLR_ERROR, "cannot create the cursor theme manager");
		return false;
	}
	server->seat = wlr_seat_create(server->display, "seat0");
	if (server->seat == nullptr) {
		wlr_log(WLR_ERROR, "cannot create the seat");
		return false;
	}
	struct wlr_virtual_keyboard_manager_v1 *virtual_keyboards = nullptr;
	struct wlr_virtual_pointer_manager_v1 *virtual_pointers = nullptr;
	bool virtual_input = server->test_protocols;
	if (virtual_input) {
		virtual_keyboards = wlr_virtual_keyboard_manager_v1_create(server->display);
		virtual_pointers = wlr_virtual_pointer_manager_v1_create(server->display);
		if (virtual_keyboards == nullptr || virtual_pointers == nullptr) {
			wlr_log(WLR_ERROR, "cannot create the virtual input protocols");
			return false;
		}
	}

	// Listeners go in last, so that input_finish() removes exactly these.
	server->cursor_mode = CURSOR_PASSTHROUGH;
	server->cursor_motion.notify = server_cursor_motion;
	wl_signal_add(&server->cursor->events.motion, &server->cursor_motion);
	server->cursor_motion_absolute.notify = server_cursor_motion_absolute;
	wl_signal_add(&server->cursor->events.motion_absolute, &server->cursor_motion_absolute);
	server->cursor_button.notify = server_cursor_button;
	wl_signal_add(&server->cursor->events.button, &server->cursor_button);
	server->cursor_axis.notify = server_cursor_axis;
	wl_signal_add(&server->cursor->events.axis, &server->cursor_axis);
	server->cursor_frame.notify = server_cursor_frame;
	wl_signal_add(&server->cursor->events.frame, &server->cursor_frame);

	server->new_input.notify = server_new_input;
	wl_signal_add(&server->backend->events.new_input, &server->new_input);
	server->request_cursor.notify = seat_request_cursor;
	wl_signal_add(&server->seat->events.request_set_cursor, &server->request_cursor);
	server->pointer_focus_change.notify = seat_pointer_focus_change;
	wl_signal_add(&server->seat->pointer_state.events.focus_change, &server->pointer_focus_change);
	server->request_set_selection.notify = seat_request_set_selection;
	wl_signal_add(&server->seat->events.request_set_selection, &server->request_set_selection);

	if (virtual_keyboards != nullptr && virtual_pointers != nullptr) {
		server->new_virtual_keyboard.notify = server_new_virtual_keyboard;
		wl_signal_add(&virtual_keyboards->events.new_virtual_keyboard, &server->new_virtual_keyboard);
		server->new_virtual_pointer.notify = server_new_virtual_pointer;
		wl_signal_add(&virtual_pointers->events.new_virtual_pointer, &server->new_virtual_pointer);
	}
	server->input_ready = true;
	return true;
}

void input_finish(struct server *server)
{
	if (!server->input_ready) {
		return;
	}
	wl_list_remove(&server->cursor_motion.link);
	wl_list_remove(&server->cursor_motion_absolute.link);
	wl_list_remove(&server->cursor_button.link);
	wl_list_remove(&server->cursor_axis.link);
	wl_list_remove(&server->cursor_frame.link);
	wl_list_remove(&server->new_input.link);
	wl_list_remove(&server->request_cursor.link);
	wl_list_remove(&server->pointer_focus_change.link);
	wl_list_remove(&server->request_set_selection.link);
	if (server->test_protocols) {
		wl_list_remove(&server->new_virtual_keyboard.link);
		wl_list_remove(&server->new_virtual_pointer.link);
	}
	server->input_ready = false;
}
