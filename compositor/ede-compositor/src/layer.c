// SPDX-License-Identifier: GPL-2.0-or-later
// wlr-layer-shell: the panel, the desktop, notifications and the lock screen are layer
// surfaces. Each output keeps its layer surfaces in four lists (background, bottom, top,
// overlay); `layer_arrange` places them and works out what is left for the windows.
// Behaviour cross-checked against the protocol text; dwl (GPL-3) was only read.

#include <stdlib.h>
#include <string.h>

#include <wlr/types/wlr_compositor.h>
#include <wlr/types/wlr_xdg_shell.h>
#include <wlr/util/log.h>

#include "server.h"

struct layer {
	enum node_kind kind; // first: see node_kind
	struct server *server;
	struct wlr_layer_surface_v1 *layer_surface;
	struct wlr_scene_layer_surface_v1 *scene;
	struct output *output;
	struct wl_list link; // output->layers[layer]
	enum zwlr_layer_shell_v1_layer layer;
	bool mapped;
	struct wl_listener commit;
	struct wl_listener map;
	struct wl_listener unmap;
	struct wl_listener destroy;
	struct wl_listener new_popup;
	int popups; // popups alive whose parent is this surface
};

// A popup of a layer surface lives in its own tree above the windows and the top layer, so
// that a menu opened from the desktop (background layer) is not hidden by a window. `holder`
// is placed at the layer surface's origin and moves with it.
struct layer_popup {
	struct layer *layer; // nullptr once the layer surface is gone
	struct wlr_xdg_popup *xdg_popup;
	struct wlr_scene_tree *holder;
	struct wl_listener commit;
	struct wl_listener destroy;
	struct wl_listener layer_destroy;
};

static constexpr int KEYBOARD_NONE = ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_NONE;

static bool layer_has_keyboard(const struct layer *layer)
{
	return layer->layer_surface->current.keyboard_interactive != KEYBOARD_NONE;
}

// ---- keyboard ----

static void layer_give_keyboard(struct layer *layer)
{
	struct server *server = layer->server;
	struct wlr_seat *seat = server->seat;
	struct wlr_surface *surface = layer->layer_surface->surface;
	struct wlr_keyboard *keyboard = wlr_seat_get_keyboard(seat);
	if (keyboard == nullptr || seat->keyboard_state.focused_surface == surface ||
	    lock_active(server)) { // the session locker holds the keyboard
		return;
	}
	struct wlr_surface *prev_surface = seat->keyboard_state.focused_surface;
	if (prev_surface != nullptr) {
		struct wlr_xdg_toplevel *prev = wlr_xdg_toplevel_try_from_wlr_surface(prev_surface);
		if (prev != nullptr) {
			wlr_xdg_toplevel_set_activated(prev, false);
		}
	}
	wlr_seat_keyboard_notify_enter(seat, surface, keyboard->keycodes, keyboard->num_keycodes,
		&keyboard->modifiers);
}

// The keyboard goes back to the most recent window when a layer surface lets go of it.
static void layer_release_keyboard(struct layer *layer)
{
	struct server *server = layer->server;
	if (server->exclusive_layer == layer) {
		server->exclusive_layer = nullptr;
	}
	if (server->menu_layer == layer) {
		server->menu_layer = nullptr;
	}
	if (server->seat->keyboard_state.focused_surface != layer->layer_surface->surface) {
		return;
	}
	if (wl_list_empty(&server->toplevels)) {
		wlr_seat_keyboard_notify_clear_focus(server->seat);
		return;
	}
	struct toplevel *next = wl_container_of(server->toplevels.next, next, link);
	// view_focus returns early when the surface is already the focused one: clear first
	wlr_seat_keyboard_notify_clear_focus(server->seat);
	view_focus(next);
}

bool layer_click_focus(struct layer *layer)
{
	if (layer == nullptr || !layer->mapped || !layer_has_keyboard(layer) ||
	    layer->server->exclusive_layer != nullptr) {
		return false;
	}
	// any layer: the desktop is in the background one and needs Delete and F2
	layer_give_keyboard(layer);
	return true;
}

void layer_menu_keyboard(struct server *server, const char *name)
{
	if (server->exclusive_layer != nullptr || lock_active(server)) {
		return;
	}
	struct output *output;
	wl_list_for_each(output, &server->outputs, link) {
		for (int i = LAYER_COUNT - 1; i >= ZWLR_LAYER_SHELL_V1_LAYER_TOP; i--) {
			struct layer *layer;
			wl_list_for_each(layer, &output->layers[i], link) {
				if (layer->mapped && layer_has_keyboard(layer) &&
				    strcmp(layer->layer_surface->namespace, name) == 0) {
					layer_give_keyboard(layer);
					server->menu_layer = layer;
					return;
				}
			}
		}
	}
}

// Gives the keyboard to the next panel or desktop that takes it, and after the last one back to
// the window, so that they can be used with no pointer (the cycle-panels action).
void layer_cycle_keyboard(struct server *server)
{
	if (server->exclusive_layer != nullptr || lock_active(server)) {
		return;
	}
	struct wlr_surface *focused = server->seat->keyboard_state.focused_surface;
	struct layer *first = nullptr;
	struct layer *current = nullptr;
	struct output *output;
	wl_list_for_each(output, &server->outputs, link) {
		for (int i = LAYER_COUNT - 1; i >= 0; i--) { // panels before the desktop
			struct layer *layer;
			wl_list_for_each(layer, &output->layers[i], link) {
				if (!layer->mapped || !layer_has_keyboard(layer)) {
					continue;
				}
				if (current != nullptr) {
					layer_give_keyboard(layer);
					return;
				}
				if (first == nullptr) {
					first = layer;
				}
				if (layer->layer_surface->surface == focused) {
					current = layer;
				}
			}
		}
	}
	if (current != nullptr) {
		layer_release_keyboard(current);
		// with no window to go back to, round again
		if (first != current && server->seat->keyboard_state.focused_surface == nullptr) {
			layer_give_keyboard(first);
		}
	} else if (first != nullptr) {
		layer_give_keyboard(first);
	}
}

// ---- arrangement ----

static bool layer_is_exclusive_zone(const struct layer *layer)
{
	return layer->layer_surface->current.exclusive_zone > 0;
}

void layer_arrange(struct output *output)
{
	if (output->dying) {
		return;
	}
	struct wlr_output *wlr_output = output->wlr_output;
	int width = 0;
	int height = 0;
	wlr_output_effective_resolution(wlr_output, &width, &height);
	struct wlr_box full = {0, 0, width, height};
	struct wlr_box usable = full;

	// Surfaces that reserve space first, from the top layer down, then the rest inside what is left.
	for (int pass = 0; pass < 2; pass++) {
		for (int i = LAYER_COUNT - 1; i >= 0; i--) {
			struct layer *layer;
			wl_list_for_each(layer, &output->layers[i], link) {
				if (!layer->layer_surface->initialized ||
				    layer_is_exclusive_zone(layer) != (pass == 0)) {
					continue;
				}
				wlr_scene_layer_surface_v1_configure(layer->scene, &full, &usable);
			}
		}
	}

	struct wlr_box layout_box;
	wlr_output_layout_get_box(output->server->output_layout, wlr_output, &layout_box);
	struct wlr_box before = output->usable;
	output->usable = usable;
	output->usable.x += layout_box.x;
	output->usable.y += layout_box.y;
	if (memcmp(&before, &output->usable, sizeof(before)) != 0) {
		wlr_log(WLR_DEBUG, "output %s usable area %d,%d %dx%d", wlr_output->name, output->usable.x,
			output->usable.y, output->usable.width, output->usable.height);
		view_refit(output->server); // maximized windows follow the panels
	}

	// A keyboard-exclusive surface in the top or overlay layer takes the keyboard.
	struct server *server = output->server;
	for (int i = LAYER_COUNT - 1; i >= ZWLR_LAYER_SHELL_V1_LAYER_TOP; i--) {
		struct layer *layer;
		wl_list_for_each(layer, &output->layers[i], link) {
			if (layer->mapped && layer->layer_surface->current.keyboard_interactive ==
			    ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_EXCLUSIVE) {
				server->exclusive_layer = layer;
				layer_give_keyboard(layer);
				return;
			}
		}
	}
}

// ---- layer surface events ----

static void layer_commit(struct wl_listener *listener, void *)
{
	struct layer *layer = wl_container_of(listener, layer, commit);
	struct wlr_layer_surface_v1 *layer_surface = layer->layer_surface;
	// The protocol allows a size of 0 only along an axis anchored to both edges (the
	// compositor then chooses it). wlroots does not check it, and a client that asks for
	// height 0 anchored to one edge would get the whole output (a panel as tall as the screen).
	const struct wlr_layer_surface_v1_state *asked = &layer_surface->pending;
	const uint32_t both_horizontal = ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT | ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT;
	const uint32_t both_vertical = ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP | ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM;
	if ((asked->desired_width == 0 && (asked->anchor & both_horizontal) != both_horizontal) ||
	    (asked->desired_height == 0 && (asked->anchor & both_vertical) != both_vertical)) {
		wlr_log(WLR_ERROR, "layer surface '%s': size %ux%u with anchor %u is invalid; client disconnected",
			layer_surface->namespace, asked->desired_width, asked->desired_height, asked->anchor);
		wl_resource_post_error(layer_surface->resource, ZWLR_LAYER_SURFACE_V1_ERROR_INVALID_SIZE,
			"a size of 0 needs the surface anchored to both opposite edges");
		return;
	}
	if (!layer_surface->initialized) {
		return;
	}
	if (layer_surface->current.layer != layer->layer) {
		// The client moved the surface to another layer.
		layer->layer = layer_surface->current.layer;
		wl_list_remove(&layer->link);
		wl_list_insert(&layer->output->layers[layer->layer], &layer->link);
		wlr_scene_node_reparent(&layer->scene->tree->node, layer->server->layer_trees[layer->layer]);
	}
	if (layer->server->exclusive_layer == layer &&
	    layer_surface->current.keyboard_interactive != ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_EXCLUSIVE) {
		layer_release_keyboard(layer);
	}
	// Arranging answers with a configure, and the client answers a configure with a commit:
	// do it only for the first commit and for commits that change the state (anchors, size,
	// margins, exclusive zone...), not for the ones that only bring a new buffer.
	if (layer_surface->initial_commit || layer_surface->current.committed != 0) {
		layer_arrange(layer->output);
	}
}

static void layer_map(struct wl_listener *listener, void *)
{
	struct layer *layer = wl_container_of(listener, layer, map);
	layer->mapped = true;
	wlr_log(WLR_DEBUG, "layer surface mapped on %s", layer->output->wlr_output->name);
	layer_arrange(layer->output);
}

static void layer_unmap(struct wl_listener *listener, void *)
{
	struct layer *layer = wl_container_of(listener, layer, unmap);
	layer->mapped = false;
	layer_release_keyboard(layer);
}

// ---- popups of layer surfaces ----

static void layer_popup_place(struct layer_popup *popup)
{
	if (popup->layer == nullptr) {
		return;
	}
	int lx = 0;
	int ly = 0;
	wlr_scene_node_coords(&popup->layer->scene->tree->node, &lx, &ly);
	wlr_scene_node_set_position(&popup->holder->node, lx, ly);
}

static struct wlr_box surface_coords(const struct layer *layer, struct wlr_box box)
{
	int lx = 0;
	int ly = 0;
	wlr_scene_node_coords(&layer->scene->tree->node, &lx, &ly);
	box.x -= lx;
	box.y -= ly;
	return box;
}

// The whole output of the layer surface, in the surface's coordinates.
static struct wlr_box layer_output_area(const struct layer *layer)
{
	struct wlr_box box;
	wlr_output_layout_get_box(layer->server->output_layout, layer->output->wlr_output, &box);
	return surface_coords(layer, box);
}

// A bar at the top or bottom edge (not a column, nor the whole screen) that reserves no room,
// such as a narrow panel or one that hides, is still not to be covered by its own menus: `box`,
// in the surface's coordinates, is cut at the bar.
static void keep_off_bar(const struct layer *layer, struct wlr_box *box)
{
	const uint32_t anchor = layer->layer_surface->current.anchor;
	const bool top = anchor & ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP;
	const bool bottom = anchor & ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM;
	const bool left = anchor & ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT;
	const bool right = anchor & ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT;
	const int height = (int)layer->layer_surface->current.actual_height;
	if (top == bottom || left != right || height * 8 > layer_output_area(layer).height) {
		return;
	}
	const int box_end = box->y + box->height;
	if (bottom && box_end > 0) {
		box->height = -box->y;
	} else if (top && box->y < height) {
		box->y = height;
		box->height = box_end - height;
	}
}

// What the panels leave free of the output of the layer surface, in the surface's coordinates;
// the whole output when all of it is taken.
static struct wlr_box layer_free_area(const struct layer *layer)
{
	const struct wlr_box usable = layer->output->usable;
	struct wlr_box box = usable.width <= 0 || usable.height <= 0 ?
		layer_output_area(layer) : surface_coords(layer, usable);
	keep_off_bar(layer, &box);
	return box;
}

static bool box_holds(const struct wlr_box *box, const struct wlr_box *inner)
{
	return inner->x >= box->x && inner->y >= box->y && inner->x + inner->width <= box->x + box->width &&
		inner->y + inner->height <= box->y + box->height;
}

bool layer_popup_area(const struct wlr_layer_surface_v1 *layer_surface, struct wlr_box *box)
{
	const struct layer *layer = layer_surface->data;
	if (layer == nullptr || layer->output == nullptr) {
		return false;
	}
	*box = layer_free_area(layer);
	return true;
}

static void layer_popup_commit(struct wl_listener *listener, void *)
{
	struct layer_popup *popup = wl_container_of(listener, popup, commit);
	if (popup->layer == nullptr) {
		return;
	}
	if (popup->xdg_popup->base->initial_commit) {
		// Keep the popup inside what the panels leave free, so a menu of the panel opens above
		// (or below) the panel and not over it.
		struct wlr_box box = layer_free_area(popup->layer);
		wlr_xdg_popup_unconstrain_from_box(popup->xdg_popup, &box);
		// A popup that does not fit there may use the whole output: a tooltip that can only
		// flip still covers part of its panel, and would be left off the screen.
		if (!box_holds(&box, &popup->xdg_popup->scheduled.geometry)) {
			wlr_xdg_positioner_rules_get_geometry(&popup->xdg_popup->scheduled.rules,
				&popup->xdg_popup->scheduled.geometry);
			struct wlr_box whole = layer_output_area(popup->layer);
			wlr_xdg_popup_unconstrain_from_box(popup->xdg_popup, &whole);
		}
		wlr_xdg_surface_schedule_configure(popup->xdg_popup->base);
	}
	layer_popup_place(popup);
}

static void layer_popup_layer_destroy(struct wl_listener *listener, void *)
{
	// The layer surface is going away: its popups die with it (wlroots sends popup_done).
	struct layer_popup *popup = wl_container_of(listener, popup, layer_destroy);
	popup->layer = nullptr;
	wl_list_remove(&popup->layer_destroy.link);
	wl_list_init(&popup->layer_destroy.link);
}

static void layer_popup_destroy(struct wl_listener *listener, void *)
{
	struct layer_popup *popup = wl_container_of(listener, popup, destroy);
	wl_list_remove(&popup->commit.link);
	wl_list_remove(&popup->destroy.link);
	wl_list_remove(&popup->layer_destroy.link);
	wlr_scene_node_destroy(&popup->holder->node);
	// The last menu of a surface that borrowed the keyboard is closed: give it back.
	struct layer *layer = popup->layer;
	if (layer != nullptr && --layer->popups == 0 && layer->server->menu_layer == layer) {
		layer_release_keyboard(layer);
	}
	free(popup);
}

static void layer_new_popup(struct wl_listener *listener, void *data)
{
	struct layer *layer = wl_container_of(listener, layer, new_popup);
	struct wlr_xdg_popup *xdg_popup = data;
	struct layer_popup *popup = calloc(1, sizeof(*popup));
	if (popup == nullptr) {
		wl_resource_post_no_memory(xdg_popup->resource);
		return;
	}
	popup->holder = wlr_scene_tree_create(layer->server->popup_tree);
	struct wlr_scene_tree *tree = popup->holder != nullptr
		? wlr_scene_xdg_surface_create(popup->holder, xdg_popup->base) : nullptr;
	if (tree == nullptr) {
		if (popup->holder != nullptr) {
			wlr_scene_node_destroy(&popup->holder->node);
		}
		free(popup);
		wl_resource_post_no_memory(xdg_popup->resource);
		return;
	}
	xdg_popup->base->data = tree;
	popup->layer = layer;
	layer->popups++;
	popup->xdg_popup = xdg_popup;
	popup->commit.notify = layer_popup_commit;
	wl_signal_add(&xdg_popup->base->surface->events.commit, &popup->commit);
	popup->destroy.notify = layer_popup_destroy;
	wl_signal_add(&xdg_popup->events.destroy, &popup->destroy);
	popup->layer_destroy.notify = layer_popup_layer_destroy;
	wl_signal_add(&layer->layer_surface->events.destroy, &popup->layer_destroy);
	layer_popup_place(popup);
}

static void layer_destroy(struct wl_listener *listener, void *)
{
	struct layer *layer = wl_container_of(listener, layer, destroy);
	struct output *output = layer->output;
	layer_release_keyboard(layer);
	wl_list_remove(&layer->commit.link);
	wl_list_remove(&layer->map.link);
	wl_list_remove(&layer->unmap.link);
	wl_list_remove(&layer->destroy.link);
	wl_list_remove(&layer->new_popup.link);
	wl_list_remove(&layer->link);
	layer->layer_surface->data = nullptr;
	free(layer);
	if (output != nullptr) {
		layer_arrange(output); // returns at once if the output is going away
	}
}

static void server_new_layer_surface(struct wl_listener *listener, void *data)
{
	struct server *server = wl_container_of(listener, server, new_layer_surface);
	struct wlr_layer_surface_v1 *layer_surface = data;

	// A surface that names no output gets the one under the cursor.
	struct output *output = nullptr;
	if (layer_surface->output != nullptr) {
		output = layer_surface->output->data;
	} else {
		output = output_at_cursor(server);
	}
	if (output == nullptr || output->dying) {
		wlr_log(WLR_INFO, "layer surface without an output: closed");
		wlr_layer_surface_v1_destroy(layer_surface);
		return;
	}
	layer_surface->output = output->wlr_output;

	enum zwlr_layer_shell_v1_layer which = layer_surface->pending.layer;
	if ((int)which < 0 || (int)which >= LAYER_COUNT) {
		wlr_layer_surface_v1_destroy(layer_surface);
		return;
	}
	struct layer *layer = calloc(1, sizeof(*layer));
	if (layer == nullptr) {
		wl_resource_post_no_memory(layer_surface->resource);
		return;
	}
	layer->scene = wlr_scene_layer_surface_v1_create(server->layer_trees[which], layer_surface);
	if (layer->scene == nullptr) {
		free(layer);
		wl_resource_post_no_memory(layer_surface->resource);
		return;
	}
	layer->kind = NODE_LAYER;
	layer->server = server;
	layer->layer_surface = layer_surface;
	layer->output = output;
	layer->layer = which;
	layer_surface->data = layer;
	layer->scene->tree->node.data = layer;
	wl_list_insert(&output->layers[which], &layer->link);

	struct wlr_surface *surface = layer_surface->surface;
	layer->commit.notify = layer_commit;
	wl_signal_add(&surface->events.commit, &layer->commit);
	layer->map.notify = layer_map;
	wl_signal_add(&surface->events.map, &layer->map);
	layer->unmap.notify = layer_unmap;
	wl_signal_add(&surface->events.unmap, &layer->unmap);
	layer->destroy.notify = layer_destroy;
	wl_signal_add(&layer_surface->events.destroy, &layer->destroy);
	layer->new_popup.notify = layer_new_popup;
	wl_signal_add(&layer_surface->events.new_popup, &layer->new_popup);
	wlr_log(WLR_DEBUG, "layer surface '%s' on %s, layer %d", layer_surface->namespace,
		output->wlr_output->name, (int)which);
}

void layer_output_gone(struct output *output)
{
	output->dying = true;
	for (int i = 0; i < LAYER_COUNT; i++) {
		struct layer *layer;
		struct layer *tmp;
		wl_list_for_each_safe(layer, tmp, &output->layers[i], link) {
			// Closes the surface (`closed` goes to the client, which may open it elsewhere).
			layer->output = nullptr;
			wlr_layer_surface_v1_destroy(layer->layer_surface);
		}
	}
}

// ---- setup ----

bool layer_init(struct server *server)
{
	// Created in stacking order, bottom first.
	server->layer_trees[ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND] = wlr_scene_tree_create(&server->scene->tree);
	server->layer_trees[ZWLR_LAYER_SHELL_V1_LAYER_BOTTOM] = wlr_scene_tree_create(&server->scene->tree);
	server->windows_tree = wlr_scene_tree_create(&server->scene->tree);
	server->layer_trees[ZWLR_LAYER_SHELL_V1_LAYER_TOP] = wlr_scene_tree_create(&server->scene->tree);
	server->fullscreen_tree = wlr_scene_tree_create(&server->scene->tree);
	server->popup_tree = wlr_scene_tree_create(&server->scene->tree);
	server->layer_trees[ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY] = wlr_scene_tree_create(&server->scene->tree);
	for (int i = 0; i < LAYER_COUNT; i++) {
		if (server->layer_trees[i] == nullptr) {
			wlr_log(WLR_ERROR, "cannot create the layer trees");
			return false;
		}
	}
	if (server->windows_tree == nullptr || server->popup_tree == nullptr ||
	    server->fullscreen_tree == nullptr) {
		wlr_log(WLR_ERROR, "cannot create the layer trees");
		return false;
	}
	server->layer_shell = wlr_layer_shell_v1_create(server->display, 4);
	if (server->layer_shell == nullptr) {
		wlr_log(WLR_ERROR, "cannot create wlr-layer-shell");
		return false;
	}
	server->new_layer_surface.notify = server_new_layer_surface;
	wl_signal_add(&server->layer_shell->events.new_surface, &server->new_layer_surface);
	server->layer_ready = true;
	return true;
}

void layer_finish(struct server *server)
{
	if (!server->layer_ready) {
		return;
	}
	wl_list_remove(&server->new_layer_surface.link);
	server->layer_ready = false;
}
