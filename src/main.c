// SPDX-License-Identifier: GPL-2.0-or-later
// ede-compositor 8.1.0: opens the backend, the renderer and the scene, then
// waits for SIGINT/SIGTERM. Nothing else yet (see docs/08-compositor.md).

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <wayland-server-core.h>
#include <wlr/backend.h>
#include <wlr/render/allocator.h>
#include <wlr/render/wlr_renderer.h>
#include <wlr/types/wlr_output_layout.h>
#include <wlr/types/wlr_scene.h>
#include <wlr/util/log.h>

struct server {
	struct wl_display *display;
	struct wlr_backend *backend;
	struct wlr_renderer *renderer;
	struct wlr_allocator *allocator;
	struct wlr_scene *scene;
	struct wlr_output_layout *output_layout;
	struct wlr_scene_output_layout *scene_layout;
};

static int on_signal(int signo, void *data)
{
	struct server *server = data;
	wlr_log(WLR_INFO, "signal %d: shutting down", signo);
	wl_display_terminate(server->display);
	return 0;
}

// Releases whatever exists; safe on a partly initialised server.
static void server_finish(struct server *server)
{
	if (server->display != nullptr) {
		wl_display_destroy_clients(server->display);
	}
	if (server->scene != nullptr) {
		wlr_scene_node_destroy(&server->scene->tree.node);
	}
	if (server->backend != nullptr) {
		wlr_backend_destroy(server->backend);
	}
	if (server->allocator != nullptr) {
		wlr_allocator_destroy(server->allocator);
	}
	if (server->renderer != nullptr) {
		wlr_renderer_destroy(server->renderer);
	}
	if (server->display != nullptr) {
		wl_display_destroy(server->display);
	}
	*server = (struct server){};
}

static bool server_init(struct server *server)
{
	server->display = wl_display_create();
	if (server->display == nullptr) {
		wlr_log(WLR_ERROR, "cannot create the Wayland display");
		return false;
	}
	struct wl_event_loop *loop = wl_display_get_event_loop(server->display);

	server->backend = wlr_backend_autocreate(loop, nullptr);
	if (server->backend == nullptr) {
		wlr_log(WLR_ERROR, "cannot create the backend");
		return false;
	}
	server->renderer = wlr_renderer_autocreate(server->backend);
	if (server->renderer == nullptr) {
		wlr_log(WLR_ERROR, "cannot create the renderer");
		return false;
	}
	if (!wlr_renderer_init_wl_display(server->renderer, server->display)) {
		wlr_log(WLR_ERROR, "cannot initialise the renderer for the display");
		return false;
	}
	server->allocator = wlr_allocator_autocreate(server->backend, server->renderer);
	if (server->allocator == nullptr) {
		wlr_log(WLR_ERROR, "cannot create the allocator");
		return false;
	}
	server->scene = wlr_scene_create();
	server->output_layout = wlr_output_layout_create(server->display);
	if (server->scene == nullptr || server->output_layout == nullptr) {
		wlr_log(WLR_ERROR, "cannot create the scene");
		return false;
	}
	server->scene_layout = wlr_scene_attach_output_layout(server->scene, server->output_layout);
	if (server->scene_layout == nullptr) {
		wlr_log(WLR_ERROR, "cannot attach the output layout to the scene");
		return false;
	}
	return true;
}

int main(int argc, char **argv)
{
	bool init_only = false;
	for (int i = 1; i < argc; i++) {
		if (strcmp(argv[i], "--init-only") == 0) {
			init_only = true;
		} else {
			fprintf(stderr, "usage: %s [--init-only]\n", argv[0]);
			return EXIT_FAILURE;
		}
	}

	wlr_log_init(WLR_INFO, nullptr);

	struct server server = {};
	int status = EXIT_FAILURE;
	if (!server_init(&server)) {
		goto out;
	}
	if (!wlr_backend_start(server.backend)) {
		wlr_log(WLR_ERROR, "cannot start the backend");
		goto out;
	}
	wlr_log(WLR_INFO, "backend, renderer and scene are up");

	if (!init_only) {
		struct wl_event_loop *loop = wl_display_get_event_loop(server.display);
		if (wl_event_loop_add_signal(loop, SIGINT, on_signal, &server) == nullptr ||
		    wl_event_loop_add_signal(loop, SIGTERM, on_signal, &server) == nullptr) {
			wlr_log(WLR_ERROR, "cannot install the signal handlers");
			goto out;
		}
		wl_display_run(server.display);
	}
	status = EXIT_SUCCESS;

out:
	server_finish(&server);
	return status;
}
