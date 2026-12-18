// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

/* Mock compositor for tests/run.sh */
#include <wayland-server.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "ws-server.h"

static struct wl_resource *ws_res[3];
static struct wl_resource *mgr_res;
static int active = 0, pending = -1;
static const char *names[3] = { "Main", "Web", "Mail" };

static void send_states(void) {
	for(int i = 0; i < 3; i++)
		ext_workspace_handle_v1_send_state(ws_res[i], i == active ? EXT_WORKSPACE_HANDLE_V1_STATE_ACTIVE : 0);
	ext_workspace_manager_v1_send_done(mgr_res);
}

static void ws_destroy(struct wl_client *c, struct wl_resource *r) { wl_resource_destroy(r); }
static void ws_activate(struct wl_client *c, struct wl_resource *r) {
	for(int i = 0; i < 3; i++) if(ws_res[i] == r) pending = i;
	fprintf(stderr, "mock: activate request %d\n", pending);
}
static void ws_noop(struct wl_client *c, struct wl_resource *r) {}
static void ws_assign(struct wl_client *c, struct wl_resource *r, struct wl_resource *g) {}
static const struct ext_workspace_handle_v1_interface ws_impl = { ws_destroy, ws_activate, ws_noop, ws_assign, ws_noop };

static void mgr_commit(struct wl_client *c, struct wl_resource *r) {
	fprintf(stderr, "mock: commit\n");
	if(pending >= 0) { active = pending; pending = -1; send_states(); }
}
static void mgr_stop(struct wl_client *c, struct wl_resource *r) { ext_workspace_manager_v1_send_finished(r); }
static const struct ext_workspace_manager_v1_interface mgr_impl = { mgr_commit, mgr_stop };

static void grp_create(struct wl_client *c, struct wl_resource *r, const char *n) {}
static void grp_destroy(struct wl_client *c, struct wl_resource *r) { wl_resource_destroy(r); }
static const struct ext_workspace_group_handle_v1_interface grp_impl = { grp_create, grp_destroy };

static void bind(struct wl_client *client, void *data, uint32_t version, uint32_t id) {
	mgr_res = wl_resource_create(client, &ext_workspace_manager_v1_interface, 1, id);
	wl_resource_set_implementation(mgr_res, &mgr_impl, NULL, NULL);
	struct wl_resource *g = wl_resource_create(client, &ext_workspace_group_handle_v1_interface, 1, 0);
	wl_resource_set_implementation(g, &grp_impl, NULL, NULL);
	ext_workspace_manager_v1_send_workspace_group(mgr_res, g);
	for(int i = 0; i < 3; i++) {
		ws_res[i] = wl_resource_create(client, &ext_workspace_handle_v1_interface, 1, 0);
		wl_resource_set_implementation(ws_res[i], &ws_impl, NULL, NULL);
		ext_workspace_manager_v1_send_workspace(mgr_res, ws_res[i]);
		ext_workspace_handle_v1_send_name(ws_res[i], names[i]);
		ext_workspace_group_handle_v1_send_workspace_enter(g, ws_res[i]);
	}
	send_states();
}

int main(void) {
	struct wl_display *d = wl_display_create();
	wl_display_add_socket(d, "wl-mock");
	wl_global_create(d, &ext_workspace_manager_v1_interface, 1, NULL, bind);
	wl_display_run(d);
}
