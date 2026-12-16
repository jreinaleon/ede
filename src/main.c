// SPDX-License-Identifier: GPL-2.0-or-later
// ede-compositor 8.1.1: windows, focus, move/resize, console switch and exit,
// with only the safeguards (docs/08-compositor.md). Derived from tinywl (wlroots, CC0).

#include <errno.h>
#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include <wlr/types/wlr_compositor.h>
#include <wlr/types/wlr_data_device.h>
#include <wlr/types/wlr_screencopy_v1.h>
#include <wlr/types/wlr_subcompositor.h>
#include <wlr/types/wlr_xdg_output_v1.h>
#include <wlr/util/log.h>

#include "server.h"

struct options {
	bool init_only;
	bool debug;
	bool test_protocols;
	int timeout_s; // 0: none
	char **command; // program to start once the socket exists, nullptr if none
};

static void usage(const char *program)
{
	fprintf(stderr,
		"usage: %s [--init-only] [--debug] [--test-protocols] [--timeout SECONDS] [-- PROGRAM [ARGS...]]\n",
		program);
}

static bool parse_args(int argc, char **argv, struct options *options)
{
	for (int i = 1; i < argc; i++) {
		if (strcmp(argv[i], "--init-only") == 0) {
			options->init_only = true;
		} else if (strcmp(argv[i], "--debug") == 0) {
			options->debug = true;
		} else if (strcmp(argv[i], "--test-protocols") == 0) {
			options->test_protocols = true;
		} else if (strcmp(argv[i], "--timeout") == 0) {
			if (++i >= argc) {
				return false;
			}
			char *end = nullptr;
			errno = 0;
			long value = strtol(argv[i], &end, 10);
			if (errno != 0 || end == argv[i] || *end != '\0' || value < 1 || value > 86400) {
				return false;
			}
			options->timeout_s = (int)value;
		} else if (strcmp(argv[i], "--") == 0) {
			if (i + 1 >= argc) {
				return false;
			}
			options->command = &argv[i + 1];
			return true;
		} else {
			return false;
		}
	}
	return true;
}

static int on_signal(int signo, void *data)
{
	struct server *server = data;
	wlr_log(WLR_INFO, "signal %d: shutting down", signo);
	wl_display_terminate(server->display);
	return 0;
}

static int on_sigchld(int, void *)
{
	// Reap the programs we started; nothing else is waited for here.
	while (waitpid(-1, nullptr, WNOHANG) > 0) {
	}
	return 0;
}

static int on_timeout(void *data)
{
	struct server *server = data;
	wlr_log(WLR_INFO, "timeout: shutting down");
	wl_display_terminate(server->display);
	return 0;
}

// No shell: the program and its arguments go straight to execvp.
static void spawn(char **command)
{
	pid_t pid = fork();
	if (pid < 0) {
		wlr_log_errno(WLR_ERROR, "fork");
		return;
	}
	if (pid == 0) {
		// The event loop blocks signals for signalfd; the program must not inherit that.
		sigset_t set;
		sigemptyset(&set);
		sigprocmask(SIG_SETMASK, &set, nullptr);
		// argv is the operator's own command line, not remote input.
		execvp(command[0], command); // NOLINT(clang-analyzer-optin.taint.GenericTaint)
		perror(command[0]);
		_exit(127);
	}
}

static bool add_source(struct server *server, struct wl_event_source *source)
{
	if (source == nullptr) {
		return false;
	}
	server->sources[server->n_sources++] = source;
	return true;
}

// Releases whatever exists; safe on a partly initialised server.
static void server_finish(struct server *server)
{
	for (int i = 0; i < server->n_sources; i++) {
		wl_event_source_remove(server->sources[i]);
	}
	server->n_sources = 0;
	if (server->display != nullptr) {
		wl_display_destroy_clients(server->display);
	}
	input_finish(server);
	view_finish(server);
	output_finish(server);
	if (server->scene != nullptr) {
		wlr_scene_node_destroy(&server->scene->tree.node);
	}
	if (server->cursor_mgr != nullptr) {
		wlr_xcursor_manager_destroy(server->cursor_mgr);
	}
	if (server->cursor != nullptr) {
		wlr_cursor_destroy(server->cursor);
	}
	if (server->allocator != nullptr) {
		wlr_allocator_destroy(server->allocator);
	}
	if (server->renderer != nullptr) {
		wlr_renderer_destroy(server->renderer);
	}
	if (server->backend != nullptr) {
		wlr_backend_destroy(server->backend);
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

	server->backend = wlr_backend_autocreate(loop, &server->session);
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

	if (wlr_compositor_create(server->display, 5, server->renderer) == nullptr ||
	    wlr_subcompositor_create(server->display) == nullptr ||
	    wlr_data_device_manager_create(server->display) == nullptr) {
		wlr_log(WLR_ERROR, "cannot create the core protocols");
		return false;
	}

	server->output_layout = wlr_output_layout_create(server->display);
	server->scene = wlr_scene_create();
	if (server->output_layout == nullptr || server->scene == nullptr) {
		wlr_log(WLR_ERROR, "cannot create the scene");
		return false;
	}
	server->scene_layout = wlr_scene_attach_output_layout(server->scene, server->output_layout);
	if (server->scene_layout == nullptr) {
		wlr_log(WLR_ERROR, "cannot attach the output layout to the scene");
		return false;
	}

	// grim needs screencopy and xdg-output; xdg-output is also for the panel (8.1.3).
	if (server->test_protocols &&
	    (wlr_screencopy_manager_v1_create(server->display) == nullptr ||
	     wlr_xdg_output_manager_v1_create(server->display, server->output_layout) == nullptr)) {
		wlr_log(WLR_ERROR, "cannot create screencopy and xdg-output");
		return false;
	}

	return output_init(server) && view_init(server) && input_init(server);
}

int main(int argc, char **argv)
{
	struct options options = {};
	if (!parse_args(argc, argv, &options)) {
		usage(argv[0]);
		return EXIT_FAILURE;
	}
	wlr_log_init(options.debug ? WLR_DEBUG : WLR_INFO, nullptr);

	struct server server = {};
	server.test_protocols = options.test_protocols;
	int status = EXIT_FAILURE;
	if (!server_init(&server)) {
		goto out;
	}

	const char *socket = wl_display_add_socket_auto(server.display);
	if (socket == nullptr) {
		wlr_log(WLR_ERROR, "cannot create the Wayland socket");
		goto out;
	}
	if (!wlr_backend_start(server.backend)) {
		wlr_log(WLR_ERROR, "cannot start the backend");
		goto out;
	}
	if (setenv("WAYLAND_DISPLAY", socket, true) != 0) {
		wlr_log_errno(WLR_ERROR, "setenv");
		goto out;
	}
	wlr_log(WLR_INFO, "running on WAYLAND_DISPLAY=%s", socket);

	if (!options.init_only) {
		struct wl_event_loop *loop = wl_display_get_event_loop(server.display);
		if (!add_source(&server, wl_event_loop_add_signal(loop, SIGINT, on_signal, &server)) ||
		    !add_source(&server, wl_event_loop_add_signal(loop, SIGTERM, on_signal, &server)) ||
		    !add_source(&server, wl_event_loop_add_signal(loop, SIGCHLD, on_sigchld, nullptr))) {
			wlr_log(WLR_ERROR, "cannot install the signal handlers");
			goto out;
		}
		if (options.timeout_s > 0) {
			struct wl_event_source *timer = wl_event_loop_add_timer(loop, on_timeout, &server);
			if (!add_source(&server, timer) ||
			    wl_event_source_timer_update(timer, options.timeout_s * 1000) != 0) {
				wlr_log(WLR_ERROR, "cannot arm the timeout");
				goto out;
			}
		}
		if (options.command != nullptr) {
			spawn(options.command);
		}
		wl_display_run(server.display);
	}
	status = EXIT_SUCCESS;

out:
	server_finish(&server);
	return status;
}
