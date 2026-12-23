// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
// The screen magnifier: the output under the pointer shows an enlarged part of itself. The
// scene is drawn as always, but into buffers of our own, and the part around the pointer is
// then scaled into the output. The view moves in proportion to the pointer, so the pointer is
// seen where it really is and a click lands on what it points at.

#include <time.h>

#include <wlr/render/swapchain.h>
#include <wlr/render/wlr_texture.h>
#include <wlr/types/wlr_output.h>
#include <wlr/util/log.h>
#include <wlr/util/transform.h>

#include "a11y.h"
#include "server.h"

static void schedule_all(struct server *server)
{
	struct output *output;
	wl_list_for_each(output, &server->outputs, link) {
		wlr_output_schedule_frame(output->wlr_output);
	}
}

void magnifier_set(struct server *server, float zoom)
{
	zoom = zoom < 1.0f ? 1.0f : zoom > 16.0f ? 16.0f : zoom;
	if (zoom < 1.01f) {
		zoom = 1.0f;
	}
	if (zoom == server->a11y.zoom) {
		return;
	}
	server->a11y.zoom = zoom;
	schedule_all(server);
}

void magnifier_moved(struct server *server)
{
	if (server->a11y.zoom > 1.0f) {
		schedule_all(server);
	}
}

void magnifier_output_finish(struct output *output)
{
	if (output->zoom_locked) {
		wlr_output_lock_software_cursors(output->wlr_output, false);
		output->zoom_locked = false;
	}
	if (output->zoom_source != nullptr) {
		wlr_buffer_unlock(output->zoom_source);
		output->zoom_source = nullptr;
	}
	if (output->zoom_swapchain != nullptr) {
		wlr_swapchain_destroy(output->zoom_swapchain);
		output->zoom_swapchain = nullptr;
	}
}

// Back to normal drawing: everything is painted again.
static void leave(struct output *output, struct wlr_scene_output *scene_output)
{
	magnifier_output_finish(output);
	wlr_damage_ring_add_whole(&scene_output->damage_ring);
}

// The scene as it is now, unscaled, into one of our buffers.
static bool compose(struct output *output, struct wlr_scene_output *scene_output)
{
	struct wlr_output *wlr_output = output->wlr_output;
	struct wlr_output_state state;
	wlr_output_state_init(&state);
	if (output->zoom_swapchain == nullptr) {
		if (!wlr_output_configure_primary_swapchain(wlr_output, &state, &output->zoom_swapchain)) {
			wlr_output_state_finish(&state);
			return false;
		}
		wlr_damage_ring_add_whole(&scene_output->damage_ring);
	}
	struct wlr_scene_output_state_options options = {.swapchain = output->zoom_swapchain};
	bool built = wlr_scene_output_build_state(scene_output, &state, &options);
	if (built && (state.committed & WLR_OUTPUT_STATE_BUFFER)) {
		if (output->zoom_source != nullptr) {
			wlr_buffer_unlock(output->zoom_source);
		}
		output->zoom_source = wlr_buffer_lock(state.buffer);
	}
	wlr_output_state_finish(&state);
	return built && output->zoom_source != nullptr;
}

bool magnifier_frame(struct output *output)
{
	struct server *server = output->server;
	struct wlr_output *wlr_output = output->wlr_output;
	struct wlr_scene_output *scene_output =
		wlr_scene_get_scene_output(server->scene, wlr_output);
	if (scene_output == nullptr) {
		return false;
	}
	struct wlr_box box;
	wlr_output_layout_get_box(server->output_layout, wlr_output, &box);
	float zoom = server->a11y.zoom;
	if (zoom <= 1.0f || !wlr_output->enabled ||
	    !wlr_box_contains_point(&box, server->cursor->x, server->cursor->y)) {
		if (output->zoom_locked) {
			leave(output, scene_output);
		}
		return false;
	}
	if (!output->zoom_locked) {
		// The pointer has to be part of the picture to be enlarged with it.
		wlr_output_lock_software_cursors(wlr_output, true);
		output->zoom_locked = true;
		wlr_damage_ring_add_whole(&scene_output->damage_ring);
	}
	if ((output->zoom_source == nullptr || wlr_scene_output_needs_frame(scene_output)) &&
	    !compose(output, scene_output)) {
		wlr_log(WLR_ERROR, "cannot magnify output %s", wlr_output->name);
		server->a11y.zoom = 1.0f;
		leave(output, scene_output);
		return false;
	}

	struct wlr_texture *texture = wlr_texture_from_buffer(server->renderer, output->zoom_source);
	if (texture == nullptr) {
		return false;
	}
	// The pointer in the pixels of the buffer.
	double x = (server->cursor->x - box.x) * wlr_output->scale;
	double y = (server->cursor->y - box.y) * wlr_output->scale;
	int width, height;
	wlr_output_transformed_resolution(wlr_output, &width, &height);
	struct wlr_fbox source = {
		.x = x * (1.0 - 1.0 / zoom),
		.y = y * (1.0 - 1.0 / zoom),
		.width = width / (double)zoom,
		.height = height / (double)zoom,
	};
	wlr_fbox_transform(&source, &source, wlr_output_transform_invert(wlr_output->transform),
		width, height);

	struct wlr_output_state state;
	wlr_output_state_init(&state);
	struct wlr_render_pass *pass = wlr_output_begin_render_pass(wlr_output, &state, nullptr);
	if (pass != nullptr) {
		// The transfer function stays 0, "not said": wlroots has no name for it.
		// NOLINTNEXTLINE(bugprone-invalid-enum-default-initialization)
		wlr_render_pass_add_texture(pass, &(struct wlr_render_texture_options){
			.texture = texture,
			.src_box = source,
			.dst_box = {.width = wlr_output->width, .height = wlr_output->height},
			.filter_mode = WLR_SCALE_FILTER_BILINEAR,
			.blend_mode = WLR_RENDER_BLEND_MODE_NONE,
		});
		if (wlr_render_pass_submit(pass)) {
			wlr_output_commit_state(wlr_output, &state);
		}
	}
	wlr_output_state_finish(&state);
	wlr_texture_destroy(texture);
	return true;
}
