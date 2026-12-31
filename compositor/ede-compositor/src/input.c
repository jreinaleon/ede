// SPDX-License-Identifier: GPL-2.0-or-later
// Input: keyboards, pointers, cursor, seat and the safeguard shortcuts.
// Derived from tinywl (wlroots, CC0); behaviour cross-checked against dwl (read only).
//
// The safeguards here are fixed on purpose: they must work when no configuration
// arrives (docs/08-compositor.md, section 2). Every other key and mouse binding, and
// the keyboard settings, come from the configuration through the IPC (config.c).

#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <linux/input-event-codes.h>
#include <wlr/types/wlr_data_device.h>
#include <wlr/types/wlr_keyboard.h>
#include <wlr/types/wlr_pointer.h>
#include <wlr/types/wlr_virtual_keyboard_v1.h>
#include <wlr/types/wlr_virtual_pointer_v1.h>
#include <wlr/util/log.h>
#include <xkbcommon/xkbcommon.h>

#include "config.h"
#include "server.h"
#include "spawn.h"

// Safeguard: cursor size until the configuration says otherwise.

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
	a11y_modifiers(keyboard);
	wlr_seat_set_keyboard(keyboard->server->seat, keyboard->wlr_keyboard);
	wlr_seat_keyboard_notify_modifiers(keyboard->server->seat, &keyboard->wlr_keyboard->modifiers);
}

static void switch_vt(struct server *server, int vt);

// Safeguard shortcuts (only on press, never repeated; they work even with no configuration):
//   Ctrl+Alt+Shift+F1..F12   switch to that console (only on a real session)
//   Ctrl+Alt+Shift+Backspace leave the compositor
// With Shift so that they do not clash with the keys of a host that has its own Ctrl+Alt+Fn.
// Returns true when the key was consumed.
static bool safeguard_key(struct server *server, xkb_keysym_t sym, uint32_t modifiers)
{
	constexpr uint32_t need = WLR_MODIFIER_CTRL | WLR_MODIFIER_ALT | WLR_MODIFIER_SHIFT;
	if ((modifiers & need) != need) {
		return false;
	}
	if (sym == XKB_KEY_BackSpace) {
		wlr_log(WLR_INFO, "Ctrl+Alt+Shift+Backspace: leaving");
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
	switch_vt(server, (int)vt);
	return true;
}

static void switch_vt(struct server *server, int vt)
{
	if (server->session == nullptr) {
		return;
	}
	wlr_log(WLR_INFO, "switching to console %d", vt);
	if (!wlr_session_change_vt(server->session, (unsigned)vt)) {
		wlr_log(WLR_ERROR, "cannot switch to console %d", vt);
	}
}

// Runs a key binding of the configuration.
static void run_key_binding(struct server *server, const struct binding *binding)
{
	switch (binding->action) {
	case ACTION_SWITCH_VT:
		switch_vt(server, binding->vt);
		break;
	case ACTION_EXIT:
		wlr_log(WLR_INFO, "exit asked by a key binding");
		wl_display_terminate(server->display);
		break;
	case ACTION_EXEC: {
		char copy[IPC_TEXT_MAX + 1];
		char *words[IPC_ARGS_MAX + 1];
		memcpy(copy, binding->arg, strlen(binding->arg) + 1);
		if (ipc_split_args(copy, words, IPC_ARGS_MAX) > 0) {
			spawn_argv(words);
		}
		break;
	}
	case ACTION_LAYER_MENU: {
		char copy[IPC_TEXT_MAX + 1];
		char *words[IPC_ARGS_MAX + 1];
		memcpy(copy, binding->arg, strlen(binding->arg) + 1);
		if (ipc_split_args(copy, words, IPC_ARGS_MAX) > 1) {
			layer_menu_keyboard(server, words[0]);
			spawn_argv(words + 1);
		}
		break;
	}
	case ACTION_CYCLE_PANELS:
		layer_cycle_keyboard(server);
		break;
	case ACTION_CLOSE_WINDOW:
	case ACTION_MAXIMIZE_WINDOW:
	case ACTION_MINIMIZE_WINDOW: {
		struct toplevel *toplevel = view_current(server);
		if (toplevel == nullptr) {
			break;
		}
		if (binding->action == ACTION_CLOSE_WINDOW) {
			view_close(toplevel);
		} else if (binding->action == ACTION_MINIMIZE_WINDOW) {
			view_set_minimized(toplevel, true);
		} else if (!toplevel->fullscreen) {
			view_set_maximized(toplevel, !toplevel->maximized);
		}
		break;
	}
	case ACTION_RESTORE_WINDOW:
		view_restore_minimized(server);
		break;
	case ACTION_WORKSPACE:
		view_switch_workspace(server, binding->vt - 1);
		break;
	case ACTION_NEXT_WORKSPACE:
		view_switch_workspace(server, server->workspace + 1);
		break;
	case ACTION_PREV_WORKSPACE:
		view_switch_workspace(server, server->workspace - 1);
		break;
	case ACTION_MOVE_TO_WORKSPACE: {
		struct toplevel *toplevel = view_current(server);
		if (toplevel != nullptr) {
			view_move_to_workspace(toplevel, binding->vt - 1);
		}
		break;
	}
	case ACTION_CYCLE_WINDOW:
		view_cycle(server);
		break;
	case ACTION_TOGGLE_STICKY_KEYS:
		a11y_toggle(server, A11Y_STICKY);
		break;
	case ACTION_TOGGLE_SLOW_KEYS:
		a11y_toggle(server, A11Y_SLOW);
		break;
	case ACTION_TOGGLE_BOUNCE_KEYS:
		a11y_toggle(server, A11Y_BOUNCE);
		break;
	case ACTION_TOGGLE_MOUSE_KEYS:
		a11y_toggle(server, A11Y_MOUSE);
		break;
	case ACTION_ZOOM_IN:
		magnifier_set(server, server->a11y.zoom * server->a11y.zoom_step);
		break;
	case ACTION_ZOOM_OUT:
		magnifier_set(server, server->a11y.zoom / server->a11y.zoom_step);
		break;
	case ACTION_ZOOM_RESET:
		magnifier_set(server, 1.0f);
		break;
	default:
		break;
	}
}

// A binding of a Super key alone ("Super_L") runs when the key is released with no other key,
// button or wheel step in between, so that it does not get in the way of Super+something.
static bool is_super(const xkb_keysym_t *syms, int nsyms)
{
	return nsyms > 0 && (syms[0] == XKB_KEY_Super_L || syms[0] == XKB_KEY_Super_R);
}

static void keyboard_key(struct wl_listener *listener, void *data)
{
	struct keyboard *keyboard = wl_container_of(listener, keyboard, key);
	const struct wlr_keyboard_key_event *event = data;
	idle_activity(keyboard->server);
	a11y_key(keyboard, event->time_msec, event->keycode,
		event->state == WL_KEYBOARD_KEY_STATE_PRESSED);
}

void input_process_key(struct keyboard *keyboard, uint32_t time, uint32_t keycode, bool pressed)
{
	struct server *server = keyboard->server;
	struct wlr_seat *seat = server->seat;
	// The keycode may come from a virtual keyboard: never index out of range.
	bool tracked = keycode < sizeof(server->consumed) / sizeof(server->consumed[0]);

	const xkb_keysym_t *syms;
	int nsyms = xkb_state_key_get_syms(keyboard->wlr_keyboard->xkb_state,
		keycode + 8, &syms);
	bool tapped = !pressed && server->tap_keycode != 0 && server->tap_keycode == keycode;
	if (pressed || tapped) {
		server->tap_keycode = 0;
	}

	if (pressed) {
		// A stale flag (a console switch can eat the release) must not hide this press.
		if (tracked) {
			server->consumed[keycode] = false;
		}
		uint32_t modifiers = wlr_keyboard_get_modifiers(keyboard->wlr_keyboard);
		for (int i = 0; i < nsyms; i++) {
			if (safeguard_key(server, syms[i], modifiers)) {
				if (tracked) {
					server->consumed[keycode] = true;
				}
				return;
			}
		}
		if (server->input_enabled && !lock_active(server) && is_super(syms, nsyms)) {
			// The client gets the press; whether it was a tap is known at the release.
			constexpr uint32_t others = WLR_MODIFIER_CTRL | WLR_MODIFIER_ALT | WLR_MODIFIER_SHIFT;
			if ((modifiers & others) == 0) {
				server->tap_keycode = keycode;
			}
		} else if (server->input_enabled && !lock_active(server)) {
			const struct binding *binding = config_find_key(server, syms, nsyms, modifiers);
			if (binding != nullptr) {
				run_key_binding(server, binding);
				if (tracked) {
					server->consumed[keycode] = true;
				}
				return;
			}
		} else if (!server->input_enabled) {
			// Before `ready` nothing reaches the clients; the release is dropped too.
			if (tracked) {
				server->consumed[keycode] = true;
			}
			return;
		}
	} else if (tracked && server->consumed[keycode]) {
		server->consumed[keycode] = false;
		return;
	}

	wlr_seat_set_keyboard(seat, keyboard->wlr_keyboard);
	wlr_seat_keyboard_notify_key(seat, time, keycode, pressed ? WL_KEYBOARD_KEY_STATE_PRESSED : WL_KEYBOARD_KEY_STATE_RELEASED);

	// After the release has reached the client.
	if (tapped && !lock_active(server) && !server->a11y.super_tapped) {
		const struct binding *binding = config_find_key(server, syms, nsyms, 0);
		if (binding != nullptr) {
			run_key_binding(server, binding);
		}
	}
}

static void keyboard_destroy(struct wl_listener *listener, void *)
{
	struct keyboard *keyboard = wl_container_of(listener, keyboard, destroy);
	struct server *server = keyboard->server;
	a11y_keyboard_gone(keyboard);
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

	keyboard->managed = set_keymap;
	if (set_keymap) {
		// The configured keymap; with no configuration, the basic one (XKB_DEFAULT_* or "us").
		struct xkb_keymap *keymap = config_make_keymap(server);
		if (keymap == nullptr) {
			wlr_log(WLR_ERROR, "cannot compile the keymap: keyboard ignored");
			free(keyboard);
			return;
		}
		wlr_keyboard_set_keymap(wlr_keyboard, keymap);
		xkb_keymap_unref(keymap);
		wlr_keyboard_set_repeat_info(wlr_keyboard, server->keyboard_config.repeat_rate,
			server->keyboard_config.repeat_delay);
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

bool input_apply_keyboard_config(struct server *server)
{
	struct xkb_keymap *keymap = config_make_keymap(server);
	if (keymap == nullptr) {
		wlr_log(WLR_ERROR, "the keyboard settings do not compile to a keymap");
		return false;
	}
	struct keyboard *keyboard;
	wl_list_for_each(keyboard, &server->keyboards, link) {
		if (!keyboard->managed) {
			continue;
		}
		wlr_keyboard_set_keymap(keyboard->wlr_keyboard, keymap);
		wlr_keyboard_set_repeat_info(keyboard->wlr_keyboard, server->keyboard_config.repeat_rate,
			server->keyboard_config.repeat_delay);
	}
	xkb_keymap_unref(keymap);
	return true;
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
		pointer_add(server, device);
		break;
	default:
		break;
	}
}

// ---- seat ----

// The pointer of the compositor; during a drag it says so, whatever is under it.
static void set_cursor(struct server *server, const char *name)
{
	wlr_cursor_set_xcursor(server->cursor, server->cursor_mgr,
		server->seat->drag != nullptr ? "grabbing" : name);
}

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
		set_cursor(server, "default");
	}
}

static void seat_request_set_selection(struct wl_listener *listener, void *data)
{
	struct server *server = wl_container_of(listener, server, request_set_selection);
	const struct wlr_seat_request_set_selection_event *event = data;
	wlr_seat_set_selection(server->seat, event->source, event->serial);
}

// ---- drag and drop ----

// Without this a client's drag is silently ignored. Only the press the client really got
// may start one.
static void seat_request_start_drag(struct wl_listener *listener, void *data)
{
	struct server *server = wl_container_of(listener, server, request_start_drag);
	const struct wlr_seat_request_start_drag_event *event = data;
	if (wlr_seat_validate_pointer_grab_serial(server->seat, event->origin, event->serial)) {
		wlr_seat_start_pointer_drag(server->seat, event->drag, event->serial);
	} else if (event->drag->source != nullptr) {
		wlr_data_source_destroy(event->drag->source);
	}
}

// The icon is under the pointer: it must not take it from the window it is dropped on.
static bool never_accepts_input(struct wlr_scene_buffer *, double *, double *)
{
	return false;
}

static void ignore_input(struct wlr_scene_tree *tree)
{
	struct wlr_scene_node *node = nullptr;
	wl_list_for_each(node, &tree->children, link) {
		if (node->type == WLR_SCENE_NODE_TREE) {
			ignore_input(wlr_scene_tree_from_node(node));
		} else if (node->type == WLR_SCENE_NODE_BUFFER) {
			wlr_scene_buffer_from_node(node)->point_accepts_input = never_accepts_input;
		}
	}
}

static void drag_icon_follow(struct server *server)
{
	if (server->drag_tree != nullptr) {
		wlr_scene_node_set_position(&server->drag_tree->node,
			(int)server->cursor->x, (int)server->cursor->y);
	}
}

static void seat_drag_destroy(struct wl_listener *listener, void *)
{
	struct server *server = wl_container_of(listener, server, drag_destroy);
	wl_list_remove(&server->drag_destroy.link);
	wl_list_init(&server->drag_destroy.link);
	wlr_cursor_set_xcursor(server->cursor, server->cursor_mgr, "default");
}

static void seat_start_drag(struct wl_listener *listener, void *data)
{
	struct server *server = wl_container_of(listener, server, start_drag);
	struct wlr_drag *drag = data;
	wl_list_remove(&server->drag_destroy.link);
	wl_signal_add(&drag->events.destroy, &server->drag_destroy);
	set_cursor(server, "grabbing");
	if (drag->icon == nullptr) {
		return;
	}
	if (server->drag_tree == nullptr) {
		server->drag_tree = wlr_scene_tree_create(&server->scene->tree);
		if (server->drag_tree == nullptr) {
			return; // the drag works, without its icon
		}
	}
	wlr_scene_node_raise_to_top(&server->drag_tree->node);
	drag_icon_follow(server);
	// Destroyed by wlroots with the icon, at the end of the drag.
	struct wlr_scene_tree *icon = wlr_scene_drag_icon_create(server->drag_tree, drag->icon);
	if (icon != nullptr) {
		ignore_input(icon);
	}
}

// ---- cursor ----

static void process_cursor_move(struct server *server)
{
	struct toplevel *toplevel = server->grabbed_toplevel;
	wlr_scene_node_set_position(&toplevel->scene_tree->node,
		(int)(server->cursor->x - server->grab_x), (int)(server->cursor->y - server->grab_y));
	decor_update(toplevel); // it may have crossed to an output of another scale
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

	// The size the client allows (0 = no limit); never less than one pixel.
	const struct wlr_xdg_toplevel_state *limits = &toplevel->xdg_toplevel->current;
	int min_w = limits->min_width > 0 ? limits->min_width : 1;
	int min_h = limits->min_height > 0 ? limits->min_height : 1;

	if (server->resize_edges & WLR_EDGE_TOP) {
		new_top = (int)border_y;
		if (new_top > new_bottom - min_h) {
			new_top = new_bottom - min_h;
		}
		if (limits->max_height > 0 && new_bottom - new_top > limits->max_height) {
			new_top = new_bottom - limits->max_height;
		}
	} else if (server->resize_edges & WLR_EDGE_BOTTOM) {
		new_bottom = (int)border_y;
		if (new_bottom < new_top + min_h) {
			new_bottom = new_top + min_h;
		}
		if (limits->max_height > 0 && new_bottom - new_top > limits->max_height) {
			new_bottom = new_top + limits->max_height;
		}
	}
	if (server->resize_edges & WLR_EDGE_LEFT) {
		new_left = (int)border_x;
		if (new_left > new_right - min_w) {
			new_left = new_right - min_w;
		}
		if (limits->max_width > 0 && new_right - new_left > limits->max_width) {
			new_left = new_right - limits->max_width;
		}
	} else if (server->resize_edges & WLR_EDGE_RIGHT) {
		new_right = (int)border_x;
		if (new_right < new_left + min_w) {
			new_right = new_left + min_w;
		}
		if (limits->max_width > 0 && new_right - new_left > limits->max_width) {
			new_right = new_left + limits->max_width;
		}
	}

	wlr_scene_node_set_position(&toplevel->scene_tree->node, new_left, new_top);
	wlr_xdg_toplevel_set_size(toplevel->xdg_toplevel, new_right - new_left, new_bottom - new_top);
}

static void process_cursor_motion(struct server *server, uint32_t time)
{
	magnifier_moved(server);
	a11y_bus_pointer_moved(server);
	drag_icon_follow(server);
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
	if (lock_active(server)) { // only the locker's surfaces see the pointer
		if (lock_surface_at(server, server->cursor->x, server->cursor->y, &surface, &sx, &sy)) {
			wlr_seat_pointer_notify_enter(server->seat, surface, sx, sy);
			wlr_seat_pointer_notify_motion(server->seat, time, sx, sy);
		} else {
			wlr_seat_pointer_clear_focus(server->seat);
		}
		return;
	}
	struct toplevel *toplevel = view_at(server, server->cursor->x, server->cursor->y,
		&surface, &sx, &sy);
	if (toplevel != nullptr && surface == nullptr) {
		// Over a window frame: the client sees no pointer, the cursor says what a click does.
		struct decor_hit hit = decor_hit(toplevel, server->cursor->x, server->cursor->y);
		if (hit.part != server->cursor_part || hit.edges != server->cursor_edges) {
			server->cursor_part = hit.part;
			server->cursor_edges = hit.edges;
			wlr_cursor_set_xcursor(server->cursor, server->cursor_mgr,
				hit.part == DECOR_EDGE ? wlr_xcursor_get_resize_name(hit.edges) : "default");
		}
		wlr_seat_pointer_clear_focus(server->seat);
		return;
	}
	server->cursor_part = DECOR_NONE;
	server->cursor_edges = 0;
	if (toplevel == nullptr) {
		set_cursor(server, "default");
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
	if (!server->input_enabled) {
		return; // before `ready` the pointer does nothing
	}
	const struct wlr_pointer_motion_event *event = data;
	idle_activity(server);
	wlr_cursor_move(server->cursor, &event->pointer->base, event->delta_x, event->delta_y);
	process_cursor_motion(server, event->time_msec);
}

static void server_cursor_motion_absolute(struct wl_listener *listener, void *data)
{
	struct server *server = wl_container_of(listener, server, cursor_motion_absolute);
	if (!server->input_enabled) {
		return; // before `ready` the pointer does nothing
	}
	const struct wlr_pointer_motion_absolute_event *event = data;
	idle_activity(server);
	wlr_cursor_warp_absolute(server->cursor, &event->pointer->base, event->x, event->y);
	process_cursor_motion(server, event->time_msec);
}

static void begin_grab(struct server *server, struct toplevel *toplevel, enum cursor_mode mode)
{
	view_focus(toplevel);
	if (mode == CURSOR_MOVE) {
		view_begin_interactive(toplevel, CURSOR_MOVE, 0, true);
		return;
	}
	struct wlr_box box = view_client_box(toplevel);
	double center_x = box.x + box.width / 2.0;
	double center_y = box.y + box.height / 2.0;
	uint32_t edges = (server->cursor->x < center_x ? WLR_EDGE_LEFT : WLR_EDGE_RIGHT) |
		(server->cursor->y < center_y ? WLR_EDGE_TOP : WLR_EDGE_BOTTOM);
	view_begin_interactive(toplevel, CURSOR_RESIZE, edges, true);
}

// Safeguard: Super + left button moves the window under the cursor, Super + right button
// resizes it from the nearest corner (the frame has its own handles, but a window with no
// frame still needs this). The configured mouse bindings do the same, with the combination
// the user chose.
static bool begin_mouse_binding(struct server *server, uint32_t button)
{
	struct wlr_keyboard *keyboard = wlr_seat_get_keyboard(server->seat);
	if (keyboard == nullptr) {
		return false;
	}
	uint32_t modifiers = wlr_keyboard_get_modifiers(keyboard);
	enum cursor_mode mode = CURSOR_PASSTHROUGH;
	if ((modifiers & WLR_MODIFIER_LOGO) && button == BTN_LEFT) {
		mode = CURSOR_MOVE;
	} else if ((modifiers & WLR_MODIFIER_LOGO) && button == BTN_RIGHT) {
		mode = CURSOR_RESIZE;
	} else {
		const struct binding *binding = config_find_button(server, button, modifiers);
		if (binding != nullptr) {
			mode = binding->action == ACTION_MOVE_WINDOW ? CURSOR_MOVE : CURSOR_RESIZE;
		}
	}
	if (mode == CURSOR_PASSTHROUGH) {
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
	begin_grab(server, toplevel, mode);
	return true;
}

static void handle_button(struct server *server, const struct wlr_pointer_button_event *event)
{
	idle_activity(server);
	server->tap_keycode = 0;

	if (event->state == WL_POINTER_BUTTON_STATE_RELEASED) {
		bool consumed = server->cursor_mode != CURSOR_PASSTHROUGH && server->grab_by_compositor;
		bool grabbing = server->cursor_mode != CURSOR_PASSTHROUGH;
		if (grabbing) {
			input_reset_cursor_mode(server);
		}
		view_decoration_release(server);
		if (consumed) {
			return; // the client never saw the press
		}
		wlr_seat_pointer_notify_button(server->seat, event->time_msec, event->button, event->state);
		return;
	}

	if (lock_active(server)) { // the locker's surface has the pointer focus: nothing else is clickable
		wlr_seat_pointer_notify_button(server->seat, event->time_msec, event->button, event->state);
		return;
	}
	if (begin_mouse_binding(server, event->button)) {
		return;
	}
	double sx = 0;
	double sy = 0;
	struct wlr_surface *surface = nullptr;
	struct layer *layer = nullptr;
	struct toplevel *toplevel = scene_pick(server, server->cursor->x, server->cursor->y,
		&surface, &sx, &sy, &layer);
	if (toplevel != nullptr && surface == nullptr) {
		// A click on the frame of a window is for the compositor, not for the client.
		struct decor_hit hit = decor_hit(toplevel, server->cursor->x, server->cursor->y);
		view_decoration_press(toplevel, hit, event->button, event->time_msec);
		return;
	}
	wlr_seat_pointer_notify_button(server->seat, event->time_msec, event->button, event->state);
	// A click on a layer surface that wants the keyboard (the start menu's text field) gives
	// it the keyboard; a click on a window focuses the window.
	if (layer == nullptr || !layer_click_focus(layer)) {
		view_focus(toplevel);
	}
}

static void server_cursor_button(struct wl_listener *listener, void *data)
{
	struct server *server = wl_container_of(listener, server, cursor_button);
	if (!server->input_enabled) {
		return; // before `ready` the pointer does nothing
	}
	const struct wlr_pointer_button_event *event = data;
	handle_button(server, event);
	if (event->state == WL_POINTER_BUTTON_STATE_RELEASED) {
		a11y_button_released(server);
	}
}

void input_button(struct server *server, uint32_t time, uint32_t button, bool pressed)
{
	struct wlr_pointer_button_event event = {
		.time_msec = time,
		.button = button,
		.state = pressed ? WL_POINTER_BUTTON_STATE_PRESSED : WL_POINTER_BUTTON_STATE_RELEASED,
	};
	handle_button(server, &event);
	wlr_seat_pointer_notify_frame(server->seat);
	if (!pressed) {
		a11y_button_released(server);
	}
}

void input_move_pointer(struct server *server, double dx, double dy)
{
	idle_activity(server);
	wlr_cursor_move(server->cursor, nullptr, dx, dy);
	process_cursor_motion(server, input_now_ms());
	wlr_seat_pointer_notify_frame(server->seat);
}

uint32_t input_now_ms(void)
{
	struct timespec now = {};
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (uint32_t)(now.tv_sec * 1000 + now.tv_nsec / 1000000);
}

static void server_cursor_axis(struct wl_listener *listener, void *data)
{
	struct server *server = wl_container_of(listener, server, cursor_axis);
	if (!server->input_enabled) {
		return; // before `ready` the pointer does nothing
	}
	const struct wlr_pointer_axis_event *event = data;
	idle_activity(server);
	server->tap_keycode = 0;
	wlr_seat_pointer_notify_axis(server->seat, event->time_msec, event->orientation,
		event->delta, event->delta_discrete, event->source, event->relative_direction);
}

static void server_cursor_frame(struct wl_listener *listener, void *)
{
	struct server *server = wl_container_of(listener, server, cursor_frame);
	if (!server->input_enabled) {
		return; // before `ready` the pointer does nothing
	}
	wlr_seat_pointer_notify_frame(server->seat);
}

// ---- setup ----

bool input_init(struct server *server)
{
	wl_list_init(&server->keyboards);
	wl_list_init(&server->pointers);
	server->cursor = wlr_cursor_create();
	if (server->cursor == nullptr) {
		wlr_log(WLR_ERROR, "cannot create the cursor");
		return false;
	}
	wlr_cursor_attach_output_layout(server->cursor, server->output_layout);
	server->cursor_mgr = wlr_xcursor_manager_create(nullptr, SAFE_CURSOR_PX);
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
	server->request_start_drag.notify = seat_request_start_drag;
	wl_signal_add(&server->seat->events.request_start_drag, &server->request_start_drag);
	server->drag_destroy.notify = seat_drag_destroy;
	wl_list_init(&server->drag_destroy.link);
	server->start_drag.notify = seat_start_drag;
	wl_signal_add(&server->seat->events.start_drag, &server->start_drag);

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
	pointer_finish(server);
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
	wl_list_remove(&server->request_start_drag.link);
	wl_list_remove(&server->start_drag.link);
	wl_list_remove(&server->drag_destroy.link);
	if (server->test_protocols) {
		wl_list_remove(&server->new_virtual_keyboard.link);
		wl_list_remove(&server->new_virtual_pointer.link);
	}
	server->input_ready = false;
}
