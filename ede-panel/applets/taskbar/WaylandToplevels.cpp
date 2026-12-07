/*
 * Taskbar windows from the Wayland compositor (wlr-foreign-toplevel-management)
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
 * The panel itself runs under XWayland (FLTK X11 backend), but it can still open its own
 * Wayland connection next to the X one: this file does that only to follow the compositor's
 * window list. Events are read from the Wayland socket inside the FLTK loop (Fl::add_fd).
 */

#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include "WaylandToplevels.h"

#ifdef EDE_HAVE_FOREIGN_TOPLEVEL

#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <string>
#include <list>

#include <FL/Fl.H>
#include <wayland-client.h>
#include "wlr-foreign-toplevel-management-unstable-v1-client-protocol.h"

#include <edelib/Debug.h>

/* TaskButton.h brings the X11 types Taskbar.h needs */
#include "TaskButton.h"
#include "Taskbar.h"

struct Toplevel {
	zwlr_foreign_toplevel_handle_v1 *handle;
	TaskButton  *button;
	std::string  title, app_id;
	bool         activated, minimized, maximized;
};

static struct {
	Taskbar     *taskbar;
	wl_display  *display;
	wl_registry *registry;
	wl_seat     *seat;
	zwlr_foreign_toplevel_manager_v1 *manager;
	std::list<Toplevel*> toplevels;
} wl;

static void flush(void) {
	if(wl.display) wl_display_flush(wl.display);
}

/* EDE's own windows are not tasks (labwc also hides them with skipTaskbar in rc.xml) */
static bool is_ede_window(const std::string &app_id) {
	/* under XWayland the app_id is the capitalized WM_CLASS ("Ede-panel") */
	std::string id(app_id);
	for(size_t i = 0; i < id.size(); i++)
		id[i] = (char)tolower((unsigned char)id[i]);

	return id == "ede-panel" || id == "ede-desktop" || id == "ede-notify-daemon";
}

static Toplevel *find(zwlr_foreign_toplevel_handle_v1 *h) {
	for(std::list<Toplevel*>::iterator it = wl.toplevels.begin(); it != wl.toplevels.end(); ++it)
		if((*it)->handle == h) return *it;
	return NULL;
}

/* ---------------------------------------------------------------- toplevel handle events */

static void handle_title(void *data, zwlr_foreign_toplevel_handle_v1 *, const char *title) {
	((Toplevel*)data)->title = title ? title : "";
}

static void handle_app_id(void *data, zwlr_foreign_toplevel_handle_v1 *, const char *app_id) {
	((Toplevel*)data)->app_id = app_id ? app_id : "";
}

static void handle_output_enter(void *, zwlr_foreign_toplevel_handle_v1 *, wl_output *) { }
static void handle_output_leave(void *, zwlr_foreign_toplevel_handle_v1 *, wl_output *) { }

static void handle_state(void *data, zwlr_foreign_toplevel_handle_v1 *, wl_array *state) {
	Toplevel *t = (Toplevel*)data;
	t->activated = t->minimized = t->maximized = false;

	/* wl_array_for_each() does not compile as C++ (void* conversion) */
	uint32_t *s = (uint32_t*)state->data;
	uint32_t *end = (uint32_t*)((char*)state->data + state->size);
	for(; s < end; s++) {
		switch(*s) {
			case ZWLR_FOREIGN_TOPLEVEL_HANDLE_V1_STATE_ACTIVATED: t->activated = true; break;
			case ZWLR_FOREIGN_TOPLEVEL_HANDLE_V1_STATE_MINIMIZED: t->minimized = true; break;
			case ZWLR_FOREIGN_TOPLEVEL_HANDLE_V1_STATE_MAXIMIZED: t->maximized = true; break;
		}
	}
}

/* all properties of one change were sent: show them */
static void handle_done(void *data, zwlr_foreign_toplevel_handle_v1 *) {
	Toplevel *t = (Toplevel*)data;

	if(is_ede_window(t->app_id)) {
		if(t->button) {
			wl.taskbar->remove_toplevel_button(t->button);
			t->button = NULL;
		}
		return;
	}

	if(!t->button)
		t->button = wl.taskbar->add_toplevel_button(t->handle);

	t->button->update_from_toplevel(t->title.c_str(), t->app_id.c_str());
	wl.taskbar->toplevel_state_changed(t->button, t->activated);
}

static void handle_closed(void *data, zwlr_foreign_toplevel_handle_v1 *h) {
	Toplevel *t = (Toplevel*)data;

	if(t->button)
		wl.taskbar->remove_toplevel_button(t->button);

	wl.toplevels.remove(t);
	zwlr_foreign_toplevel_handle_v1_destroy(h);
	delete t;
}

static void handle_parent(void *, zwlr_foreign_toplevel_handle_v1 *, zwlr_foreign_toplevel_handle_v1 *) { }

static const zwlr_foreign_toplevel_handle_v1_listener handle_listener = {
	handle_title,
	handle_app_id,
	handle_output_enter,
	handle_output_leave,
	handle_state,
	handle_done,
	handle_closed,
	handle_parent
};

/* ---------------------------------------------------------------- manager and registry */

static void manager_toplevel(void *, zwlr_foreign_toplevel_manager_v1 *, zwlr_foreign_toplevel_handle_v1 *h) {
	Toplevel *t = new Toplevel;
	t->handle = h;
	t->button = NULL;
	t->activated = t->minimized = t->maximized = false;

	wl.toplevels.push_back(t);
	zwlr_foreign_toplevel_handle_v1_add_listener(h, &handle_listener, t);
}

static void manager_finished(void *, zwlr_foreign_toplevel_manager_v1 *) {
	E_WARNING(E_STRLOC ": the compositor stopped sending the window list\n");
}

static const zwlr_foreign_toplevel_manager_v1_listener manager_listener = {
	manager_toplevel,
	manager_finished
};

static void registry_global(void *, wl_registry *reg, uint32_t name, const char *iface, uint32_t version) {
	if(strcmp(iface, zwlr_foreign_toplevel_manager_v1_interface.name) == 0 && !wl.manager) {
		uint32_t v = version < 3 ? version : 3;
		wl.manager = (zwlr_foreign_toplevel_manager_v1*)
			wl_registry_bind(reg, name, &zwlr_foreign_toplevel_manager_v1_interface, v);
	} else if(strcmp(iface, wl_seat_interface.name) == 0 && !wl.seat) {
		/* needed to activate windows */
		wl.seat = (wl_seat*)wl_registry_bind(reg, name, &wl_seat_interface, 1);
	}
}

static void registry_global_remove(void *, wl_registry *, uint32_t) { }

static const wl_registry_listener registry_listener = {
	registry_global,
	registry_global_remove
};

/* the Wayland socket is readable: read and handle the events */
static void display_cb(int, void *) {
	if(wl_display_dispatch(wl.display) == -1) {
		E_WARNING(E_STRLOC ": lost the Wayland connection; the taskbar stops following windows\n");
		Fl::remove_fd(wl_display_get_fd(wl.display));
		return;
	}

	flush();
}

bool wl_toplevels_start(Taskbar *tb) {
	if(wl.display) return true;

	/* only meaningful inside a Wayland session */
	if(!getenv("WAYLAND_DISPLAY"))
		return false;

	wl.display = wl_display_connect(NULL);
	if(!wl.display)
		return false;

	wl.taskbar = tb;
	wl.registry = wl_display_get_registry(wl.display);
	wl_registry_add_listener(wl.registry, &registry_listener, NULL);

	/* get the globals */
	wl_display_roundtrip(wl.display);

	if(!wl.manager) {
		E_DEBUG(E_STRLOC ": the compositor has no wlr-foreign-toplevel-management, using EWMH\n");
		wl_toplevels_stop();
		return false;
	}

	zwlr_foreign_toplevel_manager_v1_add_listener(wl.manager, &manager_listener, NULL);

	/* get the windows that already exist */
	wl_display_roundtrip(wl.display);

	Fl::add_fd(wl_display_get_fd(wl.display), FL_READ, display_cb, NULL);
	flush();
	return true;
}

void wl_toplevels_stop(void) {
	if(!wl.display) return;

	Fl::remove_fd(wl_display_get_fd(wl.display));

	for(std::list<Toplevel*>::iterator it = wl.toplevels.begin(); it != wl.toplevels.end(); ++it) {
		zwlr_foreign_toplevel_handle_v1_destroy((*it)->handle);
		delete *it;
	}
	wl.toplevels.clear();

	if(wl.manager) zwlr_foreign_toplevel_manager_v1_destroy(wl.manager);
	if(wl.seat)    wl_seat_destroy(wl.seat);
	if(wl.registry) wl_registry_destroy(wl.registry);

	wl_display_disconnect(wl.display);

	wl.manager = NULL;
	wl.seat = NULL;
	wl.registry = NULL;
	wl.display = NULL;
	wl.taskbar = NULL;
}

/* ---------------------------------------------------------------- actions */

void wl_toplevel_activate(void *h) {
	Toplevel *t = find((zwlr_foreign_toplevel_handle_v1*)h);
	if(!t || !wl.seat) return;

	if(t->minimized)
		zwlr_foreign_toplevel_handle_v1_unset_minimized(t->handle);
	zwlr_foreign_toplevel_handle_v1_activate(t->handle, wl.seat);
	flush();
}

void wl_toplevel_close(void *h) {
	Toplevel *t = find((zwlr_foreign_toplevel_handle_v1*)h);
	if(!t) return;

	zwlr_foreign_toplevel_handle_v1_close(t->handle);
	flush();
}

void wl_toplevel_minimize(void *h) {
	Toplevel *t = find((zwlr_foreign_toplevel_handle_v1*)h);
	if(!t) return;

	zwlr_foreign_toplevel_handle_v1_set_minimized(t->handle);
	flush();
}

void wl_toplevel_toggle_maximize(void *h) {
	Toplevel *t = find((zwlr_foreign_toplevel_handle_v1*)h);
	if(!t) return;

	if(t->maximized)
		zwlr_foreign_toplevel_handle_v1_unset_maximized(t->handle);
	else
		zwlr_foreign_toplevel_handle_v1_set_maximized(t->handle);

	wl_toplevel_activate(h);
}

bool wl_toplevel_is_minimized(void *h) {
	Toplevel *t = find((zwlr_foreign_toplevel_handle_v1*)h);
	return t && t->minimized;
}

#else /* EDE_HAVE_FOREIGN_TOPLEVEL */

bool wl_toplevels_start(Taskbar *) { return false; }
void wl_toplevels_stop(void) { }
void wl_toplevel_activate(void *) { }
void wl_toplevel_close(void *) { }
void wl_toplevel_minimize(void *) { }
void wl_toplevel_toggle_maximize(void *) { }
bool wl_toplevel_is_minimized(void *) { return false; }

#endif
