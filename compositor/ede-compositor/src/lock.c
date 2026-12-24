// SPDX-License-Identifier: GPL-2.0-or-later
// Session lock (ext-session-lock-v1, 8.1.6). While locked, only the surfaces of the locking
// client are shown (over everything, with a black rectangle under them so that nothing else
// shows on an output the locker has not covered yet), they get the keyboard and the pointer,
// and no binding runs except the safeguards (console switch, leave). The compositor tells the
// client `locked` only when every output shows a surface of it. If the locking client dies
// without unlocking the session stays locked (black) until another one takes the lock.

#include <stdlib.h>

#include <wlr/types/wlr_session_lock_v1.h>
#include <wlr/util/log.h>

#include "server.h"

struct lock_surface {
	struct server *server;
	struct wlr_session_lock_surface_v1 *surface;
	struct wlr_scene_tree *tree;
	struct wl_listener map;
	struct wl_listener destroy;
	struct wl_listener output_destroy;
};

bool lock_active(const struct server *server)
{
	return server->lock_state != LOCK_NONE;
}

static struct wlr_surface *focused_lock_surface(struct server *server)
{
	if (server->lock == nullptr) {
		return nullptr;
	}
	struct wlr_session_lock_surface_v1 *surface;
	wl_list_for_each(surface, &server->lock->surfaces, link) {
		if (surface->surface->mapped) {
			return surface->surface;
		}
	}
	return nullptr;
}

static void give_keyboard(struct server *server)
{
	struct wlr_surface *surface = focused_lock_surface(server);
	if (surface == nullptr) {
		wlr_seat_keyboard_clear_focus(server->seat);
		return;
	}
	if (server->seat->keyboard_state.focused_surface == surface) {
		return;
	}
	// not notify_enter: a grab (the menu of a program) would keep the keyboard from the locker
	struct wlr_keyboard *keyboard = wlr_seat_get_keyboard(server->seat);
	if (keyboard != nullptr) {
		wlr_seat_keyboard_enter(server->seat, surface, keyboard->keycodes,
			keyboard->num_keycodes, &keyboard->modifiers);
	} else {
		wlr_seat_keyboard_enter(server->seat, surface, nullptr, 0, nullptr);
	}
}

// `locked` goes out once every output shows a surface of the locker.
static void check_locked(struct server *server)
{
	if (server->lock_state != LOCK_LOCKING || server->lock == nullptr) {
		return;
	}
	struct output *output;
	wl_list_for_each(output, &server->outputs, link) {
		bool covered = false;
		struct wlr_session_lock_surface_v1 *surface;
		wl_list_for_each(surface, &server->lock->surfaces, link) {
			if (surface->output == output->wlr_output && surface->surface->mapped) {
				covered = true;
			}
		}
		if (!covered) {
			return;
		}
	}
	server->lock_state = LOCK_LOCKED;
	wlr_session_lock_v1_send_locked(server->lock);
	wlr_log(WLR_INFO, "session locked");
}

// The black rectangle covers the whole layout; it follows outputs coming and going.
void lock_arrange(struct server *server)
{
	if (server->lock_tree == nullptr) {
		return;
	}
	struct wlr_box box;
	wlr_output_layout_get_box(server->output_layout, nullptr, &box);
	wlr_scene_node_set_position(&server->lock_background->node, box.x, box.y);
	wlr_scene_rect_set_size(server->lock_background, box.width > 0 ? box.width : 0,
		box.height > 0 ? box.height : 0);
	check_locked(server);
}

static void surface_map(struct wl_listener *listener, void *)
{
	struct lock_surface *lock_surface = wl_container_of(listener, lock_surface, map);
	give_keyboard(lock_surface->server);
	check_locked(lock_surface->server);
}

static void surface_destroy(struct wl_listener *listener, void *)
{
	struct lock_surface *lock_surface = wl_container_of(listener, lock_surface, destroy);
	struct server *server = lock_surface->server;
	wl_list_remove(&lock_surface->map.link);
	wl_list_remove(&lock_surface->destroy.link);
	wlr_scene_node_destroy(&lock_surface->tree->node);
	free(lock_surface);
	if (server->lock_state != LOCK_NONE) {
		give_keyboard(server);
	}
}

static void new_surface(struct wl_listener *listener, void *data)
{
	struct server *server = wl_container_of(listener, server, lock_new_surface);
	struct wlr_session_lock_surface_v1 *surface = data;
	struct lock_surface *lock_surface = calloc(1, sizeof(*lock_surface));
	if (lock_surface == nullptr) {
		wlr_log_errno(WLR_ERROR, "calloc");
		return;
	}
	lock_surface->server = server;
	lock_surface->surface = surface;
	lock_surface->tree = wlr_scene_subsurface_tree_create(server->lock_tree, surface->surface);
	if (lock_surface->tree == nullptr) {
		free(lock_surface);
		return;
	}
	struct wlr_box box = {};
	if (surface->output != nullptr) {
		wlr_output_layout_get_box(server->output_layout, surface->output, &box);
		int width = 0;
		int height = 0;
		wlr_output_effective_resolution(surface->output, &width, &height);
		wlr_session_lock_surface_v1_configure(surface, (uint32_t)width, (uint32_t)height);
	}
	wlr_scene_node_set_position(&lock_surface->tree->node, box.x, box.y);
	lock_surface->map.notify = surface_map;
	wl_signal_add(&surface->surface->events.map, &lock_surface->map);
	lock_surface->destroy.notify = surface_destroy;
	wl_signal_add(&surface->events.destroy, &lock_surface->destroy);
}

// The locker unlocked: show the session again.
static void lock_unlock(struct wl_listener *listener, void *)
{
	struct server *server = wl_container_of(listener, server, lock_unlock);
	server->lock_state = LOCK_NONE;
	wlr_scene_node_set_enabled(&server->lock_tree->node, false);
	wlr_log(WLR_INFO, "session unlocked");
	wlr_seat_keyboard_clear_focus(server->seat);
	if (server->focused != nullptr) {
		view_focus(server->focused);
	}
	// a launcher that asked for the keyboard meanwhile gets it now
	struct output *output;
	wl_list_for_each(output, &server->outputs, link) {
		layer_arrange(output);
	}
}

// The locker went away. Without a previous unlock the session stays locked.
static void lock_destroy(struct wl_listener *listener, void *)
{
	struct server *server = wl_container_of(listener, server, lock_destroy);
	wl_list_remove(&server->lock_new_surface.link);
	wl_list_remove(&server->lock_unlock.link);
	wl_list_remove(&server->lock_destroy.link);
	server->lock = nullptr;
	if (server->lock_state != LOCK_NONE) {
		wlr_log(WLR_ERROR, "the locking client went away: the session stays locked");
		server->lock_state = LOCK_ORPHAN;
		wlr_seat_keyboard_clear_focus(server->seat);
	}
}

static void new_lock(struct wl_listener *listener, void *data)
{
	struct server *server = wl_container_of(listener, server, new_lock);
	struct wlr_session_lock_v1 *lock = data;
	// One lock at a time; a dead locker's lock can be taken over.
	if (server->lock_state == LOCK_LOCKING || server->lock_state == LOCK_LOCKED) {
		wlr_session_lock_v1_destroy(lock);
		return;
	}
	input_reset_cursor_mode(server);
	// An open menu or a drag holds a grab that would keep the input: end it (menus close).
	wlr_seat_pointer_end_grab(server->seat);
	wlr_seat_keyboard_end_grab(server->seat);
	wlr_seat_touch_end_grab(server->seat);
	wlr_seat_pointer_clear_focus(server->seat);
	wlr_seat_keyboard_clear_focus(server->seat);
	server->lock = lock;
	server->lock_state = LOCK_LOCKING;
	wlr_scene_node_set_enabled(&server->lock_tree->node, true);
	wlr_scene_node_raise_to_top(&server->lock_tree->node);
	server->lock_new_surface.notify = new_surface;
	wl_signal_add(&lock->events.new_surface, &server->lock_new_surface);
	server->lock_unlock.notify = lock_unlock;
	wl_signal_add(&lock->events.unlock, &server->lock_unlock);
	server->lock_destroy.notify = lock_destroy;
	wl_signal_add(&lock->events.destroy, &server->lock_destroy);
	lock_arrange(server);
	wlr_log(WLR_INFO, "session lock asked");
}

// The surface of the locking client under a point, for the pointer.
bool lock_surface_at(struct server *server, double lx, double ly, struct wlr_surface **surface,
	double *sx, double *sy)
{
	double nx = 0;
	double ny = 0;
	struct wlr_scene_node *node = wlr_scene_node_at(&server->lock_tree->node, lx, ly, &nx, &ny);
	if (node == nullptr || node->type != WLR_SCENE_NODE_BUFFER) {
		return false;
	}
	struct wlr_scene_surface *scene_surface =
		wlr_scene_surface_try_from_buffer(wlr_scene_buffer_from_node(node));
	if (scene_surface == nullptr) {
		return false;
	}
	*surface = scene_surface->surface;
	*sx = nx;
	*sy = ny;
	return true;
}

bool lock_init(struct server *server)
{
	struct wlr_session_lock_manager_v1 *manager = wlr_session_lock_manager_v1_create(server->display);
	server->lock_tree = wlr_scene_tree_create(&server->scene->tree);
	if (manager == nullptr || server->lock_tree == nullptr) {
		wlr_log(WLR_ERROR, "cannot create the session lock");
		return false;
	}
	const float black[4] = {0, 0, 0, 1};
	server->lock_background = wlr_scene_rect_create(server->lock_tree, 0, 0, black);
	if (server->lock_background == nullptr) {
		return false;
	}
	wlr_scene_node_set_enabled(&server->lock_tree->node, false);
	server->new_lock.notify = new_lock;
	wl_signal_add(&manager->events.new_lock, &server->new_lock);
	server->lock_ready = true;
	return true;
}

void lock_finish(struct server *server)
{
	if (!server->lock_ready) {
		return;
	}
	wl_list_remove(&server->new_lock.link);
	server->lock_ready = false;
}
