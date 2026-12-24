// SPDX-License-Identifier: GPL-2.0-or-later
// Windows (xdg-shell): map, focus, interactive move and resize, popups, placement.
// Derived from tinywl (wlroots, CC0).

#include <stdio.h>
#include <stdlib.h>

#include <linux/input-event-codes.h>
#include <wlr/types/wlr_xdg_dialog_v1.h>
#include <wlr/types/wlr_compositor.h>
#include <wlr/types/wlr_xdg_decoration_v1.h>
#include <wlr/types/wlr_xdg_shell.h>
#include <wlr/util/log.h>

#include "server.h"

struct popup {
	struct server *server;
	struct wlr_xdg_popup *xdg_popup;
	struct wl_listener commit;
	struct wl_listener destroy;
};

static void set_active(struct toplevel *toplevel, bool active)
{
	if (toplevel->active != active) {
		toplevel->active = active;
		decor_update(toplevel);
		foreign_update(toplevel);
	}
}

// On the screen: mapped, not minimized and on the workspace that is shown.
bool view_visible(const struct toplevel *toplevel)
{
	return toplevel->mapped && !toplevel->minimized &&
		toplevel->workspace == toplevel->server->workspace;
}

static void update_visibility(struct toplevel *toplevel)
{
	wlr_scene_node_set_enabled(&toplevel->scene_tree->node, view_visible(toplevel));
	foreign_sync(toplevel);
	idle_update_inhibit(toplevel->server);
}

// Dialogs stay above the window they belong to, also when that window is focused or raised.
// The depth is bounded: a client chooses the chain of parents.
static void raise_dialogs(struct server *server, const struct toplevel *parent, int depth)
{
	struct toplevel *child;
	wl_list_for_each(child, &server->toplevels, link) {
		if (depth < 8 && child->mapped && child->xdg_toplevel->parent == parent->xdg_toplevel) {
			wlr_scene_node_raise_to_top(&child->scene_tree->node);
			raise_dialogs(server, child, depth + 1);
		}
	}
}

// The modal dialog (xdg-dialog) that stands in front of the window, or the window itself.
static struct toplevel *modal_dialog(struct toplevel *toplevel, int depth)
{
	struct toplevel *child;
	wl_list_for_each(child, &toplevel->server->toplevels, link) {
		if (depth >= 8 || child->xdg_toplevel->parent != toplevel->xdg_toplevel || !view_visible(child)) {
			continue;
		}
		struct wlr_xdg_dialog_v1 *dialog = wlr_xdg_dialog_v1_try_from_wlr_xdg_toplevel(child->xdg_toplevel);
		if (dialog != nullptr && dialog->modal) {
			return modal_dialog(child, depth + 1);
		}
	}
	return toplevel;
}

// Keyboard focus only; pointer focus follows the cursor.
void view_focus(struct toplevel *toplevel)
{
	if (toplevel == nullptr || !view_visible(toplevel)) {
		return;
	}
	struct server *server = toplevel->server;
	if (server->exclusive_layer != nullptr || lock_active(server)) {
		return; // a layer surface (a launcher) or the session locker holds the keyboard
	}
	// a window with a modal dialog does not take the focus: the dialog does
	struct toplevel *dialog = modal_dialog(toplevel, 0);
	if (dialog != toplevel) {
		wlr_scene_node_raise_to_top(&toplevel->scene_tree->node);
		toplevel = dialog;
		wlr_scene_node_raise_to_top(&toplevel->scene_tree->node);
	}
	struct wlr_seat *seat = server->seat;
	struct wlr_surface *surface = toplevel->xdg_toplevel->base->surface;
	if (server->focused == toplevel && seat->keyboard_state.focused_surface == surface) {
		return;
	}
	struct toplevel *previous = server->focused;
	if (previous != nullptr && previous != toplevel) {
		wlr_xdg_toplevel_set_activated(previous->xdg_toplevel, false);
		set_active(previous, false);
	}
	server->focused = toplevel;
	wlr_scene_node_raise_to_top(&toplevel->scene_tree->node);
	raise_dialogs(server, toplevel, 0);
	wl_list_remove(&toplevel->link);
	wl_list_insert(&server->toplevels, &toplevel->link);
	wlr_xdg_toplevel_set_activated(toplevel->xdg_toplevel, true);
	set_active(toplevel, true);

	struct wlr_keyboard *keyboard = wlr_seat_get_keyboard(seat);
	if (keyboard != nullptr) {
		wlr_seat_keyboard_notify_enter(seat, surface, keyboard->keycodes,
			keyboard->num_keycodes, &keyboard->modifiers);
	}
}

// The window that has the keyboard: the most recently focused one that is on screen.
struct toplevel *view_current(struct server *server)
{
	struct toplevel *toplevel;
	wl_list_for_each(toplevel, &server->toplevels, link) {
		if (view_visible(toplevel)) {
			return toplevel;
		}
	}
	return nullptr;
}

void view_list_boxes(struct server *server, char *text, size_t size)
{
	size_t length = 0;
	text[0] = '\0';
	struct toplevel *toplevel;
	wl_list_for_each(toplevel, &server->toplevels, link) {
		if (!view_visible(toplevel)) {
			continue;
		}
		struct wlr_box box = view_client_box(toplevel);
		struct decor_insets in = decor_insets(toplevel);
		int width = box.width + in.left + in.right;
		int height = box.height + in.top + in.bottom;
		if (box.width <= 0 || box.height <= 0) {
			continue;
		}
		int n = snprintf(text + length, size - length, "%s%d,%d %dx%d", length > 0 ? ";" : "",
			box.x - in.left, box.y - in.top, width, height);
		if (n < 0 || (size_t)n >= size - length) {
			text[length] = '\0'; // the windows that do not fit are left out
			return;
		}
		length += (size_t)n;
	}
}

struct toplevel *scene_pick(struct server *server, double lx, double ly,
	struct wlr_surface **surface, double *sx, double *sy, struct layer **layer)
{
	*layer = nullptr;
	*surface = nullptr;
	struct wlr_scene_node *node = wlr_scene_node_at(&server->scene->tree.node, lx, ly, sx, sy);
	if (node == nullptr) {
		return nullptr;
	}
	// A surface, or a part of a window frame: the frame has no surface.
	struct wlr_scene_surface *scene_surface = nullptr;
	if (node->type == WLR_SCENE_NODE_BUFFER) {
		scene_surface = wlr_scene_surface_try_from_buffer(wlr_scene_buffer_from_node(node));
	} else if (node->type != WLR_SCENE_NODE_RECT) {
		return nullptr;
	}
	if (scene_surface != nullptr) {
		*surface = scene_surface->surface;
	}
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

struct wlr_box view_client_box(const struct toplevel *toplevel)
{
	int x = 0;
	int y = 0;
	wlr_scene_node_coords(&toplevel->scene_tree->node, &x, &y);
	const struct wlr_box *geo = &toplevel->xdg_toplevel->base->geometry;
	return (struct wlr_box){x, y, geo->width, geo->height};
}

void view_begin_interactive(struct toplevel *toplevel, enum cursor_mode mode,
	uint32_t edges, bool by_compositor)
{
	struct server *server = toplevel->server;
	if (toplevel->maximized || toplevel->fullscreen) {
		return; // a maximized window is not moved or resized by hand
	}
	server->grabbed_toplevel = toplevel;
	server->cursor_mode = mode;
	server->grab_by_compositor = by_compositor;
	struct wlr_box box = view_client_box(toplevel);

	if (mode == CURSOR_MOVE) {
		server->grab_x = server->cursor->x - box.x;
		server->grab_y = server->cursor->y - box.y;
		return;
	}
	double border_x = box.x + ((edges & WLR_EDGE_RIGHT) ? box.width : 0);
	double border_y = box.y + ((edges & WLR_EDGE_BOTTOM) ? box.height : 0);
	server->grab_x = server->cursor->x - border_x;
	server->grab_y = server->cursor->y - border_y;
	server->grab_geobox = box;
	server->resize_edges = edges;
}

// ---- state: maximized, full screen, minimized ----

static struct toplevel *toplevel_of(const struct wlr_xdg_toplevel *xdg_toplevel)
{
	struct wlr_scene_tree *tree = xdg_toplevel->base->data;
	return tree != nullptr ? tree->node.data : nullptr;
}

// The output a window is on (where its middle is), or the one with the cursor.
static struct output *output_of(struct toplevel *toplevel)
{
	struct wlr_box box = view_client_box(toplevel);
	struct wlr_output *wlr_output = wlr_output_layout_output_at(toplevel->server->output_layout,
		box.x + box.width / 2.0, box.y + box.height / 2.0);
	if (wlr_output != nullptr && wlr_output->data != nullptr) {
		return wlr_output->data;
	}
	return output_at_cursor(toplevel->server);
}

// Sends a size only when it is not already the one asked for (a configure the client
// answers with a commit that asks for the same again would never end).
static void ask_size(struct toplevel *toplevel, int width, int height)
{
	const struct wlr_xdg_toplevel_configure *scheduled = &toplevel->xdg_toplevel->scheduled;
	if (scheduled->width != width || scheduled->height != height) {
		wlr_xdg_toplevel_set_size(toplevel->xdg_toplevel, width, height);
	}
}

// A maximized or full screen window fills its area: the output minus the panels, or all of it.
static void fit_to_area(struct toplevel *toplevel)
{
	if (!toplevel->mapped || (!toplevel->maximized && !toplevel->fullscreen)) {
		return;
	}
	struct output *output = output_of(toplevel);
	if (output == nullptr) {
		return;
	}
	struct wlr_box area = output->usable;
	if (toplevel->fullscreen) {
		wlr_output_layout_get_box(toplevel->server->output_layout, output->wlr_output, &area);
	}
	struct decor_insets in = decor_insets(toplevel);
	int width = area.width - in.left - in.right;
	int height = area.height - in.top - in.bottom;
	if (width <= 0 || height <= 0) {
		return;
	}
	wlr_log(WLR_DEBUG, "fit %s: client at %d,%d size %dx%d (area %d,%d %dx%d)",
		toplevel->fullscreen ? "fullscreen" : "maximized", area.x + in.left, area.y + in.top,
		width, height, area.x, area.y, area.width, area.height);
	wlr_scene_node_set_position(&toplevel->scene_tree->node, area.x + in.left, area.y + in.top);
	ask_size(toplevel, width, height);
}

static void leave_special_state(struct toplevel *toplevel)
{
	if (toplevel->maximized || toplevel->fullscreen) {
		fit_to_area(toplevel);
		return;
	}
	wlr_log(WLR_DEBUG, "restore: client at %d,%d size %dx%d", toplevel->saved.x, toplevel->saved.y,
		toplevel->saved.width, toplevel->saved.height);
	wlr_scene_node_set_position(&toplevel->scene_tree->node, toplevel->saved.x, toplevel->saved.y);
	ask_size(toplevel, toplevel->saved.width, toplevel->saved.height);
}

void view_set_maximized(struct toplevel *toplevel, bool maximized)
{
	if (toplevel->maximized == maximized) {
		return;
	}
	if (maximized && !toplevel->fullscreen && !decor_can_maximize(toplevel) &&
	    toplevel->decoration != nullptr) {
		return; // a dialog or a window of fixed size is not maximized
	}
	if (maximized && !toplevel->fullscreen) {
		toplevel->saved = view_client_box(toplevel);
		wlr_log(WLR_DEBUG, "maximize: saved %d,%d %dx%d", toplevel->saved.x, toplevel->saved.y,
			toplevel->saved.width, toplevel->saved.height);
	}
	toplevel->maximized = maximized;
	wlr_xdg_toplevel_set_maximized(toplevel->xdg_toplevel, maximized);
	if (toplevel->mapped) {
		if (toplevel == toplevel->server->grabbed_toplevel) {
			input_reset_cursor_mode(toplevel->server);
		}
		if (maximized) {
			fit_to_area(toplevel);
		} else {
			leave_special_state(toplevel);
		}
		decor_update(toplevel);
		foreign_update(toplevel);
	}
}

void view_set_fullscreen(struct toplevel *toplevel, bool fullscreen)
{
	if (toplevel->fullscreen == fullscreen) {
		return;
	}
	struct server *server = toplevel->server;
	if (fullscreen && !toplevel->maximized) {
		toplevel->saved = view_client_box(toplevel);
		wlr_log(WLR_DEBUG, "fullscreen: saved %d,%d %dx%d", toplevel->saved.x, toplevel->saved.y,
			toplevel->saved.width, toplevel->saved.height);
	}
	wlr_log(WLR_DEBUG, "set fullscreen %d (maximized %d, mapped %d)", fullscreen, toplevel->maximized,
		toplevel->mapped);
	toplevel->fullscreen = fullscreen;
	wlr_xdg_toplevel_set_fullscreen(toplevel->xdg_toplevel, fullscreen);
	if (!toplevel->mapped) {
		return;
	}
	if (toplevel == server->grabbed_toplevel) {
		input_reset_cursor_mode(server);
	}
	// Full screen covers the panels: it goes to the tree above the top layer.
	wlr_scene_node_reparent(&toplevel->scene_tree->node,
		fullscreen ? server->fullscreen_tree : server->windows_tree);
	wlr_scene_node_raise_to_top(&toplevel->scene_tree->node);
	if (fullscreen) {
		fit_to_area(toplevel);
	} else {
		leave_special_state(toplevel);
	}
	decor_update(toplevel);
	foreign_update(toplevel);
}

static struct toplevel *next_focusable(struct server *server, const struct toplevel *except)
{
	struct toplevel *toplevel;
	wl_list_for_each(toplevel, &server->toplevels, link) {
		if (toplevel != except && view_visible(toplevel)) {
			return toplevel;
		}
	}
	return nullptr;
}

// The window stopped being visible (minimized, or its workspace is not shown): it lets go of
// the grab, the click in progress and the keyboard, which pass to the next window.
static void hide_handoff(struct toplevel *toplevel)
{
	struct server *server = toplevel->server;
	if (toplevel == server->grabbed_toplevel) {
		input_reset_cursor_mode(server);
	}
	if (toplevel == server->press_toplevel) {
		server->press_toplevel = nullptr;
	}
	if (toplevel == server->click_toplevel) {
		server->click_toplevel = nullptr;
	}
	wlr_xdg_toplevel_set_activated(toplevel->xdg_toplevel, false);
	set_active(toplevel, false);
	struct wlr_surface *surface = toplevel->xdg_toplevel->base->surface;
	bool had_focus = server->focused == toplevel;
	if (had_focus) {
		server->focused = nullptr;
	}
	if (had_focus || server->seat->keyboard_state.focused_surface == surface) {
		struct toplevel *next = next_focusable(server, toplevel);
		if (next != nullptr) {
			view_focus(next);
		} else {
			wlr_seat_keyboard_notify_clear_focus(server->seat);
		}
	}
	wlr_seat_pointer_clear_focus(server->seat); // the cursor may be over what just went away
}

void view_set_minimized(struct toplevel *toplevel, bool minimized)
{
	if (!toplevel->mapped || toplevel->minimized == minimized) {
		return;
	}
	bool was_visible = view_visible(toplevel);
	toplevel->minimized = minimized;
	update_visibility(toplevel);
	foreign_update(toplevel);
	if (!minimized) {
		view_focus(toplevel);
	} else if (was_visible) {
		hide_handoff(toplevel);
	}
}

// The last window minimized on the workspace that is shown comes back.
void view_restore_minimized(struct server *server)
{
	struct toplevel *toplevel;
	wl_list_for_each(toplevel, &server->toplevels, link) {
		if (toplevel->minimized && toplevel->workspace == server->workspace) {
			view_set_minimized(toplevel, false);
			return;
		}
	}
}

// ---- workspaces ----

void view_switch_workspace(struct server *server, int workspace)
{
	if (workspace < 0 || workspace >= server->workspace_count || workspace == server->workspace) {
		return;
	}
	if (server->cursor_mode != CURSOR_PASSTHROUGH) {
		input_reset_cursor_mode(server);
	}
	server->press_toplevel = nullptr;
	server->click_toplevel = nullptr;
	server->workspace = workspace;
	struct toplevel *toplevel;
	wl_list_for_each(toplevel, &server->toplevels, link) {
		update_visibility(toplevel);
	}
	// Whatever had the keyboard is gone from the screen: the most recent window of this
	// workspace gets it, or nobody.
	struct toplevel *previous = server->focused;
	if (previous != nullptr && !view_visible(previous)) {
		wlr_xdg_toplevel_set_activated(previous->xdg_toplevel, false);
		set_active(previous, false);
		server->focused = nullptr;
	}
	struct toplevel *next = next_focusable(server, nullptr);
	if (next != nullptr) {
		view_focus(next);
	} else if (server->focused == nullptr) {
		wlr_seat_keyboard_notify_clear_focus(server->seat);
	}
	wlr_seat_pointer_clear_focus(server->seat);
	workspace_update(server);
	workspace_notice(server);
	wlr_log(WLR_INFO, "workspace %d", workspace + 1);
}

void view_move_to_workspace(struct toplevel *toplevel, int workspace)
{
	if (workspace < 0 || workspace >= toplevel->server->workspace_count || toplevel->workspace == workspace) {
		return;
	}
	bool was_visible = view_visible(toplevel);
	toplevel->workspace = workspace;
	update_visibility(toplevel);
	if (was_visible && !view_visible(toplevel)) {
		hide_handoff(toplevel);
	}
}

// The windows of a workspace that goes away move to the last one that stays.
void view_set_workspace_count(struct server *server, int count)
{
	server->workspace_count = count;
	struct toplevel *toplevel;
	wl_list_for_each(toplevel, &server->toplevels, link) {
		if (toplevel->workspace >= count) {
			toplevel->workspace = count - 1;
		}
	}
	if (server->workspace >= count) {
		view_switch_workspace(server, count - 1);
		return;
	}
	// The one shown may have received windows.
	wl_list_for_each(toplevel, &server->toplevels, link) {
		update_visibility(toplevel);
	}
	if (server->focused == nullptr) {
		struct toplevel *next = next_focusable(server, nullptr);
		if (next != nullptr) {
			view_focus(next);
		}
	}
}

// What the taskbar asks for: the window comes to the user wherever it is.
void view_activate(struct toplevel *toplevel)
{
	if (!toplevel->mapped) {
		return;
	}
	if (toplevel->minimized) {
		toplevel->minimized = false;
		foreign_update(toplevel);
	}
	view_switch_workspace(toplevel->server, toplevel->workspace);
	update_visibility(toplevel);
	view_focus(toplevel);
}

// Super+Tab: the window least recently used on this workspace comes to the front, so that
// pressing it again goes on to the next one and all of them are reached.
void view_cycle(struct server *server)
{
	struct toplevel *oldest = nullptr;
	struct toplevel *toplevel;
	wl_list_for_each(toplevel, &server->toplevels, link) {
		if (view_visible(toplevel)) {
			oldest = toplevel;
		}
	}
	if (oldest != nullptr && oldest != view_current(server)) {
		view_focus(oldest);
	}
}

void view_close(struct toplevel *toplevel)
{
	wlr_xdg_toplevel_send_close(toplevel->xdg_toplevel);
}

// The area for windows changed (a panel came, went or grew): maximized windows follow.
void view_refit(struct server *server)
{
	struct toplevel *toplevel;
	wl_list_for_each(toplevel, &server->toplevels, link) {
		if (toplevel->maximized || toplevel->fullscreen) {
			fit_to_area(toplevel);
		}
	}
}

// ---- clicks on the frame ----

static void toggle_maximized(struct toplevel *toplevel)
{
	if (toplevel->fullscreen) {
		return;
	}
	view_set_maximized(toplevel, !toplevel->maximized);
}

void view_decoration_press(struct toplevel *toplevel, struct decor_hit hit, uint32_t button,
	uint32_t time)
{
	struct server *server = toplevel->server;
	view_focus(toplevel);
	if (button != BTN_LEFT) {
		return;
	}
	switch (hit.part) {
	case DECOR_CLOSE:
	case DECOR_MAXIMIZE:
	case DECOR_MINIMIZE:
		server->press_toplevel = toplevel;
		server->press_part = hit.part;
		break;
	case DECOR_TITLE:
		if (server->click_toplevel == toplevel &&
		    time - server->click_time <= (uint32_t)server->decor.double_click_ms) {
			server->click_toplevel = nullptr;
			if (decor_can_maximize(toplevel)) {
				toggle_maximized(toplevel);
			}
		} else {
			server->click_toplevel = toplevel;
			server->click_time = time;
			view_begin_interactive(toplevel, CURSOR_MOVE, 0, true);
		}
		break;
	case DECOR_EDGE:
		view_begin_interactive(toplevel, CURSOR_RESIZE, hit.edges, true);
		break;
	default:
		break;
	}
}

// The click on a frame button counts only if the button is released over the same button.
void view_decoration_release(struct server *server)
{
	struct toplevel *toplevel = server->press_toplevel;
	if (toplevel == nullptr) {
		return;
	}
	enum decor_part part = server->press_part;
	server->press_toplevel = nullptr;
	struct decor_hit hit = decor_hit(toplevel, server->cursor->x, server->cursor->y);
	if (hit.part != part) {
		return;
	}
	switch (part) {
	case DECOR_CLOSE:
		view_close(toplevel);
		break;
	case DECOR_MAXIMIZE:
		toggle_maximized(toplevel);
		break;
	case DECOR_MINIMIZE:
		view_set_minimized(toplevel, true);
		break;
	default:
		break;
	}
}

// ---- placement ----

// A new window opens in what the panels leave free, as the configuration says: stepping
// down from the corner, or in the middle. A dialog opens in the middle of its parent. A
// window of fixed size with no parent (a message box, the logout dialog: on Wayland a
// client cannot place itself) opens in the middle of the free area too.
static void place(struct toplevel *toplevel)
{
	struct server *server = toplevel->server;
	struct toplevel *parent = toplevel->xdg_toplevel->parent != nullptr ?
		toplevel_of(toplevel->xdg_toplevel->parent) : nullptr;
	struct output *output = parent != nullptr && parent->mapped ? output_of(parent) : output_at_cursor(server);
	if (output == nullptr) {
		return;
	}
	struct wlr_box area = output->usable;
	struct decor_insets in = decor_insets(toplevel);
	const struct wlr_box *geo = &toplevel->xdg_toplevel->base->geometry;
	int width = geo->width;
	int height = geo->height;
	int room_w = area.width - in.left - in.right;
	int room_h = area.height - in.top - in.bottom;
	if (room_w > 0 && room_h > 0 && (width > room_w || height > room_h)) {
		width = width > room_w ? room_w : width;
		height = height > room_h ? room_h : height;
		ask_size(toplevel, width, height);
	}

	int x;
	int y;
	if (parent != nullptr && parent->mapped) {
		struct wlr_box pbox = view_client_box(parent);
		x = pbox.x + (pbox.width - width) / 2;
		y = pbox.y + (pbox.height - height) / 2;
	} else if (server->decor.placement == PLACE_CENTER || !decor_can_resize(toplevel)) {
		x = area.x + (area.width - width) / 2;
		y = area.y + (area.height - height) / 2;
	} else {
		int step = server->decor.title_height;
		x = area.x + in.left + server->cascade_step * step;
		y = area.y + in.top + server->cascade_step * step;
		if (x + width + in.right > area.x + area.width || y + height + in.bottom > area.y + area.height) {
			server->cascade_step = 0;
			x = area.x + in.left;
			y = area.y + in.top;
		}
		server->cascade_step++;
	}
	// Whole frame inside the area when it fits.
	int max_x = area.x + area.width - in.right - width;
	int max_y = area.y + area.height - in.bottom - height;
	x = x > max_x ? max_x : x;
	y = y > max_y ? max_y : y;
	x = x < area.x + in.left ? area.x + in.left : x;
	y = y < area.y + in.top ? area.y + in.top : y;
	wlr_scene_node_set_position(&toplevel->scene_tree->node, x, y);
	wlr_log(WLR_DEBUG, "toplevel placed at %d,%d on %s", x, y, output->wlr_output->name);
}

// ---- toplevel events ----

static void toplevel_map(struct wl_listener *listener, void *)
{
	struct toplevel *toplevel = wl_container_of(listener, toplevel, map);
	struct server *server = toplevel->server;
	toplevel->mapped = true;
	// A new window opens on the workspace that is shown; a dialog goes with its parent.
	struct toplevel *parent = toplevel->xdg_toplevel->parent != nullptr ?
		toplevel_of(toplevel->xdg_toplevel->parent) : nullptr;
	toplevel->workspace = parent != nullptr && parent->mapped ? parent->workspace : server->workspace;
	update_visibility(toplevel);
	place(toplevel);
	toplevel->saved = view_client_box(toplevel);
	wl_list_insert(&server->toplevels, &toplevel->link);
	decor_update(toplevel);
	// What the client asked for before it was shown.
	if (toplevel->xdg_toplevel->requested.fullscreen) {
		view_set_fullscreen(toplevel, true);
	}
	if (toplevel->xdg_toplevel->requested.maximized) {
		view_set_maximized(toplevel, true);
	}
	view_focus(toplevel);
	foreign_sync(toplevel);
	wlr_log(WLR_INFO, "toplevel mapped");
}

static void toplevel_unmap(struct wl_listener *listener, void *)
{
	struct toplevel *toplevel = wl_container_of(listener, toplevel, unmap);
	struct server *server = toplevel->server;

	if (toplevel == server->grabbed_toplevel) {
		input_reset_cursor_mode(server);
	}
	if (toplevel == server->press_toplevel) {
		server->press_toplevel = nullptr;
	}
	if (toplevel == server->click_toplevel) {
		server->click_toplevel = nullptr;
	}
	foreign_remove(toplevel);
	toplevel->mapped = false;
	toplevel->minimized = false;
	idle_update_inhibit(server);
	wlr_scene_node_set_enabled(&toplevel->scene_tree->node, true);
	toplevel->active = false;
	wl_list_remove(&toplevel->link);
	decor_destroy(toplevel);
	if (toplevel->fullscreen) {
		wlr_scene_node_reparent(&toplevel->scene_tree->node, server->windows_tree);
	}

	// An unmapped window must not keep the keyboard: pass it to the next one.
	struct wlr_surface *surface = toplevel->xdg_toplevel->base->surface;
	bool had_focus = server->focused == toplevel;
	if (had_focus) {
		server->focused = nullptr;
	}
	if (had_focus || server->seat->keyboard_state.focused_surface == surface) {
		struct toplevel *next = next_focusable(server, toplevel);
		if (next == nullptr) {
			wlr_seat_keyboard_notify_clear_focus(server->seat);
		} else {
			view_focus(next);
		}
	}
	wlr_log(WLR_INFO, "toplevel unmapped");
}

static void decoration_set_server_side(struct toplevel *toplevel)
{
	if (toplevel->decoration != nullptr && toplevel->xdg_toplevel->base->initialized) {
		wlr_xdg_toplevel_decoration_v1_set_mode(toplevel->decoration,
			WLR_XDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE);
	}
}

static void toplevel_commit(struct wl_listener *listener, void *)
{
	struct toplevel *toplevel = wl_container_of(listener, toplevel, commit);
	if (toplevel->xdg_toplevel->base->initial_commit) {
		// Answer the first commit so the client can map: let it choose its size.
		wlr_xdg_toplevel_set_size(toplevel->xdg_toplevel, 0, 0);
		decoration_set_server_side(toplevel);
		return;
	}
	if (toplevel->mapped) {
		decor_update(toplevel); // size, title or limits may have changed
	}
}

static void toplevel_set_title(struct wl_listener *listener, void *)
{
	struct toplevel *toplevel = wl_container_of(listener, toplevel, set_title);
	if (toplevel->mapped) {
		decor_update(toplevel);
		foreign_update(toplevel);
	}
}

static void toplevel_set_app_id(struct wl_listener *listener, void *)
{
	struct toplevel *toplevel = wl_container_of(listener, toplevel, set_app_id);
	foreign_update(toplevel);
}

static void toplevel_destroy(struct wl_listener *listener, void *)
{
	struct toplevel *toplevel = wl_container_of(listener, toplevel, destroy);
	struct server *server = toplevel->server;
	if (toplevel == server->grabbed_toplevel) {
		input_reset_cursor_mode(server);
	}
	if (toplevel == server->press_toplevel) {
		server->press_toplevel = nullptr;
	}
	if (toplevel == server->click_toplevel) {
		server->click_toplevel = nullptr;
	}
	if (toplevel == server->focused) {
		server->focused = nullptr;
	}
	if (toplevel->decoration != nullptr) {
		wl_list_remove(&toplevel->decoration_request_mode.link);
		wl_list_remove(&toplevel->decoration_destroy.link);
		toplevel->decoration = nullptr;
	}
	decor_destroy(toplevel);
	wl_list_remove(&toplevel->map.link);
	wl_list_remove(&toplevel->unmap.link);
	wl_list_remove(&toplevel->commit.link);
	wl_list_remove(&toplevel->destroy.link);
	wl_list_remove(&toplevel->request_move.link);
	wl_list_remove(&toplevel->request_resize.link);
	wl_list_remove(&toplevel->request_maximize.link);
	wl_list_remove(&toplevel->request_fullscreen.link);
	wl_list_remove(&toplevel->request_minimize.link);
	wl_list_remove(&toplevel->set_title.link);
	wl_list_remove(&toplevel->set_app_id.link);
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

// xdg-shell wants a configure as the answer to each of these, even when nothing changes.
static void answer_with_configure(struct toplevel *toplevel)
{
	if (toplevel->xdg_toplevel->base->initialized) {
		wlr_xdg_surface_schedule_configure(toplevel->xdg_toplevel->base);
	}
}

static void toplevel_request_maximize(struct wl_listener *listener, void *)
{
	struct toplevel *toplevel = wl_container_of(listener, toplevel, request_maximize);
	if (toplevel->mapped) {
		view_set_maximized(toplevel, toplevel->xdg_toplevel->requested.maximized);
	}
	answer_with_configure(toplevel);
}

static void toplevel_request_fullscreen(struct wl_listener *listener, void *)
{
	struct toplevel *toplevel = wl_container_of(listener, toplevel, request_fullscreen);
	if (toplevel->mapped) {
		view_set_fullscreen(toplevel, toplevel->xdg_toplevel->requested.fullscreen);
	}
	answer_with_configure(toplevel);
}

static void toplevel_request_minimize(struct wl_listener *listener, void *)
{
	struct toplevel *toplevel = wl_container_of(listener, toplevel, request_minimize);
	if (toplevel->mapped && toplevel->xdg_toplevel->requested.minimized) {
		view_set_minimized(toplevel, true);
	}
	answer_with_configure(toplevel);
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
	toplevel->request_minimize.notify = toplevel_request_minimize;
	wl_signal_add(&xdg_toplevel->events.request_minimize, &toplevel->request_minimize);
	toplevel->set_title.notify = toplevel_set_title;
	wl_signal_add(&xdg_toplevel->events.set_title, &toplevel->set_title);
	toplevel->set_app_id.notify = toplevel_set_app_id;
	wl_signal_add(&xdg_toplevel->events.set_app_id, &toplevel->set_app_id);
}

// ---- xdg-decoration: the frame is always ours ----

static void decoration_request_mode(struct wl_listener *listener, void *)
{
	struct toplevel *toplevel = wl_container_of(listener, toplevel, decoration_request_mode);
	decoration_set_server_side(toplevel); // whatever the client asks for
}

static void decoration_destroy(struct wl_listener *listener, void *)
{
	struct toplevel *toplevel = wl_container_of(listener, toplevel, decoration_destroy);
	wl_list_remove(&toplevel->decoration_request_mode.link);
	wl_list_remove(&toplevel->decoration_destroy.link);
	toplevel->decoration = nullptr;
	if (toplevel->mapped) {
		decor_update(toplevel); // the frame goes away: the client draws its own
	}
}

static void server_new_xdg_decoration(struct wl_listener *, void *data)
{
	struct wlr_xdg_toplevel_decoration_v1 *decoration = data;
	struct toplevel *toplevel = toplevel_of(decoration->toplevel);
	if (toplevel == nullptr || toplevel->decoration != nullptr) {
		return;
	}
	toplevel->decoration = decoration;
	toplevel->decoration_request_mode.notify = decoration_request_mode;
	wl_signal_add(&decoration->events.request_mode, &toplevel->decoration_request_mode);
	toplevel->decoration_destroy.notify = decoration_destroy;
	wl_signal_add(&decoration->events.destroy, &toplevel->decoration_destroy);
	decoration_set_server_side(toplevel);
	if (toplevel->mapped) {
		decor_update(toplevel);
	}
}

// Keeps a popup of a window, or a popup of a popup (a submenu), on the screen: its client does
// not know where on the screen it is. The area is the one of the surface the chain starts from:
// what the panels leave free, or the whole output for a full screen window.
static void popup_unconstrain(struct server *server, struct wlr_xdg_popup *xdg_popup)
{
	struct wlr_xdg_popup *first = xdg_popup;
	struct wlr_xdg_surface *parent;
	while ((parent = wlr_xdg_surface_try_from_wlr_surface(first->parent)) != nullptr &&
			parent->role == WLR_XDG_SURFACE_ROLE_POPUP && parent->popup != nullptr) {
		first = parent->popup;
	}
	struct wlr_box box;
	if (parent != nullptr && parent->role == WLR_XDG_SURFACE_ROLE_TOPLEVEL && parent->toplevel != nullptr) {
		struct toplevel *toplevel = toplevel_of(parent->toplevel);
		struct output *output = toplevel != nullptr ? output_of(toplevel) : nullptr;
		if (output == nullptr) {
			return;
		}
		box = output->usable;
		if (toplevel->fullscreen || box.width <= 0 || box.height <= 0) {
			wlr_output_layout_get_box(server->output_layout, output->wlr_output, &box);
		}
		struct wlr_box window = view_client_box(toplevel);
		box.x -= window.x;
		box.y -= window.y;
	} else {
		struct wlr_layer_surface_v1 *layer = wlr_layer_surface_v1_try_from_wlr_surface(first->parent);
		if (layer == nullptr || !layer_popup_area(layer, &box)) {
			return;
		}
	}
	wlr_xdg_popup_unconstrain_from_box(xdg_popup, &box);
}

static void popup_commit(struct wl_listener *listener, void *)
{
	struct popup *popup = wl_container_of(listener, popup, commit);
	if (popup->xdg_popup->base->initial_commit) {
		popup_unconstrain(popup->server, popup->xdg_popup);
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

static void server_new_xdg_popup(struct wl_listener *listener, void *data)
{
	struct server *server = wl_container_of(listener, server, new_xdg_popup);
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
	popup->server = server;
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
	server->xdg_decoration_manager = wlr_xdg_decoration_manager_v1_create(server->display);
	if (server->xdg_decoration_manager == nullptr) {
		wlr_log(WLR_ERROR, "cannot create xdg-decoration");
		return false;
	}
	if (!decor_init(server)) {
		return false;
	}
	server->new_xdg_toplevel.notify = server_new_xdg_toplevel;
	wl_signal_add(&server->xdg_shell->events.new_toplevel, &server->new_xdg_toplevel);
	server->new_xdg_popup.notify = server_new_xdg_popup;
	wl_signal_add(&server->xdg_shell->events.new_popup, &server->new_xdg_popup);
	server->new_xdg_decoration.notify = server_new_xdg_decoration;
	wl_signal_add(&server->xdg_decoration_manager->events.new_toplevel_decoration,
		&server->new_xdg_decoration);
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
	wl_list_remove(&server->new_xdg_decoration.link);
	decor_finish(server);
	server->view_ready = false;
}

// Windows whose output went away (or that were never inside one) come back to the first
// output, so that no window is lost off screen after an unplug.
void view_rescue_offscreen(struct server *server)
{
	struct toplevel *toplevel;
	wl_list_for_each(toplevel, &server->toplevels, link) {
		struct wlr_box box = view_client_box(toplevel);
		double cx = box.x + box.width / 2.0;
		double cy = box.y + box.height / 2.0;
		if (wlr_output_layout_output_at(server->output_layout, cx, cy) != nullptr) {
			continue;
		}
		if (wl_list_empty(&server->outputs)) {
			return; // no output at all: keep them where they are until one comes back
		}
		struct output *first = wl_container_of(server->outputs.next, first, link);
		struct decor_insets in = decor_insets(toplevel);
		wlr_scene_node_set_position(&toplevel->scene_tree->node, first->usable.x + in.left,
			first->usable.y + in.top);
		wlr_log(WLR_INFO, "window moved to %s: its output went away", first->wlr_output->name);
	}
	view_refit(server);
}
