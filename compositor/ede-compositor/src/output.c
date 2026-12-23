// SPDX-License-Identifier: GPL-2.0-or-later
// Outputs: any number, plugged and unplugged at any time. A new output gets its preferred
// mode (and the scale the configuration gave it) and joins the layout, to the right of the
// ones already there. Derived from tinywl (wlroots, CC0).

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include <wlr/backend/headless.h>
#include <wlr/backend/multi.h>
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
	if (!magnifier_frame(output)) {
		wlr_scene_output_commit(scene_output, nullptr);
	}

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
		return;
	}
	layer_arrange(output); // a new mode changes what the layer surfaces fill
}

static void output_destroy(struct wl_listener *listener, void *)
{
	struct output *output = wl_container_of(listener, output, destroy);
	magnifier_output_finish(output);
	layer_output_gone(output);
	workspace_output_removed(output->server, output->wlr_output);
	wl_list_remove(&output->frame.link);
	wl_list_remove(&output->request_state.link);
	wl_list_remove(&output->destroy.link);
	wl_list_remove(&output->link);
	output->wlr_output->data = nullptr;
	wlr_log(WLR_INFO, "output %s removed", output->wlr_output->name);
	free(output);
}

// ---- configuration of an output ----

static struct output_config *find_config(struct server *server, const char *name, bool create)
{
	struct output_config *free_slot = nullptr;
	for (int i = 0; i < MAX_OUTPUT_CONFIGS; i++) {
		struct output_config *config = &server->output_configs[i];
		if (config->used && strcmp(config->name, name) == 0) {
			return config;
		}
		if (!config->used && free_slot == nullptr) {
			free_slot = config;
		}
	}
	if (create && free_slot != nullptr) {
		free_slot->used = true;
		snprintf(free_slot->name, sizeof(free_slot->name), "%s", name);
		free_slot->scale = 1.0f;
	}
	return create ? free_slot : nullptr;
}

static void load_cursor_scale(struct server *server, float scale)
{
	if (server->cursor_mgr != nullptr && !wlr_xcursor_manager_load(server->cursor_mgr, scale)) {
		wlr_log(WLR_ERROR, "cannot load the cursor theme at scale %g", (double)scale);
	}
}

const char *output_set_scale(struct server *server, const char *name, float scale)
{
	if (strlen(name) >= sizeof(server->output_configs[0].name)) {
		return "bad output name";
	}
	struct output_config *config = find_config(server, name, true);
	if (config == nullptr) {
		return "too many outputs configured";
	}
	config->scale = scale;
	struct output *output;
	wl_list_for_each(output, &server->outputs, link) {
		if (strcmp(output->wlr_output->name, name) != 0) {
			continue;
		}
		struct wlr_output_state state;
		wlr_output_state_init(&state);
		wlr_output_state_set_scale(&state, scale);
		bool committed = wlr_output_commit_state(output->wlr_output, &state);
		wlr_output_state_finish(&state);
		if (!committed) {
			return "the output refused the scale";
		}
		load_cursor_scale(server, scale);
		layer_arrange(output);
		decor_reload(server); // the frames are drawn for the scale
	}
	return nullptr;
}

struct output *output_at_cursor(struct server *server)
{
	if (server->cursor != nullptr) {
		struct wlr_output *wlr_output = wlr_output_layout_output_at(server->output_layout,
			server->cursor->x, server->cursor->y);
		if (wlr_output != nullptr && wlr_output->data != nullptr) {
			return wlr_output->data;
		}
	}
	if (wl_list_empty(&server->outputs)) {
		return nullptr;
	}
	struct output *first = wl_container_of(server->outputs.next, first, link);
	return first;
}

float output_scale_at(struct server *server, double lx, double ly)
{
	struct wlr_output *wlr_output = wlr_output_layout_output_at(server->output_layout, lx, ly);
	return wlr_output != nullptr && wlr_output->scale >= 1.0f ? wlr_output->scale : 1.0f;
}

// ---- new outputs ----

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
	const struct output_config *config = find_config(server, wlr_output->name, false);
	float scale = config != nullptr ? config->scale : 1.0f;
	wlr_output_state_set_scale(&state, scale);
	bool committed = wlr_output_commit_state(wlr_output, &state);
	wlr_output_state_finish(&state);
	if (!committed) {
		wlr_log(WLR_ERROR, "cannot enable output %s", wlr_output->name);
		free(output);
		return;
	}
	load_cursor_scale(server, scale);

	output->server = server;
	output->wlr_output = wlr_output;
	for (int i = 0; i < LAYER_COUNT; i++) {
		wl_list_init(&output->layers[i]);
	}
	wlr_output->data = output;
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
	layer_arrange(output);
	workspace_output_added(server, wlr_output);
	wlr_log(WLR_INFO, "output %s added", wlr_output->name);
}

// The layout changed (an output came, went or was resized): redo what depends on it.
static void layout_change(struct wl_listener *listener, void *)
{
	struct server *server = wl_container_of(listener, server, layout_change);
	struct output *output;
	wl_list_for_each(output, &server->outputs, link) {
		layer_arrange(output);
	}
	view_rescue_offscreen(server);
	lock_arrange(server);
	decor_rescale(server);
}

// ---- test only: outputs that come and go on the headless backend ----

static void find_headless(struct wlr_backend *backend, void *data)
{
	if (wlr_backend_is_headless(backend)) {
		*(struct wlr_backend **)data = backend;
	}
}

static struct wlr_backend *headless_backend(struct server *server)
{
	if (wlr_backend_is_headless(server->backend)) {
		return server->backend;
	}
	struct wlr_backend *found = nullptr;
	if (wlr_backend_is_multi(server->backend)) {
		wlr_multi_for_each_backend(server->backend, find_headless, (void *)&found);
	}
	return found;
}

const char *output_test_add(struct server *server, char *name, size_t size)
{
	if (!server->test_protocols) {
		return "not available";
	}
	struct wlr_backend *backend = headless_backend(server);
	if (backend == nullptr) {
		return "not available";
	}
	struct wlr_output *wlr_output = wlr_headless_add_output(backend, 1024, 768);
	if (wlr_output == nullptr) {
		return "cannot add the output";
	}
	snprintf(name, size, "%s", wlr_output->name);
	return nullptr;
}

const char *output_test_remove(struct server *server, const char *name)
{
	if (!server->test_protocols) {
		return "not available";
	}
	struct output *output;
	wl_list_for_each(output, &server->outputs, link) {
		if (strcmp(output->wlr_output->name, name) == 0) {
			if (!wlr_output_is_headless(output->wlr_output)) {
				return "not a headless output";
			}
			wlr_output_destroy(output->wlr_output);
			return nullptr;
		}
	}
	return "no such output";
}

bool output_init(struct server *server)
{
	wl_list_init(&server->outputs);
	server->new_output.notify = server_new_output;
	wl_signal_add(&server->backend->events.new_output, &server->new_output);
	server->layout_change.notify = layout_change;
	wl_signal_add(&server->output_layout->events.change, &server->layout_change);
	server->output_ready = true;
	return true;
}

void output_finish(struct server *server)
{
	if (!server->output_ready) {
		return;
	}
	wl_list_remove(&server->new_output.link);
	wl_list_remove(&server->layout_change.link);
	server->output_ready = false;
}

// A new cursor manager (theme or size changed) loads the scales the outputs use.
void output_reload_cursor(struct server *server)
{
	struct output *output;
	load_cursor_scale(server, 1.0f);
	wl_list_for_each(output, &server->outputs, link) {
		load_cursor_scale(server, output->wlr_output->scale);
	}
}
