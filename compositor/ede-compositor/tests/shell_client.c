// SPDX-License-Identifier: GPL-2.0-or-later
// Test client that behaves like the taskbar and the pager: it lists the windows
// (wlr-foreign-toplevel-management) and the workspaces (ext-workspace-v1), prints what it
// sees, and does what the lines on its standard input say. Output, one line per event:
//   toplevel TITLE [maximized] [minimized] [activated] [fullscreen]
//   closed TITLE
//   workspace NAME active|inactive
// Input: activate TITLE | minimize TITLE | unminimize TITLE | maximize TITLE | close TITLE |
//        workspace NAME | quit
#define _GNU_SOURCE
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <wayland-client.h>

#include "ext-workspace-v1-client-protocol.h"
#include "wlr-foreign-toplevel-management-unstable-v1-client-protocol.h"

constexpr int MAX_ITEMS = 32;

struct window {
	struct zwlr_foreign_toplevel_handle_v1 *handle;
	char title[128];
	bool maximized, minimized, activated, fullscreen;
	bool dirty;
};
struct workspace {
	struct ext_workspace_handle_v1 *handle;
	char name[32];
	bool active, shown, dirty;
};

static struct wl_seat *seat;
static struct zwlr_foreign_toplevel_manager_v1 *toplevels;
static struct ext_workspace_manager_v1 *workspaces;
static struct window windows[MAX_ITEMS];
static struct workspace spaces[MAX_ITEMS];

static struct window *window_of(struct zwlr_foreign_toplevel_handle_v1 *handle)
{
	for (int i = 0; i < MAX_ITEMS; i++) {
		if (windows[i].handle == handle) {
			return &windows[i];
		}
	}
	return nullptr;
}

static struct window *window_titled(const char *title)
{
	for (int i = 0; i < MAX_ITEMS; i++) {
		if (windows[i].handle != nullptr && strcmp(windows[i].title, title) == 0) {
			return &windows[i];
		}
	}
	return nullptr;
}

static void th_title(void *, struct zwlr_foreign_toplevel_handle_v1 *h, const char *title)
{
	struct window *w = window_of(h);
	if (w != nullptr) {
		snprintf(w->title, sizeof(w->title), "%s", title);
		w->dirty = true;
	}
}
static void th_app_id(void *, struct zwlr_foreign_toplevel_handle_v1 *, const char *) { }
static void th_output(void *, struct zwlr_foreign_toplevel_handle_v1 *, struct wl_output *) { }
static void th_state(void *, struct zwlr_foreign_toplevel_handle_v1 *h, struct wl_array *state)
{
	struct window *w = window_of(h);
	if (w == nullptr) {
		return;
	}
	w->maximized = w->minimized = w->activated = w->fullscreen = false;
	uint32_t *value;
	wl_array_for_each(value, state) {
		w->maximized |= *value == ZWLR_FOREIGN_TOPLEVEL_HANDLE_V1_STATE_MAXIMIZED;
		w->minimized |= *value == ZWLR_FOREIGN_TOPLEVEL_HANDLE_V1_STATE_MINIMIZED;
		w->activated |= *value == ZWLR_FOREIGN_TOPLEVEL_HANDLE_V1_STATE_ACTIVATED;
		w->fullscreen |= *value == ZWLR_FOREIGN_TOPLEVEL_HANDLE_V1_STATE_FULLSCREEN;
	}
	w->dirty = true;
}
static void th_done(void *, struct zwlr_foreign_toplevel_handle_v1 *h)
{
	struct window *w = window_of(h);
	if (w == nullptr || !w->dirty) {
		return;
	}
	w->dirty = false;
	printf("toplevel %s%s%s%s%s\n", w->title, w->maximized ? " maximized" : "",
		w->minimized ? " minimized" : "", w->activated ? " activated" : "",
		w->fullscreen ? " fullscreen" : "");
	fflush(stdout);
}
static void th_closed(void *, struct zwlr_foreign_toplevel_handle_v1 *h)
{
	struct window *w = window_of(h);
	if (w == nullptr) {
		return;
	}
	printf("closed %s\n", w->title);
	fflush(stdout);
	zwlr_foreign_toplevel_handle_v1_destroy(h);
	memset(w, 0, sizeof(*w));
}
static void th_parent(void *, struct zwlr_foreign_toplevel_handle_v1 *, struct zwlr_foreign_toplevel_handle_v1 *) { }
static const struct zwlr_foreign_toplevel_handle_v1_listener handle_listener = {
	th_title, th_app_id, th_output, th_output, th_state, th_done, th_closed, th_parent,
};

static void tm_toplevel(void *, struct zwlr_foreign_toplevel_manager_v1 *,
	struct zwlr_foreign_toplevel_handle_v1 *handle)
{
	for (int i = 0; i < MAX_ITEMS; i++) {
		if (windows[i].handle == nullptr) {
			windows[i].handle = handle;
			zwlr_foreign_toplevel_handle_v1_add_listener(handle, &handle_listener, nullptr);
			return;
		}
	}
	zwlr_foreign_toplevel_handle_v1_destroy(handle);
}
static void tm_finished(void *, struct zwlr_foreign_toplevel_manager_v1 *) { }
static const struct zwlr_foreign_toplevel_manager_v1_listener toplevel_manager_listener = {
	tm_toplevel, tm_finished,
};

static struct workspace *space_of(struct ext_workspace_handle_v1 *handle)
{
	for (int i = 0; i < MAX_ITEMS; i++) {
		if (spaces[i].handle == handle) {
			return &spaces[i];
		}
	}
	return nullptr;
}

static void ws_id(void *, struct ext_workspace_handle_v1 *, const char *) { }
static void ws_name(void *, struct ext_workspace_handle_v1 *h, const char *name)
{
	struct workspace *s = space_of(h);
	if (s != nullptr) {
		snprintf(s->name, sizeof(s->name), "%s", name);
		s->dirty = true; // a new name is printed too
	}
}
static void ws_coordinates(void *, struct ext_workspace_handle_v1 *, struct wl_array *) { }
static void ws_state(void *, struct ext_workspace_handle_v1 *h, uint32_t state)
{
	struct workspace *s = space_of(h);
	if (s != nullptr) {
		bool active = (state & EXT_WORKSPACE_HANDLE_V1_STATE_ACTIVE) != 0;
		if (!s->shown || s->active != active) {
			s->dirty = true;
		}
		s->active = active;
	}
}
static void ws_capabilities(void *, struct ext_workspace_handle_v1 *, uint32_t) { }
static void ws_removed(void *, struct ext_workspace_handle_v1 *h)
{
	struct workspace *s = space_of(h);
	ext_workspace_handle_v1_destroy(h);
	if (s != nullptr) {
		memset(s, 0, sizeof(*s));
	}
}
static const struct ext_workspace_handle_v1_listener workspace_listener = {
	ws_id, ws_name, ws_coordinates, ws_state, ws_capabilities, ws_removed,
};

static void gr_capabilities(void *, struct ext_workspace_group_handle_v1 *, uint32_t) { }
static void gr_output(void *, struct ext_workspace_group_handle_v1 *, struct wl_output *) { }
static void gr_workspace(void *, struct ext_workspace_group_handle_v1 *, struct ext_workspace_handle_v1 *) { }
static void gr_removed(void *, struct ext_workspace_group_handle_v1 *g)
{
	ext_workspace_group_handle_v1_destroy(g);
}
static const struct ext_workspace_group_handle_v1_listener group_listener = {
	gr_capabilities, gr_output, gr_output, gr_workspace, gr_workspace, gr_removed,
};

static void wm_group(void *, struct ext_workspace_manager_v1 *, struct ext_workspace_group_handle_v1 *g)
{
	ext_workspace_group_handle_v1_add_listener(g, &group_listener, nullptr);
}
static void wm_workspace(void *, struct ext_workspace_manager_v1 *, struct ext_workspace_handle_v1 *handle)
{
	for (int i = 0; i < MAX_ITEMS; i++) {
		if (spaces[i].handle == nullptr) {
			spaces[i].handle = handle;
			ext_workspace_handle_v1_add_listener(handle, &workspace_listener, nullptr);
			return;
		}
	}
	ext_workspace_handle_v1_destroy(handle);
}
static void wm_done(void *, struct ext_workspace_manager_v1 *)
{
	for (int i = 0; i < MAX_ITEMS; i++) {
		if (spaces[i].handle != nullptr && spaces[i].dirty) {
			spaces[i].dirty = false;
			spaces[i].shown = true;
			printf("workspace %s %s\n", spaces[i].name, spaces[i].active ? "active" : "inactive");
			fflush(stdout);
		}
	}
}
static void wm_finished(void *, struct ext_workspace_manager_v1 *) { }
static const struct ext_workspace_manager_v1_listener workspace_manager_listener = {
	wm_group, wm_workspace, wm_done, wm_finished,
};

static void registry_global(void *, struct wl_registry *registry, uint32_t name,
	const char *interface, uint32_t version)
{
	if (strcmp(interface, wl_seat_interface.name) == 0) {
		seat = wl_registry_bind(registry, name, &wl_seat_interface, 1);
	} else if (strcmp(interface, zwlr_foreign_toplevel_manager_v1_interface.name) == 0) {
		toplevels = wl_registry_bind(registry, name, &zwlr_foreign_toplevel_manager_v1_interface,
			version < 3 ? version : 3);
		zwlr_foreign_toplevel_manager_v1_add_listener(toplevels, &toplevel_manager_listener, nullptr);
	} else if (strcmp(interface, ext_workspace_manager_v1_interface.name) == 0) {
		workspaces = wl_registry_bind(registry, name, &ext_workspace_manager_v1_interface, 1);
		ext_workspace_manager_v1_add_listener(workspaces, &workspace_manager_listener, nullptr);
	}
}
static void registry_remove(void *, struct wl_registry *, uint32_t) { }
static const struct wl_registry_listener registry_listener = {registry_global, registry_remove};

static bool command(const char *line)
{
	char verb[32];
	char arg[128] = "";
	if (sscanf(line, "%31s %127[^\n]", verb, arg) < 1) {
		return true;
	}
	if (strcmp(verb, "quit") == 0) {
		return false;
	}
	if (strcmp(verb, "workspace") == 0) {
		for (int i = 0; i < MAX_ITEMS; i++) {
			if (spaces[i].handle != nullptr && strcmp(spaces[i].name, arg) == 0) {
				ext_workspace_handle_v1_activate(spaces[i].handle);
				ext_workspace_manager_v1_commit(workspaces);
			}
		}
		return true;
	}
	struct window *w = window_titled(arg);
	if (w == nullptr) {
		printf("no window %s\n", arg);
		fflush(stdout);
		return true;
	}
	if (strcmp(verb, "activate") == 0) {
		zwlr_foreign_toplevel_handle_v1_activate(w->handle, seat);
	} else if (strcmp(verb, "minimize") == 0) {
		zwlr_foreign_toplevel_handle_v1_set_minimized(w->handle);
	} else if (strcmp(verb, "unminimize") == 0) {
		zwlr_foreign_toplevel_handle_v1_unset_minimized(w->handle);
	} else if (strcmp(verb, "maximize") == 0) {
		zwlr_foreign_toplevel_handle_v1_set_maximized(w->handle);
	} else if (strcmp(verb, "close") == 0) {
		zwlr_foreign_toplevel_handle_v1_close(w->handle);
	}
	return true;
}

int main(void)
{
	struct wl_display *display = wl_display_connect(nullptr);
	if (display == nullptr) {
		fprintf(stderr, "cannot connect\n");
		return 1;
	}
	struct wl_registry *registry = wl_display_get_registry(display);
	wl_registry_add_listener(registry, &registry_listener, nullptr);
	wl_display_roundtrip(display);
	if (toplevels == nullptr || workspaces == nullptr || seat == nullptr) {
		fprintf(stderr, "the compositor lacks foreign-toplevel or ext-workspace\n");
		return 1;
	}
	wl_display_roundtrip(display);
	printf("ready\n");
	fflush(stdout);

	char buffer[256];
	size_t used = 0;
	bool running = true;
	while (running) {
		wl_display_flush(display);
		struct pollfd fds[2] = {{wl_display_get_fd(display), POLLIN, 0}, {0, POLLIN, 0}};
		while (wl_display_prepare_read(display) != 0) {
			wl_display_dispatch_pending(display);
		}
		wl_display_flush(display);
		if (poll(fds, 2, -1) < 0) {
			wl_display_cancel_read(display);
			break;
		}
		if (fds[0].revents & POLLIN) {
			wl_display_read_events(display);
			wl_display_dispatch_pending(display);
		} else {
			wl_display_cancel_read(display);
		}
		if (fds[1].revents & (POLLIN | POLLHUP)) {
			ssize_t n = read(0, buffer + used, sizeof(buffer) - used - 1);
			if (n <= 0) {
				break;
			}
			used += (size_t)n;
			buffer[used] = '\0';
			char *newline;
			while ((newline = strchr(buffer, '\n')) != nullptr) {
				*newline = '\0';
				running = command(buffer) && running;
				used -= (size_t)(newline + 1 - buffer);
				memmove(buffer, newline + 1, used + 1);
			}
			if (used >= sizeof(buffer) - 1) {
				used = 0;
			}
		}
	}
	wl_display_disconnect(display);
	return 0;
}
