// SPDX-License-Identifier: GPL-2.0-or-later
// Outputs: any number, plugged and unplugged at any time. A new output gets the mode, scale and
// position the configuration gave it; without one its preferred mode, to the right of the ones
// already there. wlr-output-management lets a settings program read and change them while the
// compositor runs. Derived from tinywl (wlroots, CC0).

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include <wlr/backend/headless.h>
#include <wlr/backend/multi.h>
#include <wlr/types/wlr_output.h>
#include <wlr/types/wlr_output_management_v1.h>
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

// ---- what the clients of wlr-output-management are told ----

static void publish(struct server *server)
{
	if (server->output_manager == nullptr) {
		return;
	}
	struct wlr_output_configuration_v1 *configuration = wlr_output_configuration_v1_create();
	if (configuration == nullptr) {
		return;
	}
	struct output *output;
	wl_list_for_each(output, &server->outputs, link) {
		struct wlr_output_configuration_head_v1 *head =
			wlr_output_configuration_head_v1_create(configuration, output->wlr_output);
		if (head == nullptr) {
			wlr_output_configuration_v1_destroy(configuration);
			return;
		}
		struct wlr_box box;
		wlr_output_layout_get_box(server->output_layout, output->wlr_output, &box);
		head->state.x = box.x;
		head->state.y = box.y;
	}
	wlr_output_manager_v1_set_configuration(server->output_manager, configuration);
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

// The configuration of an output by name, made if there is none. nullptr and a reason if it cannot be.
static struct output_config *config_for(struct server *server, const char *name, const char **reason)
{
	if (strlen(name) >= sizeof(server->output_configs[0].name)) {
		*reason = "bad output name";
		return nullptr;
	}
	struct output_config *config = find_config(server, name, true);
	if (config == nullptr) {
		*reason = "too many outputs configured";
	}
	return config;
}

static struct output *output_by_name(struct server *server, const char *name)
{
	struct output *output;
	wl_list_for_each(output, &server->outputs, link) {
		if (strcmp(output->wlr_output->name, name) == 0) {
			return output;
		}
	}
	return nullptr;
}

// Puts the mode of a configuration in a state: the preferred one when it asks for none. An output
// without modes (nested, headless) takes any size. False if the output has no such mode.
static bool state_set_mode(struct wlr_output_state *state, struct wlr_output *wlr_output,
	int width, int height, int refresh)
{
	if (width == 0) {
		struct wlr_output_mode *preferred = wlr_output_preferred_mode(wlr_output);
		if (preferred != nullptr) {
			wlr_output_state_set_mode(state, preferred);
		}
		return true;
	}
	if (wl_list_empty(&wlr_output->modes)) {
		wlr_output_state_set_custom_mode(state, width, height, refresh);
		return true;
	}
	struct wlr_output_mode *mode, *best = nullptr;
	wl_list_for_each(mode, &wlr_output->modes, link) {
		if (mode->width != width || mode->height != height) {
			continue;
		}
		if (best == nullptr || (refresh == 0 ? mode->refresh > best->refresh
		    : abs(mode->refresh - refresh) < abs(best->refresh - refresh))) {
			best = mode;
		}
	}
	if (best == nullptr) {
		return false;
	}
	wlr_output_state_set_mode(state, best);
	return true;
}

static void output_place(struct server *server, struct wlr_output *wlr_output,
	const struct output_config *config)
{
	struct wlr_output_layout_output *placed = config != nullptr && config->positioned
		? wlr_output_layout_add(server->output_layout, wlr_output, config->x, config->y)
		: wlr_output_layout_add_auto(server->output_layout, wlr_output);
	if (placed == nullptr) {
		wlr_log(WLR_ERROR, "cannot place output %s", wlr_output->name);
	}
}

// The mode or the scale of an output changed: redo what is drawn for it.
static void output_changed(struct output *output)
{
	load_cursor_scale(output->server, output->wlr_output->scale);
	layer_arrange(output);
	decor_reload(output->server); // the frames are drawn for the scale
}

const char *output_set_scale(struct server *server, const char *name, float scale)
{
	const char *reason = nullptr;
	struct output_config *config = config_for(server, name, &reason);
	if (config == nullptr) {
		return reason;
	}
	config->scale = scale;
	struct output *output = output_by_name(server, name);
	if (output == nullptr) {
		return nullptr;
	}
	struct wlr_output_state state;
	wlr_output_state_init(&state);
	wlr_output_state_set_scale(&state, scale);
	bool committed = wlr_output_commit_state(output->wlr_output, &state);
	wlr_output_state_finish(&state);
	if (!committed) {
		return "the output refused the scale";
	}
	output_changed(output);
	publish(server);
	return nullptr;
}

const char *output_set_mode(struct server *server, const char *name, int width, int height, int refresh)
{
	const char *reason = nullptr;
	struct output_config *config = config_for(server, name, &reason);
	if (config == nullptr) {
		return reason;
	}
	config->width = width;
	config->height = height;
	config->refresh = refresh;
	struct output *output = output_by_name(server, name);
	if (output == nullptr) {
		return nullptr;
	}
	struct wlr_output_state state;
	wlr_output_state_init(&state);
	bool known = state_set_mode(&state, output->wlr_output, width, height, refresh);
	bool committed = known && wlr_output_commit_state(output->wlr_output, &state);
	wlr_output_state_finish(&state);
	if (!known) {
		return "no such mode";
	}
	if (!committed) {
		return "the output refused the mode";
	}
	output_changed(output);
	publish(server);
	return nullptr;
}

const char *output_set_position(struct server *server, const char *name, bool positioned, int x, int y)
{
	const char *reason = nullptr;
	struct output_config *config = config_for(server, name, &reason);
	if (config == nullptr) {
		return reason;
	}
	config->positioned = positioned;
	config->x = x;
	config->y = y;
	struct output *output = output_by_name(server, name);
	if (output != nullptr) {
		output_place(server, output->wlr_output, config); // layout_change does the rest
		publish(server);
	}
	return nullptr;
}

// ---- wlr-output-management ----

// What a request asks of one output, and what it had before (to go back if another one fails).
struct head_change {
	struct output *output;
	const struct wlr_output_head_v1_state *wanted;
	struct wlr_output_mode *old_mode;
	int old_width, old_height, old_refresh;
	float old_scale;
	enum wl_output_transform old_transform;
};

static float round_scale(float scale)
{
	return (float)((double)(long)((double)scale * 120.0 + 0.5) / 120.0);
}

static bool head_commit(const struct head_change *change, bool test_only)
{
	struct wlr_output *wlr_output = change->output->wlr_output;
	struct wlr_output_state state;
	wlr_output_state_init(&state);
	wlr_output_head_v1_state_apply(change->wanted, &state);
	wlr_output_state_set_scale(&state, round_scale(change->wanted->scale));
	bool ok = test_only ? wlr_output_test_state(wlr_output, &state)
		: wlr_output_commit_state(wlr_output, &state);
	wlr_output_state_finish(&state);
	return ok;
}

static void head_restore(const struct head_change *change)
{
	struct wlr_output_state state;
	wlr_output_state_init(&state);
	if (change->old_mode != nullptr) {
		wlr_output_state_set_mode(&state, change->old_mode);
	} else {
		wlr_output_state_set_custom_mode(&state, change->old_width, change->old_height,
			change->old_refresh);
	}
	wlr_output_state_set_scale(&state, change->old_scale);
	wlr_output_state_set_transform(&state, change->old_transform);
	if (!wlr_output_commit_state(change->output->wlr_output, &state)) {
		wlr_log(WLR_ERROR, "cannot restore output %s", change->output->wlr_output->name);
	}
	wlr_output_state_finish(&state);
}

// The changes of a request. Turning an output off is not done (it would leave its windows and
// panels nowhere, and all of them off leaves no way back): such a request is refused whole.
static bool gather(const struct wlr_output_configuration_v1 *configuration,
	struct head_change *changes, int *count)
{
	*count = 0;
	const struct wlr_output_configuration_head_v1 *head;
	wl_list_for_each(head, &configuration->heads, link) {
		struct wlr_output *wlr_output = head->state.output;
		struct output *output = wlr_output->data;
		if (!head->state.enabled) {
			if (wlr_output->enabled) {
				return false;
			}
			continue;
		}
		if (output == nullptr || *count >= MAX_OUTPUT_CONFIGS ||
		    head->state.scale < 1.0f || head->state.scale > 4.0f ||
		    abs(head->state.x) > OUTPUT_POSITION_MAX || abs(head->state.y) > OUTPUT_POSITION_MAX ||
		    (head->state.mode == nullptr && (head->state.custom_mode.width > OUTPUT_SIZE_MAX ||
		     head->state.custom_mode.height > OUTPUT_SIZE_MAX))) {
			return false;
		}
		changes[(*count)++] = (struct head_change){
			.output = output,
			.wanted = &head->state,
			.old_mode = wlr_output->current_mode,
			.old_width = wlr_output->width,
			.old_height = wlr_output->height,
			.old_refresh = wlr_output->refresh,
			.old_scale = wlr_output->scale,
			.old_transform = wlr_output->transform,
		};
	}
	return true;
}

static bool apply(struct server *server, const struct wlr_output_configuration_v1 *configuration,
	bool test_only)
{
	struct head_change changes[MAX_OUTPUT_CONFIGS];
	int count = 0;
	if (!gather(configuration, changes, &count)) {
		return false;
	}
	for (int i = 0; i < count; i++) {
		if (!head_commit(&changes[i], true)) {
			return false;
		}
	}
	if (test_only) {
		return true;
	}
	for (int i = 0; i < count; i++) {
		if (!head_commit(&changes[i], false)) {
			while (i-- > 0) {
				head_restore(&changes[i]);
				output_changed(changes[i].output);
			}
			return false;
		}
	}
	for (int i = 0; i < count; i++) {
		struct wlr_output *wlr_output = changes[i].output->wlr_output;
		const struct wlr_output_head_v1_state *wanted = changes[i].wanted;
		// Kept, so that an output that goes and comes back gets the same again.
		struct output_config *config = find_config(server, wlr_output->name, true);
		if (config != nullptr) {
			config->width = wlr_output->width;
			config->height = wlr_output->height;
			config->refresh = wlr_output->refresh;
			config->scale = wlr_output->scale;
			config->positioned = true;
			config->x = wanted->x;
			config->y = wanted->y;
		}
		if (wlr_output_layout_add(server->output_layout, wlr_output, wanted->x, wanted->y) == nullptr) {
			wlr_log(WLR_ERROR, "cannot place output %s", wlr_output->name);
		}
		output_changed(changes[i].output);
	}
	return true;
}

static void handle_request(struct server *server, struct wlr_output_configuration_v1 *configuration,
	bool test_only)
{
	if (apply(server, configuration, test_only)) {
		wlr_output_configuration_v1_send_succeeded(configuration);
	} else {
		wlr_output_configuration_v1_send_failed(configuration);
	}
	wlr_output_configuration_v1_destroy(configuration);
	if (!test_only) {
		publish(server);
	}
}

static void output_apply(struct wl_listener *listener, void *data)
{
	struct server *server = wl_container_of(listener, server, output_apply);
	handle_request(server, data, false);
}

static void output_test(struct wl_listener *listener, void *data)
{
	struct server *server = wl_container_of(listener, server, output_test);
	handle_request(server, data, true);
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
	const struct output_config *config = find_config(server, wlr_output->name, false);
	float scale = config != nullptr ? config->scale : 1.0f;
	if (config == nullptr || !state_set_mode(&state, wlr_output, config->width, config->height,
		    config->refresh)) {
		state_set_mode(&state, wlr_output, 0, 0, 0);
	}
	wlr_output_state_set_scale(&state, scale);
	bool committed = wlr_output_commit_state(wlr_output, &state);
	if (!committed && config != nullptr && config->width != 0) {
		// Safeguard: a mode the output does not take must not leave the screen dark.
		state_set_mode(&state, wlr_output, 0, 0, 0);
		committed = wlr_output_commit_state(wlr_output, &state);
	}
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

	output_place(server, wlr_output, config);
	struct wlr_output_layout_output *l_output =
		wlr_output_layout_get(server->output_layout, wlr_output);
	struct wlr_scene_output *scene_output = wlr_scene_output_create(server->scene, wlr_output);
	if (l_output == nullptr || scene_output == nullptr) {
		wlr_log(WLR_ERROR, "cannot add output %s to the layout", wlr_output->name);
		return;
	}
	wlr_scene_output_layout_add_output(server->scene_layout, l_output, scene_output);
	layer_arrange(output);
	workspace_output_added(server, wlr_output);
	publish(server);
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
	publish(server);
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
	server->output_manager = wlr_output_manager_v1_create(server->display);
	if (server->output_manager == nullptr) {
		wlr_log(WLR_ERROR, "cannot create wlr-output-management");
		wl_list_remove(&server->new_output.link);
		wl_list_remove(&server->layout_change.link);
		return false;
	}
	server->output_apply.notify = output_apply;
	wl_signal_add(&server->output_manager->events.apply, &server->output_apply);
	server->output_test.notify = output_test;
	wl_signal_add(&server->output_manager->events.test, &server->output_test);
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
	wl_list_remove(&server->output_apply.link);
	wl_list_remove(&server->output_test.link);
	server->output_manager = nullptr;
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
