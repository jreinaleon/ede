// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * ede-output-power: turn outputs off and on (wlr-output-power-management-unstable-v1).
 *
 * Usage: ede-output-power --off|--on [OUTPUT]   OUTPUT is a name such as eDP-1 or *, the default
 *        ede-output-power --list                names of the outputs and their state
 *
 * What wlopm did for ede-idle, with no extra package: the EDE compositor and wlroots
 * compositors offer the protocol. Part of Equinox Desktop Environment (EDE). GPL-2+.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libintl.h>
#include <locale.h>

#define _(s) gettext(s)
#include <wayland-client.h>

#include "wlr-output-power-management-unstable-v1-client-protocol.h"

#define MAX_OUTPUTS 16

struct output {
	struct wl_output *wl_output;
	struct zwlr_output_power_v1 *power;
	char *name;
	int mode; // -1 until the compositor says
	int failed;
};

static struct zwlr_output_power_manager_v1 *manager;
static struct output outputs[MAX_OUTPUTS];
static int n_outputs;

static void output_geometry(void *d, struct wl_output *o, int32_t x, int32_t y, int32_t pw, int32_t ph,
                            int32_t sp, const char *make, const char *model, int32_t transform)
{ (void)d; (void)o; (void)x; (void)y; (void)pw; (void)ph; (void)sp; (void)make; (void)model; (void)transform; }
static void output_mode(void *d, struct wl_output *o, uint32_t f, int32_t w, int32_t h, int32_t r)
{ (void)d; (void)o; (void)f; (void)w; (void)h; (void)r; }
static void output_done(void *d, struct wl_output *o) { (void)d; (void)o; }
static void output_scale(void *d, struct wl_output *o, int32_t f) { (void)d; (void)o; (void)f; }
static void output_description(void *d, struct wl_output *o, const char *t) { (void)d; (void)o; (void)t; }
static void output_name(void *data, struct wl_output *wl_output, const char *name)
{
	(void)wl_output;
	struct output *output = data;
	free(output->name);
	output->name = strdup(name);
}
static const struct wl_output_listener output_listener = {
	.geometry = output_geometry, .mode = output_mode, .done = output_done,
	.scale = output_scale, .name = output_name, .description = output_description,
};

static void power_mode(void *data, struct zwlr_output_power_v1 *power, uint32_t mode)
{
	(void)power;
	((struct output *)data)->mode = (int)mode;
}
static void power_failed(void *data, struct zwlr_output_power_v1 *power)
{
	(void)power;
	((struct output *)data)->failed = 1;
}
static const struct zwlr_output_power_v1_listener power_listener = {
	.mode = power_mode, .failed = power_failed,
};

static void registry_global(void *data, struct wl_registry *registry, uint32_t name,
                            const char *interface, uint32_t version)
{
	(void)data;
	if (strcmp(interface, wl_output_interface.name) == 0 && n_outputs < MAX_OUTPUTS && version >= 4) {
		struct output *output = &outputs[n_outputs++];
		output->mode = -1;
		output->wl_output = wl_registry_bind(registry, name, &wl_output_interface, 4);
		wl_output_add_listener(output->wl_output, &output_listener, output);
	} else if (strcmp(interface, zwlr_output_power_manager_v1_interface.name) == 0) {
		manager = wl_registry_bind(registry, name, &zwlr_output_power_manager_v1_interface, 1);
	}
}
static void registry_remove(void *data, struct wl_registry *registry, uint32_t name)
{ (void)data; (void)registry; (void)name; }
static const struct wl_registry_listener registry_listener = {
	.global = registry_global, .global_remove = registry_remove,
};

#ifndef EDE_PROGRAM_VERSION
# define EDE_PROGRAM_VERSION "unknown"
#endif

int main(int argc, char **argv)
{
	setlocale(LC_MESSAGES, "");
	bindtextdomain("ede-output-power", EDE_LOCALEDIR);
	bind_textdomain_codeset("ede-output-power", "UTF-8");
	textdomain("ede-output-power");

	if (argc > 1 && strcmp(argv[1], "--version") == 0) {
		puts("ede-output-power " EDE_PROGRAM_VERSION);
		return 0;
	}
	int want = -1; // 0 off, 1 on
	int list = 0;
	const char *target = "*";
	for (int i = 1; i < argc; i++) {
		if (strcmp(argv[i], "--off") == 0) {
			want = 0;
		} else if (strcmp(argv[i], "--on") == 0) {
			want = 1;
		} else if (strcmp(argv[i], "--list") == 0) {
			list = 1;
		} else if (argv[i][0] != '-') {
			target = argv[i];
		} else {
			fprintf(stderr, _("usage: ede-output-power --off|--on [OUTPUT|*] | --list\n"));
			return 2;
		}
	}
	if (want < 0 && !list) {
		fprintf(stderr, _("usage: ede-output-power --off|--on [OUTPUT|*] | --list\n"));
		return 2;
	}

	struct wl_display *display = wl_display_connect(nullptr);
	if (display == nullptr) {
		fprintf(stderr, _("ede-output-power: cannot connect to the Wayland display\n"));
		return 1;
	}
	struct wl_registry *registry = wl_display_get_registry(display);
	wl_registry_add_listener(registry, &registry_listener, nullptr);
	wl_display_roundtrip(display); // globals
	wl_display_roundtrip(display); // output names
	if (manager == nullptr) {
		fprintf(stderr, _("ede-output-power: the compositor has no output power management\n"));
		return 1;
	}

	for (int i = 0; i < n_outputs; i++) {
		outputs[i].power = zwlr_output_power_manager_v1_get_output_power(manager, outputs[i].wl_output);
		zwlr_output_power_v1_add_listener(outputs[i].power, &power_listener, &outputs[i]);
	}
	wl_display_roundtrip(display); // current modes

	int matched = 0, status = 0;
	for (int i = 0; i < n_outputs; i++) {
		struct output *output = &outputs[i];
		const char *name = output->name != nullptr ? output->name : "?";
		if (list) {
			printf("%s %s\n", name, output->failed ? "unsupported" : output->mode == 0 ? "off" : "on");
		} else if (strcmp(target, "*") == 0 || strcmp(target, name) == 0) {
			matched++;
			if (output->failed) {
				fprintf(stderr, _("ede-output-power: %s cannot be controlled\n"), name);
				status = 1;
			} else {
				zwlr_output_power_v1_set_mode(output->power, want ? ZWLR_OUTPUT_POWER_V1_MODE_ON
				                                                  : ZWLR_OUTPUT_POWER_V1_MODE_OFF);
			}
		}
	}
	if (!list && matched == 0) {
		fprintf(stderr, _("ede-output-power: no output '%s'\n"), target);
		status = 1;
	}
	if (wl_display_roundtrip(display) < 0) {
		fprintf(stderr, _("ede-output-power: the compositor refused the request\n"));
		status = 1;
	}
	for (int i = 0; i < n_outputs; i++) {
		if (!list && outputs[i].power != nullptr && outputs[i].failed) {
			status = 1;
		}
		free(outputs[i].name);
	}
	wl_display_disconnect(display);
	return status;
}
