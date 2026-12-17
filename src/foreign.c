// SPDX-License-Identifier: GPL-2.0-or-later
// wlr-foreign-toplevel-management: the list of windows for the taskbar, and what it may ask
// (activate, minimize, maximize, full screen, close). Every window is listed, on whatever
// workspace it is; asking to activate one brings its workspace with it.

#include <stdlib.h>

#include <wlr/types/wlr_xdg_shell.h>
#include <wlr/util/log.h>

#include "server.h"

static void request_activate(struct wl_listener *listener, void *)
{
	struct toplevel *toplevel = wl_container_of(listener, toplevel, foreign_request_activate);
	view_activate(toplevel);
}

static void request_minimize(struct wl_listener *listener, void *data)
{
	struct toplevel *toplevel = wl_container_of(listener, toplevel, foreign_request_minimize);
	const struct wlr_foreign_toplevel_handle_v1_minimized_event *event = data;
	view_set_minimized(toplevel, event->minimized);
}

static void request_maximize(struct wl_listener *listener, void *data)
{
	struct toplevel *toplevel = wl_container_of(listener, toplevel, foreign_request_maximize);
	const struct wlr_foreign_toplevel_handle_v1_maximized_event *event = data;
	if (!toplevel->fullscreen) {
		view_set_maximized(toplevel, event->maximized);
	}
}

static void request_fullscreen(struct wl_listener *listener, void *data)
{
	struct toplevel *toplevel = wl_container_of(listener, toplevel, foreign_request_fullscreen);
	const struct wlr_foreign_toplevel_handle_v1_fullscreen_event *event = data;
	view_set_fullscreen(toplevel, event->fullscreen);
}

static void request_close(struct wl_listener *listener, void *)
{
	struct toplevel *toplevel = wl_container_of(listener, toplevel, foreign_request_close);
	view_close(toplevel);
}

void foreign_update(struct toplevel *toplevel)
{
	struct wlr_foreign_toplevel_handle_v1 *handle = toplevel->foreign;
	if (handle == nullptr) {
		return;
	}
	const char *title = toplevel->xdg_toplevel->title;
	const char *app_id = toplevel->xdg_toplevel->app_id;
	wlr_foreign_toplevel_handle_v1_set_title(handle, title != nullptr ? title : "");
	wlr_foreign_toplevel_handle_v1_set_app_id(handle, app_id != nullptr ? app_id : "");
	wlr_foreign_toplevel_handle_v1_set_maximized(handle, toplevel->maximized);
	wlr_foreign_toplevel_handle_v1_set_minimized(handle, toplevel->minimized);
	wlr_foreign_toplevel_handle_v1_set_fullscreen(handle, toplevel->fullscreen);
	wlr_foreign_toplevel_handle_v1_set_activated(handle, toplevel->active);
}

static void foreign_add(struct toplevel *toplevel)
{
	struct server *server = toplevel->server;
	if (server->foreign_manager == nullptr || toplevel->foreign != nullptr) {
		return;
	}
	toplevel->foreign = wlr_foreign_toplevel_handle_v1_create(server->foreign_manager);
	if (toplevel->foreign == nullptr) {
		wlr_log(WLR_ERROR, "cannot create a foreign-toplevel handle");
		return;
	}
	toplevel->foreign_request_maximize.notify = request_maximize;
	wl_signal_add(&toplevel->foreign->events.request_maximize, &toplevel->foreign_request_maximize);
	toplevel->foreign_request_minimize.notify = request_minimize;
	wl_signal_add(&toplevel->foreign->events.request_minimize, &toplevel->foreign_request_minimize);
	toplevel->foreign_request_activate.notify = request_activate;
	wl_signal_add(&toplevel->foreign->events.request_activate, &toplevel->foreign_request_activate);
	toplevel->foreign_request_fullscreen.notify = request_fullscreen;
	wl_signal_add(&toplevel->foreign->events.request_fullscreen, &toplevel->foreign_request_fullscreen);
	toplevel->foreign_request_close.notify = request_close;
	wl_signal_add(&toplevel->foreign->events.request_close, &toplevel->foreign_request_close);
	foreign_update(toplevel);
}

void foreign_remove(struct toplevel *toplevel)
{
	if (toplevel->foreign == nullptr) {
		return;
	}
	wl_list_remove(&toplevel->foreign_request_maximize.link);
	wl_list_remove(&toplevel->foreign_request_minimize.link);
	wl_list_remove(&toplevel->foreign_request_activate.link);
	wl_list_remove(&toplevel->foreign_request_fullscreen.link);
	wl_list_remove(&toplevel->foreign_request_close.link);
	wlr_foreign_toplevel_handle_v1_destroy(toplevel->foreign);
	toplevel->foreign = nullptr;
}

// The taskbar lists the windows of the workspace that is shown (and only those, unless
// `window.taskbar_all_workspaces` is on): a window that is not shown loses its handle and
// gets a new one when it comes back.
void foreign_sync(struct toplevel *toplevel)
{
	struct server *server = toplevel->server;
	bool wanted = toplevel->mapped &&
		(server->taskbar_all_workspaces || toplevel->workspace == server->workspace);
	if (wanted) {
		foreign_add(toplevel);
	} else {
		foreign_remove(toplevel);
	}
}

void foreign_reload(struct server *server)
{
	struct toplevel *toplevel;
	wl_list_for_each(toplevel, &server->toplevels, link) {
		foreign_sync(toplevel);
	}
}

bool foreign_init(struct server *server)
{
	server->foreign_manager = wlr_foreign_toplevel_manager_v1_create(server->display);
	if (server->foreign_manager == nullptr) {
		wlr_log(WLR_ERROR, "cannot create wlr-foreign-toplevel-management");
		return false;
	}
	return true;
}

void foreign_finish(struct server *)
{
	// The manager goes with the display; the windows removed their own handles.
}
