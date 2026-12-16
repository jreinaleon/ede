// SPDX-License-Identifier: GPL-2.0-or-later
// Windows (xdg-shell): map, focus, interactive move and resize, popups, placement.
// Derived from tinywl (wlroots, CC0).

#include <stdlib.h>

#include <wlr/types/wlr_compositor.h>
#include <wlr/types/wlr_xdg_shell.h>
#include <wlr/util/log.h>

#include "server.h"

struct popup {
	struct wlr_xdg_popup *xdg_popup;
	struct wl_listener commit;
	struct wl_listener destroy;
};

// Keyboard focus only; pointer focus follows the cursor.
void view_focus(struct toplevel *toplevel)
{
	if (toplevel == nullptr) {
		return;
	}
	struct server *server = toplevel->server;
	if (server->exclusive_layer != nullptr) {
		return; // a layer surface (a launcher, the lock screen) holds the keyboard
	}
	struct wlr_seat *seat = server->seat;
	struct wlr_surface *prev_surface = seat->keyboard_state.focused_surface;
	struct wlr_surface *surface = toplevel->xdg_toplevel->base->surface;
	if (prev_surface == surface) {
		return;
	}
	if (prev_surface != nullptr) {
		struct wlr_xdg_toplevel *prev = wlr_xdg_toplevel_try_from_wlr_surface(prev_surface);
		if (prev != nullptr) {
			wlr_xdg_toplevel_set_activated(prev, false);
		}
	}
	wlr_scene_node_raise_to_top(&toplevel->scene_tree->node);
	wl_list_remove(&toplevel->link);
	wl_list_insert(&server->toplevels, &toplevel->link);
	wlr_xdg_toplevel_set_activated(toplevel->xdg_toplevel, true);

	struct wlr_keyboard *keyboard = wlr_seat_get_keyboard(seat);
	if (keyboard != nullptr) {
		wlr_seat_keyboard_notify_enter(seat, surface, keyboard->keycodes,
			keyboard->num_keycodes, &keyboard->modifiers);
	}
}

struct toplevel *scene_pick(struct server *server, double lx, double ly,
	struct wlr_surface **surface, double *sx, double *sy, struct layer **layer)
{
	*layer = nullptr;
	struct wlr_scene_node *node = wlr_scene_node_at(&server->scene->tree.node, lx, ly, sx, sy);
	if (node == nullptr || node->type != WLR_SCENE_NODE_BUFFER) {
		return nullptr;
	}
	struct wlr_scene_buffer *scene_buffer = wlr_scene_buffer_from_node(node);
	struct wlr_scene_surface *scene_surface = wlr_scene_surface_try_from_buffer(scene_buffer);
	if (scene_surface == nullptr) {
		return nullptr;
	}
	*surface = scene_surface->surface;
	// Toplevels and layer surfaces are the only nodes with their data field set; the
	// first field of what it points to says which of them it is.
	struct wlr_scene_tree *tree = node->parent;
	while (tree != nullptr && tree->node.data == nullptr) {
		tree = tree->node.parent;
	}
	if (tree == nullptr) {
		return nullptr;
	}
	if (*(enum node_kind *)tree->node.data == NODE_LAYER) {
		*layer = tree->node.data;
		return nullptr;
	}
	return tree->node.data;
}

struct toplevel *view_at(struct server *server, double lx, double ly,
	struct wlr_surface **surface, double *sx, double *sy)
{
	struct layer *layer;
	return scene_pick(server, lx, ly, surface, sx, sy, &layer);
}

void view_begin_interactive(struct toplevel *toplevel, enum cursor_mode mode,
	uint32_t edges, bool by_compositor)
{
	struct server *server = toplevel->server;
	server->grabbed_toplevel = toplevel;
	server->cursor_mode = mode;
	server->grab_by_compositor = by_compositor;

	if (mode == CURSOR_MOVE) {
		server->grab_x = server->cursor->x - toplevel->scene_tree->node.x;
		server->grab_y = server->cursor->y - toplevel->scene_tree->node.y;
		return;
	}
	struct wlr_box *geo = &toplevel->xdg_toplevel->base->geometry;
	double border_x = (toplevel->scene_tree->node.x + geo->x) +
		((edges & WLR_EDGE_RIGHT) ? geo->width : 0);
	double border_y = (toplevel->scene_tree->node.y + geo->y) +
		((edges & WLR_EDGE_BOTTOM) ? geo->height : 0);
	server->grab_x = server->cursor->x - border_x;
	server->grab_y = server->cursor->y - border_y;
	server->grab_geobox = *geo;
	server->grab_geobox.x += toplevel->scene_tree->node.x;
	server->grab_geobox.y += toplevel->scene_tree->node.y;
	server->resize_edges = edges;
}

static void toplevel_map(struct wl_listener *listener, void *)
{
	struct toplevel *toplevel = wl_container_of(listener, toplevel, map);
	struct server *server = toplevel->server;
	// A new window opens where the cursor is, in what the panels leave free (the real
	// placement comes with the window management of 8.1.4).
	struct output *output = output_at_cursor(server);
	if (output != nullptr) {
		wlr_scene_node_set_position(&toplevel->scene_tree->node, output->usable.x, output->usable.y);
		wlr_log(WLR_DEBUG, "toplevel placed at %d,%d on %s", output->usable.x, output->usable.y,
			output->wlr_output->name);
	}
	wl_list_insert(&server->toplevels, &toplevel->link);
	view_focus(toplevel);
	wlr_log(WLR_INFO, "toplevel mapped");
}

static void toplevel_unmap(struct wl_listener *listener, void *)
{
	struct toplevel *toplevel = wl_container_of(listener, toplevel, unmap);
	struct server *server = toplevel->server;

	if (toplevel == server->grabbed_toplevel) {
		input_reset_cursor_mode(server);
	}
	wl_list_remove(&toplevel->link);

	// An unmapped window must not keep the keyboard: pass it to the next one.
	struct wlr_surface *surface = toplevel->xdg_toplevel->base->surface;
	if (server->seat->keyboard_state.focused_surface == surface) {
		if (wl_list_empty(&server->toplevels)) {
			wlr_seat_keyboard_notify_clear_focus(server->seat);
		} else {
			struct toplevel *next = wl_container_of(server->toplevels.next, next, link);
			view_focus(next);
		}
	}
	wlr_log(WLR_INFO, "toplevel unmapped");
}

static void toplevel_commit(struct wl_listener *listener, void *)
{
	struct toplevel *toplevel = wl_container_of(listener, toplevel, commit);
	if (toplevel->xdg_toplevel->base->initial_commit) {
		// Answer the first commit so the client can map: let it choose its size.
		wlr_xdg_toplevel_set_size(toplevel->xdg_toplevel, 0, 0);
	}
}

static void toplevel_destroy(struct wl_listener *listener, void *)
{
	struct toplevel *toplevel = wl_container_of(listener, toplevel, destroy);
	if (toplevel == toplevel->server->grabbed_toplevel) {
		input_reset_cursor_mode(toplevel->server);
	}
	wl_list_remove(&toplevel->map.link);
	wl_list_remove(&toplevel->unmap.link);
	wl_list_remove(&toplevel->commit.link);
	wl_list_remove(&toplevel->destroy.link);
	wl_list_remove(&toplevel->request_move.link);
	wl_list_remove(&toplevel->request_resize.link);
	wl_list_remove(&toplevel->request_maximize.link);
	wl_list_remove(&toplevel->request_fullscreen.link);
	free(toplevel);
}

// A client may only start a grab with the serial of the button press it received, and
// only while it has the pointer. The origin surface is not checked on purpose: the title
// bar of a client-side decoration is a subsurface, not the toplevel surface.
static bool grab_allowed(struct server *server, struct wlr_seat_client *client, uint32_t serial)
{
	return server->seat->pointer_state.focused_client == client &&
		wlr_seat_validate_pointer_grab_serial(server->seat, nullptr, serial);
}

static void toplevel_request_move(struct wl_listener *listener, void *data)
{
	struct toplevel *toplevel = wl_container_of(listener, toplevel, request_move);
	const struct wlr_xdg_toplevel_move_event *event = data;
	if (!grab_allowed(toplevel->server, event->seat, event->serial)) {
		return;
	}
	view_begin_interactive(toplevel, CURSOR_MOVE, 0, false);
}

static void toplevel_request_resize(struct wl_listener *listener, void *data)
{
	struct toplevel *toplevel = wl_container_of(listener, toplevel, request_resize);
	const struct wlr_xdg_toplevel_resize_event *event = data;
	if (!grab_allowed(toplevel->server, event->seat, event->serial)) {
		return;
	}
	view_begin_interactive(toplevel, CURSOR_RESIZE, event->edges, false);
}

// Maximize and fullscreen come in 8.1.4; xdg-shell still wants a configure as the answer.
static void toplevel_request_maximize(struct wl_listener *listener, void *)
{
	struct toplevel *toplevel = wl_container_of(listener, toplevel, request_maximize);
	if (toplevel->xdg_toplevel->base->initialized) {
		wlr_xdg_surface_schedule_configure(toplevel->xdg_toplevel->base);
	}
}

static void toplevel_request_fullscreen(struct wl_listener *listener, void *)
{
	struct toplevel *toplevel = wl_container_of(listener, toplevel, request_fullscreen);
	if (toplevel->xdg_toplevel->base->initialized) {
		wlr_xdg_surface_schedule_configure(toplevel->xdg_toplevel->base);
	}
}

static void server_new_xdg_toplevel(struct wl_listener *listener, void *data)
{
	struct server *server = wl_container_of(listener, server, new_xdg_toplevel);
	struct wlr_xdg_toplevel *xdg_toplevel = data;

	struct toplevel *toplevel = calloc(1, sizeof(*toplevel));
	if (toplevel == nullptr) {
		wl_resource_post_no_memory(xdg_toplevel->resource);
		return;
	}
	toplevel->scene_tree = wlr_scene_xdg_surface_create(server->windows_tree, xdg_toplevel->base);
	if (toplevel->scene_tree == nullptr) {
		free(toplevel);
		wl_resource_post_no_memory(xdg_toplevel->resource);
		return;
	}
	toplevel->kind = NODE_TOPLEVEL;
	toplevel->server = server;
	toplevel->xdg_toplevel = xdg_toplevel;
	toplevel->scene_tree->node.data = toplevel;
	xdg_toplevel->base->data = toplevel->scene_tree;

	struct wlr_surface *surface = xdg_toplevel->base->surface;
	toplevel->map.notify = toplevel_map;
	wl_signal_add(&surface->events.map, &toplevel->map);
	toplevel->unmap.notify = toplevel_unmap;
	wl_signal_add(&surface->events.unmap, &toplevel->unmap);
	toplevel->commit.notify = toplevel_commit;
	wl_signal_add(&surface->events.commit, &toplevel->commit);
	toplevel->destroy.notify = toplevel_destroy;
	wl_signal_add(&xdg_toplevel->events.destroy, &toplevel->destroy);
	toplevel->request_move.notify = toplevel_request_move;
	wl_signal_add(&xdg_toplevel->events.request_move, &toplevel->request_move);
	toplevel->request_resize.notify = toplevel_request_resize;
	wl_signal_add(&xdg_toplevel->events.request_resize, &toplevel->request_resize);
	toplevel->request_maximize.notify = toplevel_request_maximize;
	wl_signal_add(&xdg_toplevel->events.request_maximize, &toplevel->request_maximize);
	toplevel->request_fullscreen.notify = toplevel_request_fullscreen;
	wl_signal_add(&xdg_toplevel->events.request_fullscreen, &toplevel->request_fullscreen);
}

static void popup_commit(struct wl_listener *listener, void *)
{
	struct popup *popup = wl_container_of(listener, popup, commit);
	if (popup->xdg_popup->base->initial_commit) {
		wlr_xdg_surface_schedule_configure(popup->xdg_popup->base);
	}
}

static void popup_destroy(struct wl_listener *listener, void *)
{
	struct popup *popup = wl_container_of(listener, popup, destroy);
	wl_list_remove(&popup->commit.link);
	wl_list_remove(&popup->destroy.link);
	free(popup);
}

static void server_new_xdg_popup(struct wl_listener *, void *data)
{
	struct wlr_xdg_popup *xdg_popup = data;

	// A popup of a layer surface has no parent yet: the layer-shell request that gives it
	// one makes layer.c handle it. If that never comes, wlroots refuses its first commit.
	if (xdg_popup->parent == nullptr) {
		return;
	}
	// Otherwise the parent must be an xdg surface with a scene tree; anything else is refused.
	struct wlr_xdg_surface *parent = wlr_xdg_surface_try_from_wlr_surface(xdg_popup->parent);
	if (parent == nullptr || parent->data == nullptr) {
		wlr_log(WLR_ERROR, "popup without a usable parent: refused");
		wlr_xdg_popup_destroy(xdg_popup);
		return;
	}
	struct popup *popup = calloc(1, sizeof(*popup));
	if (popup == nullptr) {
		wl_resource_post_no_memory(xdg_popup->resource);
		return;
	}
	struct wlr_scene_tree *tree = wlr_scene_xdg_surface_create(parent->data, xdg_popup->base);
	if (tree == nullptr) {
		free(popup);
		wl_resource_post_no_memory(xdg_popup->resource);
		return;
	}
	xdg_popup->base->data = tree;
	popup->xdg_popup = xdg_popup;
	popup->commit.notify = popup_commit;
	wl_signal_add(&xdg_popup->base->surface->events.commit, &popup->commit);
	popup->destroy.notify = popup_destroy;
	wl_signal_add(&xdg_popup->events.destroy, &popup->destroy);
}

bool view_init(struct server *server)
{
	wl_list_init(&server->toplevels);
	server->xdg_shell = wlr_xdg_shell_create(server->display, 6);
	if (server->xdg_shell == nullptr) {
		wlr_log(WLR_ERROR, "cannot create xdg-shell");
		return false;
	}
	server->new_xdg_toplevel.notify = server_new_xdg_toplevel;
	wl_signal_add(&server->xdg_shell->events.new_toplevel, &server->new_xdg_toplevel);
	server->new_xdg_popup.notify = server_new_xdg_popup;
	wl_signal_add(&server->xdg_shell->events.new_popup, &server->new_xdg_popup);
	server->view_ready = true;
	return true;
}

void view_finish(struct server *server)
{
	if (!server->view_ready) {
		return;
	}
	wl_list_remove(&server->new_xdg_toplevel.link);
	wl_list_remove(&server->new_xdg_popup.link);
	server->view_ready = false;
}

// Windows whose output went away (or that were never inside one) come back to the first
// output, so that no window is lost off screen after an unplug.
void view_rescue_offscreen(struct server *server)
{
	struct toplevel *toplevel;
	wl_list_for_each(toplevel, &server->toplevels, link) {
		struct wlr_box *geo = &toplevel->xdg_toplevel->base->geometry;
		double cx = toplevel->scene_tree->node.x + geo->x + geo->width / 2.0;
		double cy = toplevel->scene_tree->node.y + geo->y + geo->height / 2.0;
		if (wlr_output_layout_output_at(server->output_layout, cx, cy) != nullptr) {
			continue;
		}
		if (wl_list_empty(&server->outputs)) {
			return; // no output at all: keep them where they are until one comes back
		}
		struct output *first = wl_container_of(server->outputs.next, first, link);
		wlr_scene_node_set_position(&toplevel->scene_tree->node, first->usable.x, first->usable.y);
		wlr_log(WLR_INFO, "window moved to %s: its output went away", first->wlr_output->name);
	}
}
