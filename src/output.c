// SPDX-License-Identifier: GPL-2.0-or-later
// Outputs: a new output gets its preferred mode and joins the layout and the scene.
// Derived from tinywl (wlroots, CC0).

#include <stdlib.h>
#include <time.h>

#include <wlr/types/wlr_output.h>
#include <wlr/util/log.h>

#include "server.h"

static void output_frame(struct wl_listener *listener, void *)
{
	struct output *output = wl_container_of(listener, output, frame);
	struct wlr_scene_output *scene_output =
		wlr_scene_get_scene_output(output->server->scene, output->wlr_output);
	if (scene_output == nullptr) {
		return;
	}
	wlr_scene_output_commit(scene_output, nullptr);

	struct timespec now;
	if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) {
		wlr_log_errno(WLR_ERROR, "clock_gettime");
		return;
	}
	wlr_scene_output_send_frame_done(scene_output, &now);
}

static void output_request_state(struct wl_listener *listener, void *data)
{
	struct output *output = wl_container_of(listener, output, request_state);
	const struct wlr_output_event_request_state *event = data;
	if (!wlr_output_commit_state(output->wlr_output, event->state)) {
		wlr_log(WLR_ERROR, "cannot apply the state requested for output %s",
			output->wlr_output->name);
	}
}

static void output_destroy(struct wl_listener *listener, void *)
{
	struct output *output = wl_container_of(listener, output, destroy);
	wl_list_remove(&output->frame.link);
	wl_list_remove(&output->request_state.link);
	wl_list_remove(&output->destroy.link);
	wl_list_remove(&output->link);
	free(output);
}

static void server_new_output(struct wl_listener *listener, void *data)
{
	struct server *server = wl_container_of(listener, server, new_output);
	struct wlr_output *wlr_output = data;

	if (!wlr_output_init_render(wlr_output, server->allocator, server->renderer)) {
		wlr_log(WLR_ERROR, "cannot initialise rendering for output %s", wlr_output->name);
		return;
	}

	struct output *output = calloc(1, sizeof(*output));
	if (output == nullptr) {
		wlr_log_errno(WLR_ERROR, "calloc");
		return;
	}

	struct wlr_output_state state;
	wlr_output_state_init(&state);
	wlr_output_state_set_enabled(&state, true);
	// Safeguard: the preferred mode. Outputs without modes (nested, headless) keep theirs.
	struct wlr_output_mode *mode = wlr_output_preferred_mode(wlr_output);
	if (mode != nullptr) {
		wlr_output_state_set_mode(&state, mode);
	}
	bool committed = wlr_output_commit_state(wlr_output, &state);
	wlr_output_state_finish(&state);
	if (!committed) {
		wlr_log(WLR_ERROR, "cannot enable output %s", wlr_output->name);
		free(output);
		return;
	}

	output->server = server;
	output->wlr_output = wlr_output;
	output->frame.notify = output_frame;
	wl_signal_add(&wlr_output->events.frame, &output->frame);
	output->request_state.notify = output_request_state;
	wl_signal_add(&wlr_output->events.request_state, &output->request_state);
	output->destroy.notify = output_destroy;
	wl_signal_add(&wlr_output->events.destroy, &output->destroy);
	wl_list_insert(&server->outputs, &output->link);

	struct wlr_output_layout_output *l_output =
		wlr_output_layout_add_auto(server->output_layout, wlr_output);
	struct wlr_scene_output *scene_output = wlr_scene_output_create(server->scene, wlr_output);
	if (l_output == nullptr || scene_output == nullptr) {
		wlr_log(WLR_ERROR, "cannot add output %s to the layout", wlr_output->name);
		return;
	}
	wlr_scene_output_layout_add_output(server->scene_layout, l_output, scene_output);
	wlr_log(WLR_INFO, "output %s added", wlr_output->name);
}

bool output_init(struct server *server)
{
	wl_list_init(&server->outputs);
	server->new_output.notify = server_new_output;
	wl_signal_add(&server->backend->events.new_output, &server->new_output);
	server->output_ready = true;
	return true;
}

void output_finish(struct server *server)
{
	if (!server->output_ready) {
		return;
	}
	wl_list_remove(&server->new_output.link);
	server->output_ready = false;
}
