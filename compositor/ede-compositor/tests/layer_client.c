// SPDX-License-Identifier: GPL-2.0-or-later
// Test client for wlr-layer-shell: puts a coloured bar on every output (and on each one
// that appears), optionally with a popup, and prints what happens, one line per event:
//   configured OUTPUT WxH | popup OUTPUT X Y WxH | submenu OUTPUT X Y WxH | closed OUTPUT | removed OUTPUT
// usage: layer-client [--layer background|bottom|top|overlay] [--exclusive N] [--height H]
//                     [--anchor top|bottom|full] [--color RRGGBB] [--popup]
//                     [--submenu] [--tooltip] [--keyboard]   (keyboard: exclusive, like a launcher)
#define _GNU_SOURCE
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#include <wayland-client.h>

#include "wlr-layer-shell-unstable-v1-client-protocol.h"
#include "xdg-shell-client-protocol.h"

struct panel {
	struct panel *next;
	uint32_t global_name;
	struct wl_output *output;
	char name[64];
	struct wl_surface *surface;
	struct zwlr_layer_surface_v1 *layer_surface;
	// popup
	struct wl_surface *popup_surface;
	struct xdg_surface *popup_xdg;
	struct xdg_popup *popup;
	bool popup_done;
	// popup of the popup: a submenu
	struct wl_surface *submenu_surface;
	struct xdg_surface *submenu_xdg;
	struct xdg_popup *submenu;
	bool initial; // there when the client started
};

static struct wl_display *display;
static struct wl_compositor *compositor;
static struct wl_shm *shm;
static struct zwlr_layer_shell_v1 *layer_shell;
static struct xdg_wm_base *wm_base;
static struct panel *panels;

static uint32_t opt_layer = ZWLR_LAYER_SHELL_V1_LAYER_TOP;
static int opt_exclusive = 30;
static bool opt_keyboard;
static int opt_height = 30;
static uint32_t opt_anchor = ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP | ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT |
	ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT;
static uint32_t opt_color = 0xffff0000;
static bool opt_popup;
static bool opt_flip; // the popup is like a tooltip: from inside the panel, it may only flip
static bool opt_popup_all; // also on outputs that appear later (the caller removes them only after the popup shows)
static bool opt_submenu;
static bool started; // the first roundtrip is over: later outputs are hotplugged

// A solid ARGB buffer.
static struct wl_buffer *make_buffer(int width, int height, uint32_t color)
{
	size_t size = (size_t)width * (size_t)height * 4;
	int fd = memfd_create("layer-client", MFD_CLOEXEC);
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
	struct wl_buffer *buffer = wl_shm_pool_create_buffer(pool, 0, width, height, width * 4,
		WL_SHM_FORMAT_ARGB8888);
	wl_shm_pool_destroy(pool);
	close(fd);
	return buffer;
}

// ---- popup ----

static void panel_make_submenu(struct panel *panel);

static void popup_surface_configure(void *data, struct xdg_surface *xdg_surface, uint32_t serial)
{
	struct panel *panel = data;
	xdg_surface_ack_configure(xdg_surface, serial);
	struct wl_buffer *buffer = make_buffer(100, 40, 0xff00ff00);
	wl_surface_attach(panel->popup_surface, buffer, 0, 0);
	wl_surface_commit(panel->popup_surface);
	if (opt_submenu && panel->submenu == nullptr) {
		panel_make_submenu(panel);
	}
}

static const struct xdg_surface_listener popup_surface_listener = {popup_surface_configure};

static void submenu_surface_configure(void *data, struct xdg_surface *xdg_surface, uint32_t serial)
{
	struct panel *panel = data;
	xdg_surface_ack_configure(xdg_surface, serial);
	struct wl_buffer *buffer = make_buffer(100, 100, 0xff0000ff);
	wl_surface_attach(panel->submenu_surface, buffer, 0, 0);
	wl_surface_commit(panel->submenu_surface);
}

static const struct xdg_surface_listener submenu_surface_listener = {submenu_surface_configure};

static void submenu_configure(void *data, struct xdg_popup *, int32_t x, int32_t y, int32_t w, int32_t h)
{
	struct panel *panel = data;
	printf("submenu %s %d %d %dx%d\n", panel->name, x, y, w, h);
}

static void submenu_done(void *, struct xdg_popup *) {}

static void popup_configure(void *data, struct xdg_popup *, int32_t x, int32_t y, int32_t w, int32_t h)
{
	struct panel *panel = data;
	printf("popup %s %d %d %dx%d\n", panel->name, x, y, w, h);
}

static void popup_done(void *data, struct xdg_popup *)
{
	struct panel *panel = data;
	panel->popup_done = true;
	printf("popup-done %s\n", panel->name);
}

static void popup_repositioned(void *, struct xdg_popup *, uint32_t) {}

static const struct xdg_popup_listener popup_listener = {popup_configure, popup_done, popup_repositioned};
static const struct xdg_popup_listener submenu_listener = {submenu_configure, submenu_done, popup_repositioned};

// Beside the popup, from its top edge down, taller than it: like the last entry of a menu.
static void panel_make_submenu(struct panel *panel)
{
	panel->submenu_surface = wl_compositor_create_surface(compositor);
	panel->submenu_xdg = xdg_wm_base_get_xdg_surface(wm_base, panel->submenu_surface);
	xdg_surface_add_listener(panel->submenu_xdg, &submenu_surface_listener, panel);
	struct xdg_positioner *positioner = xdg_wm_base_create_positioner(wm_base);
	xdg_positioner_set_size(positioner, 100, 100);
	xdg_positioner_set_anchor_rect(positioner, 0, 0, 100, 40);
	xdg_positioner_set_anchor(positioner, XDG_POSITIONER_ANCHOR_TOP_RIGHT);
	xdg_positioner_set_gravity(positioner, XDG_POSITIONER_GRAVITY_BOTTOM_RIGHT);
	xdg_positioner_set_constraint_adjustment(positioner,
		XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_SLIDE_X | XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_SLIDE_Y);
	panel->submenu = xdg_surface_get_popup(panel->submenu_xdg, panel->popup_xdg, positioner);
	xdg_popup_add_listener(panel->submenu, &submenu_listener, panel);
	xdg_positioner_destroy(positioner);
	wl_surface_commit(panel->submenu_surface);
}

static void panel_make_popup(struct panel *panel)
{
	panel->popup_surface = wl_compositor_create_surface(compositor);
	panel->popup_xdg = xdg_wm_base_get_xdg_surface(wm_base, panel->popup_surface);
	xdg_surface_add_listener(panel->popup_xdg, &popup_surface_listener, panel);
	struct xdg_positioner *positioner = xdg_wm_base_create_positioner(wm_base);
	xdg_positioner_set_size(positioner, 100, 40);
	if (opt_flip) {
		xdg_positioner_set_anchor_rect(positioner, 10, 20, 20, opt_height - 20);
	} else {
		xdg_positioner_set_anchor_rect(positioner, 10, 0, 20, opt_height);
	}
	xdg_positioner_set_anchor(positioner, XDG_POSITIONER_ANCHOR_BOTTOM_LEFT);
	xdg_positioner_set_gravity(positioner, XDG_POSITIONER_GRAVITY_BOTTOM_RIGHT);
	// Like FLTK menus: slide into the free area when it would stick out.
	if (opt_flip) {
		xdg_positioner_set_constraint_adjustment(positioner,
			XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_SLIDE_X | XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_FLIP_Y);
	} else {
		xdg_positioner_set_constraint_adjustment(positioner,
			XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_SLIDE_X | XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_SLIDE_Y);
	}
	panel->popup = xdg_surface_get_popup(panel->popup_xdg, nullptr, positioner);
	xdg_popup_add_listener(panel->popup, &popup_listener, panel);
	zwlr_layer_surface_v1_get_popup(panel->layer_surface, panel->popup);
	xdg_positioner_destroy(positioner);
	wl_surface_commit(panel->popup_surface);
}

// ---- panels ----

static void layer_configure(void *data, struct zwlr_layer_surface_v1 *layer_surface, uint32_t serial,
	uint32_t width, uint32_t height)
{
	struct panel *panel = data;
	zwlr_layer_surface_v1_ack_configure(layer_surface, serial);
	if (width == 0 || height == 0) {
		return;
	}
	struct wl_buffer *buffer = make_buffer((int)width, (int)height, opt_color);
	wl_surface_attach(panel->surface, buffer, 0, 0);
	wl_surface_commit(panel->surface);
	printf("configured %s %ux%u\n", panel->name, width, height);
	// Only on the outputs that were there at the start: on an output that may be unplugged at
	// any moment, a popup requested after `closed` has no parent (the protocol's own race).
	if (opt_popup && (panel->initial || opt_popup_all) && panel->popup == nullptr && wm_base != nullptr) {
		panel_make_popup(panel);
	}
}

static void panel_destroy(struct panel *panel)
{
	for (struct panel **p = &panels; *p != nullptr; p = &(*p)->next) {
		if (*p == panel) {
			*p = panel->next;
			break;
		}
	}
	if (panel->submenu != nullptr) {
		xdg_popup_destroy(panel->submenu);
		xdg_surface_destroy(panel->submenu_xdg);
		wl_surface_destroy(panel->submenu_surface);
	}
	if (panel->popup != nullptr) {
		xdg_popup_destroy(panel->popup);
		xdg_surface_destroy(panel->popup_xdg);
		wl_surface_destroy(panel->popup_surface);
	}
	if (panel->layer_surface != nullptr) {
		zwlr_layer_surface_v1_destroy(panel->layer_surface);
		wl_surface_destroy(panel->surface);
	}
	wl_output_release(panel->output);
	free(panel);
}

static void layer_closed(void *data, struct zwlr_layer_surface_v1 *)
{
	struct panel *panel = data;
	printf("closed %s\n", panel->name);
	// The surface is gone; the output may still be there, but one bar per output is enough
	// for the test, so the panel is not opened again.
	zwlr_layer_surface_v1_destroy(panel->layer_surface);
	wl_surface_destroy(panel->surface);
	panel->layer_surface = nullptr;
	panel->surface = nullptr;
}

static const struct zwlr_layer_surface_v1_listener layer_listener = {layer_configure, layer_closed};

static void output_geometry(void *, struct wl_output *, int32_t, int32_t, int32_t, int32_t, int32_t,
	const char *, const char *, int32_t) {}
static void output_mode(void *, struct wl_output *, uint32_t, int32_t, int32_t, int32_t) {}
static void output_scale(void *, struct wl_output *, int32_t) {}
static void output_description(void *, struct wl_output *, const char *) {}

static void output_name(void *data, struct wl_output *, const char *name)
{
	struct panel *panel = data;
	snprintf(panel->name, sizeof(panel->name), "%s", name);
}

static void output_done(void *data, struct wl_output *)
{
	struct panel *panel = data;
	if (panel->surface != nullptr || panel->layer_surface != nullptr) {
		return; // already has its bar
	}
	panel->surface = wl_compositor_create_surface(compositor);
	panel->layer_surface = zwlr_layer_shell_v1_get_layer_surface(layer_shell, panel->surface,
		panel->output, opt_layer, "layer-client");
	zwlr_layer_surface_v1_add_listener(panel->layer_surface, &layer_listener, panel);
	zwlr_layer_surface_v1_set_anchor(panel->layer_surface, opt_anchor);
	zwlr_layer_surface_v1_set_size(panel->layer_surface, 0, (uint32_t)opt_height);
	zwlr_layer_surface_v1_set_exclusive_zone(panel->layer_surface, opt_exclusive);
	if (opt_keyboard) {
		zwlr_layer_surface_v1_set_keyboard_interactivity(panel->layer_surface,
			ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_EXCLUSIVE);
	}
	wl_surface_commit(panel->surface);
}

static const struct wl_output_listener output_listener = {
	output_geometry, output_mode, output_done, output_scale, output_name, output_description};

// ---- registry ----

static void registry_global(void *, struct wl_registry *registry, uint32_t name,
	const char *interface, uint32_t version)
{
	if (strcmp(interface, wl_compositor_interface.name) == 0) {
		compositor = wl_registry_bind(registry, name, &wl_compositor_interface, 4);
	} else if (strcmp(interface, wl_shm_interface.name) == 0) {
		shm = wl_registry_bind(registry, name, &wl_shm_interface, 1);
	} else if (strcmp(interface, zwlr_layer_shell_v1_interface.name) == 0) {
		layer_shell = wl_registry_bind(registry, name, &zwlr_layer_shell_v1_interface, version < 4 ? version : 4);
	} else if (strcmp(interface, xdg_wm_base_interface.name) == 0) {
		wm_base = wl_registry_bind(registry, name, &xdg_wm_base_interface, 1);
	} else if (strcmp(interface, wl_output_interface.name) == 0 && version >= 4) {
		struct panel *panel = calloc(1, sizeof(*panel));
		if (panel == nullptr) {
			exit(1);
		}
		panel->global_name = name;
		panel->initial = !started;
		panel->output = wl_registry_bind(registry, name, &wl_output_interface, 4);
		snprintf(panel->name, sizeof(panel->name), "unnamed");
		panel->next = panels;
		panels = panel;
		wl_output_add_listener(panel->output, &output_listener, panel);
	}
}

static void registry_global_remove(void *, struct wl_registry *, uint32_t name)
{
	for (struct panel *panel = panels; panel != nullptr; panel = panel->next) {
		if (panel->global_name == name) {
			printf("removed %s\n", panel->name);
			panel_destroy(panel);
			return;
		}
	}
}

static const struct wl_registry_listener registry_listener = {registry_global, registry_global_remove};

static void ping(void *, struct xdg_wm_base *base, uint32_t serial)
{
	xdg_wm_base_pong(base, serial);
}

static const struct xdg_wm_base_listener wm_base_listener = {ping};

int main(int argc, char **argv)
{
	setvbuf(stdout, nullptr, _IOLBF, 0);
	for (int i = 1; i < argc; i++) {
		const char *arg = argv[i];
		const char *value = i + 1 < argc ? argv[i + 1] : "";
		if (strcmp(arg, "--layer") == 0) {
			opt_layer = strcmp(value, "background") == 0 ? ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND
				: strcmp(value, "bottom") == 0 ? ZWLR_LAYER_SHELL_V1_LAYER_BOTTOM
				: strcmp(value, "overlay") == 0 ? ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY
				: ZWLR_LAYER_SHELL_V1_LAYER_TOP;
			i++;
		} else if (strcmp(arg, "--exclusive") == 0) {
			opt_exclusive = atoi(value);
			i++;
		} else if (strcmp(arg, "--height") == 0) {
			opt_height = atoi(value);
			i++;
		} else if (strcmp(arg, "--anchor") == 0) {
			uint32_t sides = ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT | ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT;
			opt_anchor = strcmp(value, "bottom") == 0 ? sides | ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM
				: strcmp(value, "full") == 0 ? sides | ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP | ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM
				: sides | ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP;
			i++;
		} else if (strcmp(arg, "--color") == 0) {
			opt_color = 0xff000000u | (uint32_t)strtoul(value, nullptr, 16);
			i++;
		} else if (strcmp(arg, "--keyboard") == 0) {
			opt_keyboard = true;
		} else if (strcmp(arg, "--popup") == 0) {
			opt_popup = true;
		} else if (strcmp(arg, "--tooltip") == 0) {
			opt_popup = true;
			opt_flip = true;
		} else if (strcmp(arg, "--submenu") == 0) {
			opt_popup = true;
			opt_submenu = true;
		} else if (strcmp(arg, "--popup-all") == 0) {
			opt_popup = true;
			opt_popup_all = true;
		} else {
			fprintf(stderr, "usage: layer-client [--layer L] [--exclusive N] [--height H] [--anchor A] [--color RRGGBB] [--popup] [--submenu] [--tooltip] [--keyboard]\n");
			return 2;
		}
	}
	display = wl_display_connect(nullptr);
	if (display == nullptr) {
		fprintf(stderr, "layer-client: cannot connect to the compositor\n");
		return 1;
	}
	struct wl_registry *registry = wl_display_get_registry(display);
	wl_registry_add_listener(registry, &registry_listener, nullptr);
	wl_display_roundtrip(display);
	started = true;
	if (compositor == nullptr || shm == nullptr || layer_shell == nullptr) {
		fprintf(stderr, "layer-client: the compositor lacks wl_compositor, wl_shm or wlr-layer-shell\n");
		return 1;
	}
	if (wm_base != nullptr) {
		xdg_wm_base_add_listener(wm_base, &wm_base_listener, nullptr);
	}
	printf("ready\n");
	while (wl_display_dispatch(display) != -1) {
	}
	return 0;
}
