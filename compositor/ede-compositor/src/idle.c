// SPDX-License-Identifier: GPL-2.0-or-later
// Idle and power (8.1.6): ext-idle-notify (the screen locker and the idle daemon learn when
// the user stops), idle-inhibit (a visible window can hold the session awake, e.g. a video)
// and wlr-output-power-management (turn an output off and on, which is what an idle daemon
// does after the lock).

#include <stdlib.h>

#include <wlr/types/wlr_idle_inhibit_v1.h>
#include <wlr/types/wlr_idle_notify_v1.h>
#include <wlr/types/wlr_output_power_management_v1.h>
#include <wlr/util/log.h>

#include "server.h"

// Any input event is activity.
void idle_activity(struct server *server)
{
	if (server->idle_notifier != nullptr) {
		wlr_idle_notifier_v1_notify_activity(server->idle_notifier, server->seat);
	}
}

// A surface can be seen: a window on the shown workspace and not minimized, or any other
// surface that is mapped.
static bool surface_seen(struct wlr_surface *surface)
{
	struct wlr_surface *root = wlr_surface_get_root_surface(surface);
	struct wlr_xdg_toplevel *xdg_toplevel = wlr_xdg_toplevel_try_from_wlr_surface(root);
	if (xdg_toplevel != nullptr && xdg_toplevel->base->data != nullptr) {
		const struct wlr_scene_tree *tree = xdg_toplevel->base->data;
		const struct toplevel *toplevel = tree->node.data;
		return toplevel != nullptr && toplevel->kind == NODE_TOPLEVEL && view_visible(toplevel);
	}
	return root->mapped;
}

// An inhibitor counts while its surface can be seen. `ignore` is one that is going away.
static void recompute(struct server *server, const struct wlr_idle_inhibitor_v1 *ignore)
{
	if (server->idle_notifier == nullptr || server->idle_inhibit == nullptr) {
		return;
	}
	bool inhibited = false;
	struct wlr_idle_inhibitor_v1 *inhibitor;
	wl_list_for_each(inhibitor, &server->idle_inhibit->inhibitors, link) {
		if ((ignore == nullptr || inhibitor != ignore) && inhibitor->surface != nullptr &&
		    surface_seen(inhibitor->surface)) {
			inhibited = true;
		}
	}
	wlr_idle_notifier_v1_set_inhibited(server->idle_notifier, inhibited);
}

void idle_update_inhibit(struct server *server)
{
	recompute(server, nullptr);
}

struct inhibitor_watch {
	struct server *server;
	struct wlr_idle_inhibitor_v1 *inhibitor;
	struct wl_listener destroy;
};

static void inhibitor_destroy(struct wl_listener *listener, void *)
{
	struct inhibitor_watch *watch = wl_container_of(listener, watch, destroy);
	wl_list_remove(&watch->destroy.link);
	recompute(watch->server, watch->inhibitor);
	free(watch);
}

static void new_inhibitor(struct wl_listener *listener, void *data)
{
	struct server *server = wl_container_of(listener, server, new_idle_inhibitor);
	struct wlr_idle_inhibitor_v1 *inhibitor = data;
	struct inhibitor_watch *watch = calloc(1, sizeof(*watch));
	if (watch == nullptr) {
		wlr_log_errno(WLR_ERROR, "calloc");
		return;
	}
	watch->server = server;
	watch->inhibitor = inhibitor;
	watch->destroy.notify = inhibitor_destroy;
	wl_signal_add(&inhibitor->events.destroy, &watch->destroy);
	recompute(server, nullptr);
}

static void power_set_mode(struct wl_listener *, void *data)
{
	const struct wlr_output_power_v1_set_mode_event *event = data;
	struct wlr_output_state state;
	wlr_output_state_init(&state);
	wlr_output_state_set_enabled(&state, event->mode == ZWLR_OUTPUT_POWER_V1_MODE_ON);
	if (!wlr_output_commit_state(event->output, &state)) {
		wlr_log(WLR_ERROR, "cannot change the power state of output %s", event->output->name);
	}
	wlr_output_state_finish(&state);
}

bool idle_init(struct server *server)
{
	server->idle_notifier = wlr_idle_notifier_v1_create(server->display);
	server->idle_inhibit = wlr_idle_inhibit_v1_create(server->display);
	struct wlr_output_power_manager_v1 *power = wlr_output_power_manager_v1_create(server->display);
	if (server->idle_notifier == nullptr || server->idle_inhibit == nullptr || power == nullptr) {
		wlr_log(WLR_ERROR, "cannot create the idle and power protocols");
		return false;
	}
	server->new_idle_inhibitor.notify = new_inhibitor;
	wl_signal_add(&server->idle_inhibit->events.new_inhibitor, &server->new_idle_inhibitor);
	server->power_set_mode.notify = power_set_mode;
	wl_signal_add(&power->events.set_mode, &server->power_set_mode);
	server->idle_ready = true;
	return true;
}

void idle_finish(struct server *server)
{
	if (!server->idle_ready) {
		return;
	}
	wl_list_remove(&server->new_idle_inhibitor.link);
	wl_list_remove(&server->power_set_mode.link);
	server->idle_ready = false;
}
