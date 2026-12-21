// SPDX-License-Identifier: GPL-2.0-or-later
// Test client for windows: one xdg toplevel with a solid colour, asking for server-side
// decorations. Prints one line per event:
//   mode server|client | configure WxH [maximized] [fullscreen] [activated] | closed
// usage: window-client [--title T] [--size WxH] [--fixed] [--color RRGGBB] [--parent]
//                      [--max] [--full]
#define _GNU_SOURCE
#include <stdint.h>
#include <stdio.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#include <wayland-client.h>

#include "xdg-decoration-unstable-v1-client-protocol.h"
#include "xdg-dialog-v1-client-protocol.h"
#include "xdg-shell-client-protocol.h"

static struct wl_compositor *compositor;
static struct wl_shm *shm;
static struct xdg_wm_base *wm_base;
static struct zxdg_decoration_manager_v1 *decoration_manager;
static struct xdg_wm_dialog_v1 *wm_dialog;

static struct wl_surface *surface;
static struct xdg_toplevel *toplevel;
static int width = 400;
static int height = 300;
static uint32_t color = 0xff00aa00;
static bool opt_fixed;
static bool opt_max;
static bool opt_full;
static bool done;
static volatile sig_atomic_t want_full; // SIGUSR1 toggles full screen, SIGUSR2 toggles maximized
static volatile sig_atomic_t want_max;

static void on_signal(int sig)
{
	if (sig == SIGUSR1) {
		want_full = 1;
	} else {
		want_max = 1;
	}
}

static struct wl_buffer *make_buffer(int w, int h)
{
	size_t size = (size_t)w * (size_t)h * 4;
	int fd = memfd_create("window-client", MFD_CLOEXEC);
	if (fd < 0 || ftruncate(fd, (off_t)size) != 0) {
		perror("memfd");
		exit(1);
	}
	uint32_t *pixels = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (pixels == MAP_FAILED) {
		perror("mmap");
		exit(1);
	}
	for (size_t i = 0; i < size / 4; i++) {
		pixels[i] = color;
	}
	munmap(pixels, size);
	struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, (int32_t)size);
	struct wl_buffer *buffer = wl_shm_pool_create_buffer(pool, 0, w, h, w * 4, WL_SHM_FORMAT_ARGB8888);
	wl_shm_pool_destroy(pool);
	close(fd);
	return buffer;
}

static void xdg_surface_configure(void *, struct xdg_surface *xdg_surface, uint32_t serial)
{
	xdg_surface_ack_configure(xdg_surface, serial);
	struct wl_buffer *buffer = make_buffer(width, height);
	wl_surface_attach(surface, buffer, 0, 0);
	wl_surface_commit(surface);
}

static const struct xdg_surface_listener xdg_surface_listener = {xdg_surface_configure};

// The parent window of --parent: answers its configure with a 500x400 buffer.
static void parent_configure(void *data, struct xdg_surface *xdg_surface, uint32_t serial)
{
	struct wl_surface *parent_surface = data;
	xdg_surface_ack_configure(xdg_surface, serial);
	struct wl_buffer *buffer = make_buffer(500, 400);
	wl_surface_attach(parent_surface, buffer, 0, 0);
	wl_surface_commit(parent_surface);
}

static const struct xdg_surface_listener parent_listener = {parent_configure};

static void toplevel_configure(void *, struct xdg_toplevel *, int32_t w, int32_t h, struct wl_array *states)
{
	bool maximized = false;
	bool fullscreen = false;
	bool activated = false;
	uint32_t *state;
	wl_array_for_each(state, states) {
		maximized |= *state == XDG_TOPLEVEL_STATE_MAXIMIZED;
		fullscreen |= *state == XDG_TOPLEVEL_STATE_FULLSCREEN;
		activated |= *state == XDG_TOPLEVEL_STATE_ACTIVATED;
	}
	if (w > 0 && h > 0) {
		width = w;
		height = h;
	}
	printf("configure %dx%d%s%s%s\n", w, h, maximized ? " maximized" : "",
		fullscreen ? " fullscreen" : "", activated ? " activated" : "");
}

static void toplevel_close(void *, struct xdg_toplevel *)
{
	printf("closed\n");
	done = true;
}

static void toplevel_bounds(void *, struct xdg_toplevel *, int32_t, int32_t) {}
static void toplevel_caps(void *, struct xdg_toplevel *, struct wl_array *) {}

static const struct xdg_toplevel_listener toplevel_listener = {
	toplevel_configure, toplevel_close, toplevel_bounds, toplevel_caps};

static void decoration_configure(void *, struct zxdg_toplevel_decoration_v1 *, uint32_t mode)
{
	printf("mode %s\n", mode == ZXDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE ? "server" : "client");
}

static const struct zxdg_toplevel_decoration_v1_listener decoration_listener = {decoration_configure};

static void ping(void *, struct xdg_wm_base *base, uint32_t serial)
{
	xdg_wm_base_pong(base, serial);
}

static const struct xdg_wm_base_listener wm_base_listener = {ping};

static void registry_global(void *, struct wl_registry *registry, uint32_t name,
	const char *interface, uint32_t version)
{
	if (strcmp(interface, wl_compositor_interface.name) == 0) {
		compositor = wl_registry_bind(registry, name, &wl_compositor_interface, 4);
	} else if (strcmp(interface, wl_shm_interface.name) == 0) {
		shm = wl_registry_bind(registry, name, &wl_shm_interface, 1);
	} else if (strcmp(interface, xdg_wm_base_interface.name) == 0) {
		wm_base = wl_registry_bind(registry, name, &xdg_wm_base_interface, version < 6 ? version : 6);
	} else if (strcmp(interface, zxdg_decoration_manager_v1_interface.name) == 0) {
		decoration_manager = wl_registry_bind(registry, name, &zxdg_decoration_manager_v1_interface, 1);
	} else if (strcmp(interface, xdg_wm_dialog_v1_interface.name) == 0) {
		wm_dialog = wl_registry_bind(registry, name, &xdg_wm_dialog_v1_interface, 1);
	}
}

static void registry_global_remove(void *, struct wl_registry *, uint32_t) {}

static const struct wl_registry_listener registry_listener = {registry_global, registry_global_remove};

int main(int argc, char **argv)
{
	setvbuf(stdout, nullptr, _IOLBF, 0);
	const char *title = "window-client";
	bool opt_parent = false;
	bool opt_modal = false; // with --parent: a modal dialog (xdg-dialog)
	for (int i = 1; i < argc; i++) {
		const char *arg = argv[i];
		const char *value = i + 1 < argc ? argv[i + 1] : "";
		if (strcmp(arg, "--title") == 0) {
			title = value;
			i++;
		} else if (strcmp(arg, "--size") == 0) {
			if (sscanf(value, "%dx%d", &width, &height) != 2 || width < 1 || height < 1) {
				return 2;
			}
			i++;
		} else if (strcmp(arg, "--color") == 0) {
			color = 0xff000000u | (uint32_t)strtoul(value, nullptr, 16);
			i++;
		} else if (strcmp(arg, "--fixed") == 0) {
			opt_fixed = true;
		} else if (strcmp(arg, "--modal") == 0) {
			opt_modal = true;
		} else if (strcmp(arg, "--parent") == 0) {
			opt_parent = true;
		} else if (strcmp(arg, "--max") == 0) {
			opt_max = true;
		} else if (strcmp(arg, "--full") == 0) {
			opt_full = true;
		} else {
			fprintf(stderr, "usage: window-client [--title T] [--size WxH] [--fixed] [--color RRGGBB] [--parent] [--max] [--full]\n");
			return 2;
		}
	}
	struct wl_display *display = wl_display_connect(nullptr);
	if (display == nullptr) {
		fprintf(stderr, "window-client: cannot connect to the compositor\n");
		return 1;
	}
	struct wl_registry *registry = wl_display_get_registry(display);
	wl_registry_add_listener(registry, &registry_listener, nullptr);
	wl_display_roundtrip(display);
	if (compositor == nullptr || shm == nullptr || wm_base == nullptr) {
		fprintf(stderr, "window-client: the compositor lacks wl_compositor, wl_shm or xdg-shell\n");
		return 1;
	}
	xdg_wm_base_add_listener(wm_base, &wm_base_listener, nullptr);

	// --parent: a first window, then this one is its dialog.
	struct xdg_toplevel *parent_toplevel = nullptr;
	if (opt_parent) {
		struct wl_surface *ps = wl_compositor_create_surface(compositor);
		struct xdg_surface *px = xdg_wm_base_get_xdg_surface(wm_base, ps);
		xdg_surface_add_listener(px, &parent_listener, ps);
		parent_toplevel = xdg_surface_get_toplevel(px);
		xdg_toplevel_set_title(parent_toplevel, "parent");
		wl_surface_commit(ps);
		wl_display_roundtrip(display);
		wl_display_roundtrip(display);
	}

	surface = wl_compositor_create_surface(compositor);
	struct xdg_surface *xdg_surface = xdg_wm_base_get_xdg_surface(wm_base, surface);
	xdg_surface_add_listener(xdg_surface, &xdg_surface_listener, nullptr);
	toplevel = xdg_surface_get_toplevel(xdg_surface);
	xdg_toplevel_add_listener(toplevel, &toplevel_listener, nullptr);
	xdg_toplevel_set_title(toplevel, title);
	xdg_toplevel_set_app_id(toplevel, "window-client");
	if (parent_toplevel != nullptr) {
		xdg_toplevel_set_parent(toplevel, parent_toplevel);
	}
	if (opt_modal) {
		if (wm_dialog == nullptr) {
			fprintf(stderr, "window-client: the compositor lacks xdg-dialog\n");
			return 1;
		}
		xdg_dialog_v1_set_modal(xdg_wm_dialog_v1_get_xdg_dialog(wm_dialog, toplevel));
	}
	if (opt_fixed) {
		xdg_toplevel_set_min_size(toplevel, width, height);
		xdg_toplevel_set_max_size(toplevel, width, height);
	}
	if (opt_max) {
		xdg_toplevel_set_maximized(toplevel);
	}
	if (opt_full) {
		xdg_toplevel_set_fullscreen(toplevel, nullptr);
	}
	if (decoration_manager != nullptr) {
		struct zxdg_toplevel_decoration_v1 *decoration =
			zxdg_decoration_manager_v1_get_toplevel_decoration(decoration_manager, toplevel);
		zxdg_toplevel_decoration_v1_add_listener(decoration, &decoration_listener, nullptr);
		zxdg_toplevel_decoration_v1_set_mode(decoration, ZXDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE);
	}
	wl_surface_commit(surface);
	struct sigaction action = {.sa_handler = on_signal};
	sigaction(SIGUSR1, &action, nullptr);
	sigaction(SIGUSR2, &action, nullptr);
	printf("ready\n");
	bool is_full = opt_full;
	bool is_max = opt_max;
	while (!done) {
		if (want_full) {
			want_full = 0;
			is_full = !is_full;
			if (is_full) {
				xdg_toplevel_set_fullscreen(toplevel, nullptr);
			} else {
				xdg_toplevel_unset_fullscreen(toplevel);
			}
		}
		if (want_max) {
			want_max = 0;
			is_max = !is_max;
			if (is_max) {
				xdg_toplevel_set_maximized(toplevel);
			} else {
				xdg_toplevel_unset_maximized(toplevel);
			}
		}
		// Wait for the compositor in slices, so that the signals above are looked at soon.
		while (wl_display_prepare_read(display) != 0) {
			wl_display_dispatch_pending(display);
		}
		wl_display_flush(display);
		struct pollfd pfd = {.fd = wl_display_get_fd(display), .events = POLLIN};
		if (poll(&pfd, 1, 100) > 0) {
			if (wl_display_read_events(display) == -1) {
				break;
			}
		} else {
			wl_display_cancel_read(display);
		}
		if (wl_display_dispatch_pending(display) == -1) {
			break;
		}
	}
	return 0;
}
