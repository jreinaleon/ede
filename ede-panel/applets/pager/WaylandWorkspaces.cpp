/*
 * Workspaces from the Wayland compositor (ext-workspace-v1)
 * Copyright (C) 2026 EDE Authors
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 */

/*
 * A Wayland connection of its own (works with both FLTK backends), read inside the
 * FLTK loop with Fl::add_fd(), like the taskbar's window list.
 */

#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include "WaylandWorkspaces.h"

#ifdef EDE_HAVE_EXT_WORKSPACE

#include <string.h>
#include <list>

#include <FL/Fl.H>
#include <wayland-client.h>
#include "ext-workspace-v1-client-protocol.h"

#include <edelib/Debug.h>

struct Workspace {
	ext_workspace_handle_v1 *handle;
	std::string name;
	uint32_t    state;
};

static struct {
	wl_display  *display;
	wl_registry *registry;
	ext_workspace_manager_v1 *manager;
	std::list<Workspace*> workspaces;
	std::list<ext_workspace_group_handle_v1*> groups;
	void (*changed)(void*);
	void *data;
} ws;

static void flush(void) {
	if(ws.display) wl_display_flush(ws.display);
}

/* ---------------------------------------------------------------- workspace handle */

static void ws_id(void *, ext_workspace_handle_v1 *, const char *) { }

static void ws_name(void *data, ext_workspace_handle_v1 *, const char *name) {
	((Workspace*)data)->name = name ? name : "";
}

static void ws_coordinates(void *, ext_workspace_handle_v1 *, wl_array *) { }

static void ws_state(void *data, ext_workspace_handle_v1 *, uint32_t state) {
	((Workspace*)data)->state = state;
}

static void ws_capabilities(void *, ext_workspace_handle_v1 *, uint32_t) { }

static void ws_removed(void *data, ext_workspace_handle_v1 *h) {
	Workspace *w = (Workspace*)data;
	ws.workspaces.remove(w);
	ext_workspace_handle_v1_destroy(h);
	delete w;
}

static const ext_workspace_handle_v1_listener workspace_listener = {
	ws_id,
	ws_name,
	ws_coordinates,
	ws_state,
	ws_capabilities,
	ws_removed,
};

/* ---------------------------------------------------------------- workspace group (one per output set) */

static void group_capabilities(void *, ext_workspace_group_handle_v1 *, uint32_t) { }
static void group_output_enter(void *, ext_workspace_group_handle_v1 *, wl_output *) { }
static void group_output_leave(void *, ext_workspace_group_handle_v1 *, wl_output *) { }
static void group_workspace_enter(void *, ext_workspace_group_handle_v1 *, ext_workspace_handle_v1 *) { }
static void group_workspace_leave(void *, ext_workspace_group_handle_v1 *, ext_workspace_handle_v1 *) { }

static void group_removed(void *, ext_workspace_group_handle_v1 *g) {
	ws.groups.remove(g);
	ext_workspace_group_handle_v1_destroy(g);
}

static const ext_workspace_group_handle_v1_listener group_listener = {
	group_capabilities,
	group_output_enter,
	group_output_leave,
	group_workspace_enter,
	group_workspace_leave,
	group_removed,
};

/* ---------------------------------------------------------------- manager */

static void manager_workspace_group(void *, ext_workspace_manager_v1 *, ext_workspace_group_handle_v1 *g) {
	ext_workspace_group_handle_v1_add_listener(g, &group_listener, NULL);
	ws.groups.push_back(g);
}

static void manager_workspace(void *, ext_workspace_manager_v1 *, ext_workspace_handle_v1 *h) {
	Workspace *w = new Workspace;
	w->handle = h;
	w->state = 0;
	ext_workspace_handle_v1_add_listener(h, &workspace_listener, w);
	ws.workspaces.push_back(w);
}

/* a batch of changes is complete */
static void manager_done(void *, ext_workspace_manager_v1 *) {
	if(ws.changed) ws.changed(ws.data);
}

static void manager_finished(void *, ext_workspace_manager_v1 *m) {
	ext_workspace_manager_v1_destroy(m);
	ws.manager = NULL;
}

static const ext_workspace_manager_v1_listener manager_listener = {
	manager_workspace_group,
	manager_workspace,
	manager_done,
	manager_finished,
};

/* ---------------------------------------------------------------- registry */

static void registry_global(void *, wl_registry *r, uint32_t name, const char *iface, uint32_t) {
	if(strcmp(iface, ext_workspace_manager_v1_interface.name) == 0 && !ws.manager)
		ws.manager = (ext_workspace_manager_v1*)wl_registry_bind(r, name, &ext_workspace_manager_v1_interface, 1);
}

static void registry_global_remove(void *, wl_registry *, uint32_t) { }

static const wl_registry_listener registry_listener = {
	registry_global,
	registry_global_remove,
};

static void display_cb(int, void *) {
	if(wl_display_dispatch(ws.display) < 0) {
		E_WARNING(E_STRLOC ": lost the Wayland connection, workspaces no longer follow the compositor\n");
		wl_workspaces_stop();
		return;
	}
	flush();
}

bool wl_workspaces_start(void (*changed)(void*), void *data) {
	if(ws.display) return ws.manager != NULL;

	ws.display = wl_display_connect(NULL);
	if(!ws.display) return false;

	ws.registry = wl_display_get_registry(ws.display);
	wl_registry_add_listener(ws.registry, &registry_listener, NULL);
	wl_display_roundtrip(ws.display);

	if(!ws.manager) {
		E_DEBUG(E_STRLOC ": the compositor has no ext-workspace-v1\n");
		wl_workspaces_stop();
		return false;
	}

	ws.changed = changed;
	ws.data = data;
	ext_workspace_manager_v1_add_listener(ws.manager, &manager_listener, NULL);

	/* get the current workspaces (their events arrive before the first 'done') */
	wl_display_roundtrip(ws.display);
	wl_display_roundtrip(ws.display);

	Fl::add_fd(wl_display_get_fd(ws.display), FL_READ, display_cb, NULL);
	flush();
	return true;
}

void wl_workspaces_stop(void) {
	if(!ws.display) return;

	Fl::remove_fd(wl_display_get_fd(ws.display));

	for(Workspace *w : ws.workspaces) {
		ext_workspace_handle_v1_destroy(w->handle);
		delete w;
	}
	ws.workspaces.clear();

	for(ext_workspace_group_handle_v1 *g : ws.groups)
		ext_workspace_group_handle_v1_destroy(g);
	ws.groups.clear();

	if(ws.manager) {
		/* we disconnect right away, so 'finished' will not arrive: free the proxy here */
		ext_workspace_manager_v1_stop(ws.manager);
		ext_workspace_manager_v1_destroy(ws.manager);
	}
	if(ws.registry) wl_registry_destroy(ws.registry);
	flush();
	wl_display_disconnect(ws.display);

	ws.manager = NULL;
	ws.registry = NULL;
	ws.display = NULL;
	ws.changed = NULL;
	ws.data = NULL;
}

std::vector<WlWorkspace> wl_workspaces_list(void) {
	std::vector<WlWorkspace> ret;
	for(Workspace *w : ws.workspaces) {
		if(w->state & EXT_WORKSPACE_HANDLE_V1_STATE_HIDDEN) continue;
		ret.push_back({ w->name, (w->state & EXT_WORKSPACE_HANDLE_V1_STATE_ACTIVE) != 0 });
	}
	return ret;
}

void wl_workspaces_activate(int n) {
	if(!ws.manager) return;

	int i = 0;
	for(Workspace *w : ws.workspaces) {
		if(w->state & EXT_WORKSPACE_HANDLE_V1_STATE_HIDDEN) continue;
		if(i++ == n) {
			ext_workspace_handle_v1_activate(w->handle);
			ext_workspace_manager_v1_commit(ws.manager);
			flush();
			return;
		}
	}
}

#else /* EDE_HAVE_EXT_WORKSPACE */

bool wl_workspaces_start(void (*)(void*), void *) { return false; }
void wl_workspaces_stop(void) { }
std::vector<WlWorkspace> wl_workspaces_list(void) { return std::vector<WlWorkspace>(); }
void wl_workspaces_activate(int) { }

#endif
