// SPDX-License-Identifier: GPL-2.0-or-later
// Small protocols of the daily session (8.1.6): primary selection (middle-click paste),
// viewporter, cursor-shape, xdg-activation and data-control. The clipboard itself (data-device)
// is created in main.c and its requests are answered in input.c.

#include <wlr/types/wlr_cursor_shape_v1.h>
#include <wlr/types/wlr_data_control_v1.h>
#include <wlr/types/wlr_ext_data_control_v1.h>
#include <wlr/types/wlr_primary_selection.h>
#include <wlr/types/wlr_primary_selection_v1.h>
#include <wlr/types/wlr_viewporter.h>
#include <wlr/types/wlr_xdg_activation_v1.h>
#include <wlr/types/wlr_xdg_dialog_v1.h>
#include <wlr/util/log.h>

#include "server.h"

// Primary selection: whoever selects text offers it; the compositor only hands it to the seat.
static void request_set_primary_selection(struct wl_listener *listener, void *data)
{
	struct server *server = wl_container_of(listener, server, request_set_primary_selection);
	const struct wlr_seat_request_set_primary_selection_event *event = data;
	wlr_seat_set_primary_selection(server->seat, event->source, event->serial);
}

// Cursor shape: only the client that has the pointer may set it, and not while the
// compositor moves or resizes a window.
static void cursor_shape_request(struct wl_listener *listener, void *data)
{
	struct server *server = wl_container_of(listener, server, cursor_shape_request);
	const struct wlr_cursor_shape_manager_v1_request_set_shape_event *event = data;
	if (event->device_type != WLR_CURSOR_SHAPE_MANAGER_V1_DEVICE_TYPE_POINTER ||
	    server->cursor_mode != CURSOR_PASSTHROUGH ||
	    server->seat->pointer_state.focused_client != event->seat_client) {
		return;
	}
	const char *name = wlr_cursor_shape_v1_name(event->shape);
	if (name != nullptr) {
		wlr_cursor_set_xcursor(server->cursor, server->cursor_mgr, name);
	}
}

// xdg-activation: a window asks to be brought to the user. Focus stealing is refused: the
// token must come from a client that had a real input event (serial checked) on this seat.
// Tokens with no seat or surface (a launcher) are ignored until something creates them.
static void activation_request(struct wl_listener *listener, void *data)
{
	struct server *server = wl_container_of(listener, server, activation_request);
	const struct wlr_xdg_activation_v1_request_activate_event *event = data;
	const struct wlr_xdg_activation_token_v1 *token = event->token;
	if (token->seat == nullptr || token->surface == nullptr || token->seat != server->seat) {
		wlr_log(WLR_DEBUG, "activation refused: the token has no input event behind it");
		return;
	}
	struct wlr_seat_client *client = wlr_seat_client_for_wl_client(server->seat,
		wl_resource_get_client(token->surface->resource));
	if (client == nullptr || !wlr_seat_client_validate_event_serial(client, token->serial)) {
		wlr_log(WLR_DEBUG, "activation refused: stale serial");
		return;
	}
	struct wlr_xdg_toplevel *xdg_toplevel = wlr_xdg_toplevel_try_from_wlr_surface(event->surface);
	if (xdg_toplevel == nullptr || xdg_toplevel->base->data == nullptr) {
		return;
	}
	struct wlr_scene_tree *tree = xdg_toplevel->base->data;
	struct toplevel *toplevel = tree->node.data;
	if (toplevel != nullptr && toplevel->kind == NODE_TOPLEVEL) {
		view_activate(toplevel);
	}
}

bool protocols_init(struct server *server)
{
	struct wlr_cursor_shape_manager_v1 *shapes = wlr_cursor_shape_manager_v1_create(server->display, 2);
	// a dialog says that it is modal; view_focus() reads it
	if (wlr_xdg_wm_dialog_v1_create(server->display, 1) == nullptr) {
		wlr_log(WLR_ERROR, "cannot create the xdg-dialog global");
	}
	struct wlr_xdg_activation_v1 *activation = wlr_xdg_activation_v1_create(server->display);
	if (wlr_primary_selection_v1_device_manager_create(server->display) == nullptr ||
	    wlr_viewporter_create(server->display) == nullptr || shapes == nullptr ||
	    activation == nullptr) {
		wlr_log(WLR_ERROR, "cannot create the 8.1.6 protocols");
		return false;
	}
	// data-control: a program with no window reads and sets the clipboard (the history of
	// the clipboard applet, wl-copy and wl-paste). Offered to every client, like screen capture.
	// Both versions: wl-clipboard before 2.3 only knows the wlr one.
	if (wlr_data_control_manager_v1_create(server->display) == nullptr ||
	    wlr_ext_data_control_manager_v1_create(server->display, 1) == nullptr) {
		wlr_log(WLR_ERROR, "cannot create data-control");
		return false;
	}
	server->request_set_primary_selection.notify = request_set_primary_selection;
	wl_signal_add(&server->seat->events.request_set_primary_selection,
		&server->request_set_primary_selection);
	server->cursor_shape_request.notify = cursor_shape_request;
	wl_signal_add(&shapes->events.request_set_shape, &server->cursor_shape_request);
	server->activation_request.notify = activation_request;
	wl_signal_add(&activation->events.request_activate, &server->activation_request);
	server->protocols_ready = true;
	return true;
}

void protocols_finish(struct server *server)
{
	if (!server->protocols_ready) {
		return;
	}
	wl_list_remove(&server->request_set_primary_selection.link);
	wl_list_remove(&server->cursor_shape_request.link);
	wl_list_remove(&server->activation_request.link);
	server->protocols_ready = false;
}
