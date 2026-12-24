// SPDX-License-Identifier: GPL-2.0-or-later
// Test client for the daily-session protocols (8.1.6). One xdg toplevel (it gets the keyboard
// when it maps) and one job; prints one line per event:
//   globals                     one line "global NAME" per interface the compositor offers
//   --copy TEXT                 sets the clipboard, then serves it:   "copied" / "sent"
//   --paste                     waits for a clipboard offer and reads it:  "pasted TEXT"
//   --primary-copy TEXT / --primary-paste     the same with the primary selection
//   --lock unlock|die|hold      locks the session and covers each output with a red surface:
//                               "locked", "lock-surface WxH", then unlocks / exits / waits
//   --idle MS                   "idled" / "resumed" for a notification after MS of inactivity
//   --inhibit                   a window that holds idle off: "inhibiting"
//   --power off|on              asks the first output to go off or on: "mode off|on"
//   --scale                     a window that prints "preferred_scale N" (120ths)
// usage: session-client globals | session-client JOB [ARG]
#define _GNU_SOURCE
#include <stdint.h>
#include <stdio.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#include <wayland-client.h>

#include "ext-idle-notify-v1-client-protocol.h"
#include "ext-session-lock-v1-client-protocol.h"
#include "fractional-scale-v1-client-protocol.h"
#include "idle-inhibit-unstable-v1-client-protocol.h"
#include "primary-selection-unstable-v1-client-protocol.h"
#include "wlr-output-power-management-unstable-v1-client-protocol.h"
#include "xdg-decoration-unstable-v1-client-protocol.h"
#include "xdg-shell-client-protocol.h"

enum job { JOB_NONE, JOB_COPY, JOB_PASTE, JOB_PRIMARY_COPY, JOB_PRIMARY_PASTE, JOB_LOCK, JOB_IDLE,
	JOB_INHIBIT, JOB_POWER, JOB_SCALE, JOB_MENU };

static struct wl_compositor *compositor;
static struct wl_shm *shm;
static struct xdg_wm_base *wm_base;
static struct wl_seat *seat;
static struct wl_data_device_manager *data_manager;
static struct zwp_primary_selection_device_manager_v1 *primary_manager;
static struct wl_output *output;
static struct zxdg_decoration_manager_v1 *decoration_manager;
static struct ext_session_lock_manager_v1 *lock_manager;
static struct ext_idle_notifier_v1 *idle_notifier;
static struct zwp_idle_inhibit_manager_v1 *inhibit_manager;
static struct zwlr_output_power_manager_v1 *power_manager;
static struct wp_fractional_scale_manager_v1 *scale_manager;
static bool list_globals;
static const char *job_arg = "";
static struct ext_session_lock_v1 *session_lock;

static enum job job;
static const char *text = "";
static struct wl_surface *surface;
static struct wl_data_device *data_device;
static struct zwp_primary_selection_device_v1 *primary_device;
static struct wl_data_source *data_source;
static struct zwp_primary_selection_source_v1 *primary_source;
static uint32_t enter_serial;
static bool done;
static bool did_job;
static bool configured;

static const char *const MIME = "text/plain;charset=utf-8";

// ---- reading what an offer holds ----

static struct wl_display *display;

static void read_offer(bool primary, void *offer)
{
	int fds[2];
	if (pipe(fds) != 0) {
		perror("pipe");
		exit(1);
	}
	if (primary) {
		zwp_primary_selection_offer_v1_receive(offer, MIME, fds[1]);
	} else {
		wl_data_offer_receive(offer, MIME, fds[1]);
	}
	close(fds[1]);
	wl_display_flush(display);
	char buffer[256];
	size_t used = 0;
	struct pollfd pfd = {.fd = fds[0], .events = POLLIN};
	// The compositor relays the request to the owner; give it a few seconds.
	for (int tries = 0; tries < 50; tries++) {
		if (poll(&pfd, 1, 100) > 0) {
			ssize_t n = read(fds[0], buffer + used, sizeof(buffer) - 1 - used);
			if (n <= 0) {
				break;
			}
			used += (size_t)n;
		}
	}
	close(fds[0]);
	buffer[used] = '\0';
	printf("pasted %s\n", buffer);
	done = true;
}

// ---- data offers (clipboard) ----

static void offer_offer(void *data, struct wl_data_offer *, const char *mime)
{
	bool *has = data;
	if (strcmp(mime, MIME) == 0) {
		*has = true;
	}
}
static void offer_source_actions(void *, struct wl_data_offer *, uint32_t) {}
static void offer_action(void *, struct wl_data_offer *, uint32_t) {}
static const struct wl_data_offer_listener offer_listener = {offer_offer, offer_source_actions, offer_action};

static void device_data_offer(void *, struct wl_data_device *, struct wl_data_offer *offer)
{
	bool *has = calloc(1, sizeof(*has));
	wl_data_offer_add_listener(offer, &offer_listener, has);
	wl_data_offer_set_user_data(offer, has);
}
static void device_enter(void *, struct wl_data_device *, uint32_t, struct wl_surface *, wl_fixed_t,
	wl_fixed_t, struct wl_data_offer *) {}
static void device_leave(void *, struct wl_data_device *) {}
static void device_motion(void *, struct wl_data_device *, uint32_t, wl_fixed_t, wl_fixed_t) {}
static void device_drop(void *, struct wl_data_device *) {}
static void device_selection(void *, struct wl_data_device *, struct wl_data_offer *offer)
{
	if (offer == nullptr || job != JOB_PASTE) {
		return;
	}
	bool *has = wl_data_offer_get_user_data(offer);
	if (has != nullptr && *has) {
		read_offer(false, offer);
	}
}
static const struct wl_data_device_listener device_listener = {device_data_offer, device_enter,
	device_leave, device_motion, device_drop, device_selection};

static void source_target(void *, struct wl_data_source *, const char *) {}
static void source_send(void *, struct wl_data_source *, const char *, int32_t fd)
{
	if (write(fd, text, strlen(text)) < 0) {
		perror("write");
	}
	close(fd);
	printf("sent\n");
}
static void source_cancelled(void *, struct wl_data_source *) { printf("cancelled\n"); done = true; }
static void source_dnd_drop_performed(void *, struct wl_data_source *) {}
static void source_dnd_finished(void *, struct wl_data_source *) {}
static void source_action(void *, struct wl_data_source *, uint32_t) {}
static const struct wl_data_source_listener source_listener = {source_target, source_send,
	source_cancelled, source_dnd_drop_performed, source_dnd_finished, source_action};

// ---- primary selection ----

static void poffer_offer(void *data, struct zwp_primary_selection_offer_v1 *, const char *mime)
{
	bool *has = data;
	if (strcmp(mime, MIME) == 0) {
		*has = true;
	}
}
static const struct zwp_primary_selection_offer_v1_listener poffer_listener = {poffer_offer};

static void pdevice_data_offer(void *, struct zwp_primary_selection_device_v1 *,
	struct zwp_primary_selection_offer_v1 *offer)
{
	bool *has = calloc(1, sizeof(*has));
	zwp_primary_selection_offer_v1_add_listener(offer, &poffer_listener, has);
	zwp_primary_selection_offer_v1_set_user_data(offer, has);
}
static void pdevice_selection(void *, struct zwp_primary_selection_device_v1 *,
	struct zwp_primary_selection_offer_v1 *offer)
{
	if (offer == nullptr || job != JOB_PRIMARY_PASTE) {
		return;
	}
	bool *has = zwp_primary_selection_offer_v1_get_user_data(offer);
	if (has != nullptr && *has) {
		read_offer(true, offer);
	}
}
static const struct zwp_primary_selection_device_v1_listener pdevice_listener = {pdevice_data_offer,
	pdevice_selection};

static void psource_send(void *, struct zwp_primary_selection_source_v1 *, const char *, int32_t fd)
{
	if (write(fd, text, strlen(text)) < 0) {
		perror("write");
	}
	close(fd);
	printf("sent\n");
}
static void psource_cancelled(void *, struct zwp_primary_selection_source_v1 *)
{
	printf("cancelled\n");
	done = true;
}
static const struct zwp_primary_selection_source_v1_listener psource_listener = {psource_send,
	psource_cancelled};

// ---- keyboard: the enter serial is what a selection request needs ----

static void open_menu(void);

static void do_job(void)
{
	if (did_job || enter_serial == 0) {
		return;
	}
	did_job = true;
	if (job == JOB_COPY) {
		data_source = wl_data_device_manager_create_data_source(data_manager);
		wl_data_source_add_listener(data_source, &source_listener, nullptr);
		wl_data_source_offer(data_source, MIME);
		wl_data_device_set_selection(data_device, data_source, enter_serial);
		printf("copied\n");
	} else if (job == JOB_PRIMARY_COPY) {
		primary_source = zwp_primary_selection_device_manager_v1_create_source(primary_manager);
		zwp_primary_selection_source_v1_add_listener(primary_source, &psource_listener, nullptr);
		zwp_primary_selection_source_v1_offer(primary_source, MIME);
		zwp_primary_selection_device_v1_set_selection(primary_device, primary_source, enter_serial);
		printf("copied\n");
	} else if (job == JOB_MENU) {
		open_menu();
	}
}

static void kb_keymap(void *, struct wl_keyboard *, uint32_t, int32_t fd, uint32_t) { close(fd); }
static void kb_enter(void *, struct wl_keyboard *, uint32_t serial, struct wl_surface *, struct wl_array *)
{
	enter_serial = serial;
	do_job();
}
static void kb_leave(void *, struct wl_keyboard *, uint32_t, struct wl_surface *) {}
static void kb_key(void *, struct wl_keyboard *, uint32_t, uint32_t, uint32_t, uint32_t state)
{
	// the locker of "--lock type" unlocks at the first key that reaches it
	if (job == JOB_LOCK && strcmp(job_arg, "type") == 0 && state == WL_KEYBOARD_KEY_STATE_PRESSED &&
	    !done) {
		printf("key\n");
		ext_session_lock_v1_unlock_and_destroy(session_lock);
		wl_display_roundtrip(display);
		printf("unlocked\n");
		done = true;
	}
}
static void kb_modifiers(void *, struct wl_keyboard *, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) {}
static void kb_repeat(void *, struct wl_keyboard *, int32_t, int32_t) {}
static const struct wl_keyboard_listener keyboard_listener = {kb_keymap, kb_enter, kb_leave, kb_key,
	kb_modifiers, kb_repeat};

static void seat_capabilities(void *, struct wl_seat *wl_seat, uint32_t caps)
{
	if ((caps & WL_SEAT_CAPABILITY_KEYBOARD) != 0) {
		wl_keyboard_add_listener(wl_seat_get_keyboard(wl_seat), &keyboard_listener, nullptr);
	}
}
static void seat_name(void *, struct wl_seat *, const char *) {}
static const struct wl_seat_listener seat_listener = {seat_capabilities, seat_name};

// ---- the window ----

static void wm_ping(void *, struct xdg_wm_base *base, uint32_t serial) { xdg_wm_base_pong(base, serial); }
static const struct xdg_wm_base_listener wm_base_listener = {wm_ping};

static void attach_buffer(struct wl_surface *target, int w, int h, uint32_t color)
{
	size_t size = (size_t)w * (size_t)h * 4;
	int fd = memfd_create("session-client", MFD_CLOEXEC);
	if (fd < 0 || ftruncate(fd, (off_t)size) != 0) {
		perror("memfd");
		exit(1);
	}
	uint32_t *pixels = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (pixels == MAP_FAILED) {
		perror("mmap");
		exit(1);
	}
	for (size_t i = 0; i < (size_t)w * (size_t)h; i++) {
		pixels[i] = color;
	}
	munmap(pixels, size);
	struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, (int32_t)size);
	struct wl_buffer *buffer = wl_shm_pool_create_buffer(pool, 0, w, h, w * 4, WL_SHM_FORMAT_ARGB8888);
	wl_shm_pool_destroy(pool);
	close(fd);
	wl_surface_attach(target, buffer, 0, 0);
	wl_surface_commit(target);
}

static void xdg_configure(void *, struct xdg_surface *xdg_surface, uint32_t serial)
{
	xdg_surface_ack_configure(xdg_surface, serial);
	if (!configured) {
		configured = true;
		attach_buffer(surface, 300, 200, 0xff2060c0);
	}
}
static const struct xdg_surface_listener xdg_surface_listener = {xdg_configure};
static void top_configure(void *, struct xdg_toplevel *, int32_t, int32_t, struct wl_array *) {}
static void top_close(void *, struct xdg_toplevel *) { done = true; }
static void top_bounds(void *, struct xdg_toplevel *, int32_t, int32_t) {}
static void top_caps(void *, struct xdg_toplevel *, struct wl_array *) {}
static const struct xdg_toplevel_listener toplevel_listener = {top_configure, top_close, top_bounds, top_caps};

// ---- a menu: a popup of the window that grabs the seat ----

static struct xdg_surface *window_xdg;

static void menu_surface_configure(void *data, struct xdg_surface *xdg_surface, uint32_t serial)
{
	xdg_surface_ack_configure(xdg_surface, serial);
	attach_buffer(data, 100, 80, 0xff20c060);
	printf("menu\n");
}
static const struct xdg_surface_listener menu_surface_listener = {menu_surface_configure};
static void menu_configure(void *, struct xdg_popup *, int32_t, int32_t, int32_t, int32_t) {}
static void menu_done(void *, struct xdg_popup *) { printf("menu-done\n"); }
static void menu_repositioned(void *, struct xdg_popup *, uint32_t) {}
static const struct xdg_popup_listener menu_listener = {menu_configure, menu_done, menu_repositioned};

static void open_menu(void)
{
	struct wl_surface *menu_wl = wl_compositor_create_surface(compositor);
	struct xdg_surface *menu_xdg = xdg_wm_base_get_xdg_surface(wm_base, menu_wl);
	xdg_surface_add_listener(menu_xdg, &menu_surface_listener, menu_wl);
	struct xdg_positioner *positioner = xdg_wm_base_create_positioner(wm_base);
	xdg_positioner_set_size(positioner, 100, 80);
	xdg_positioner_set_anchor_rect(positioner, 0, 0, 1, 1);
	struct xdg_popup *menu = xdg_surface_get_popup(menu_xdg, window_xdg, positioner);
	xdg_positioner_destroy(positioner);
	xdg_popup_add_listener(menu, &menu_listener, nullptr);
	xdg_popup_grab(menu, seat, enter_serial);
	wl_surface_commit(menu_wl);
}

// ---- lock ----

static void lock_surface_configure(void *data, struct ext_session_lock_surface_v1 *lock_surface,
	uint32_t serial, uint32_t width, uint32_t height)
{
	ext_session_lock_surface_v1_ack_configure(lock_surface, serial);
	attach_buffer(data, (int)width, (int)height, 0xffcc0000);
	printf("lock-surface %ux%u\n", width, height);
}
static const struct ext_session_lock_surface_v1_listener lock_surface_listener = {lock_surface_configure};

static void lock_locked(void *, struct ext_session_lock_v1 *lock)
{
	printf("locked\n");
	if (strcmp(job_arg, "die") == 0) {
		wl_display_flush(display);
		_exit(0); // without unlocking: the session must stay locked
	}
	if (strcmp(job_arg, "unlock") == 0) {
		ext_session_lock_v1_unlock_and_destroy(lock);
		wl_display_roundtrip(display);
		printf("unlocked\n");
		done = true;
	}
}
static void lock_finished(void *, struct ext_session_lock_v1 *)
{
	printf("finished\n"); // refused: the session is already locked
	done = true;
}
static const struct ext_session_lock_v1_listener lock_listener = {lock_locked, lock_finished};

// ---- idle, power, scale ----

static void idle_idled(void *, struct ext_idle_notification_v1 *) { printf("idled\n"); }
static void idle_resumed(void *, struct ext_idle_notification_v1 *) { printf("resumed\n"); }
static const struct ext_idle_notification_v1_listener idle_listener = {idle_idled, idle_resumed};

static void power_mode(void *, struct zwlr_output_power_v1 *, uint32_t mode)
{
	printf("mode %s\n", mode == ZWLR_OUTPUT_POWER_V1_MODE_ON ? "on" : "off");
}
static void power_failed(void *, struct zwlr_output_power_v1 *) { printf("failed\n"); }
static const struct zwlr_output_power_v1_listener power_listener = {power_mode, power_failed};

static void scale_preferred(void *, struct wp_fractional_scale_v1 *, uint32_t scale)
{
	printf("preferred_scale %u\n", scale);
}
static const struct wp_fractional_scale_v1_listener scale_listener = {scale_preferred};

static void registry_global(void *, struct wl_registry *registry, uint32_t name, const char *interface,
	uint32_t version)
{
	if (list_globals) {
		printf("global %s\n", interface);
	}
	if (strcmp(interface, wl_output_interface.name) == 0 && output == nullptr) {
		output = wl_registry_bind(registry, name, &wl_output_interface, 1);
	} else if (strcmp(interface, zxdg_decoration_manager_v1_interface.name) == 0) {
		decoration_manager = wl_registry_bind(registry, name, &zxdg_decoration_manager_v1_interface, 1);
	} else if (strcmp(interface, ext_session_lock_manager_v1_interface.name) == 0) {
		lock_manager = wl_registry_bind(registry, name, &ext_session_lock_manager_v1_interface, 1);
	} else if (strcmp(interface, ext_idle_notifier_v1_interface.name) == 0) {
		idle_notifier = wl_registry_bind(registry, name, &ext_idle_notifier_v1_interface, 1);
	} else if (strcmp(interface, zwp_idle_inhibit_manager_v1_interface.name) == 0) {
		inhibit_manager = wl_registry_bind(registry, name, &zwp_idle_inhibit_manager_v1_interface, 1);
	} else if (strcmp(interface, zwlr_output_power_manager_v1_interface.name) == 0) {
		power_manager = wl_registry_bind(registry, name, &zwlr_output_power_manager_v1_interface, 1);
	} else if (strcmp(interface, wp_fractional_scale_manager_v1_interface.name) == 0) {
		scale_manager = wl_registry_bind(registry, name, &wp_fractional_scale_manager_v1_interface, 1);
	} else if (strcmp(interface, wl_compositor_interface.name) == 0) {
		compositor = wl_registry_bind(registry, name, &wl_compositor_interface, 4);
	} else if (strcmp(interface, wl_shm_interface.name) == 0) {
		shm = wl_registry_bind(registry, name, &wl_shm_interface, 1);
	} else if (strcmp(interface, xdg_wm_base_interface.name) == 0) {
		wm_base = wl_registry_bind(registry, name, &xdg_wm_base_interface, 1);
	} else if (strcmp(interface, wl_seat_interface.name) == 0) {
		seat = wl_registry_bind(registry, name, &wl_seat_interface, 3);
	} else if (strcmp(interface, wl_data_device_manager_interface.name) == 0) {
		data_manager = wl_registry_bind(registry, name, &wl_data_device_manager_interface, 3);
	} else if (strcmp(interface, zwp_primary_selection_device_manager_v1_interface.name) == 0) {
		primary_manager = wl_registry_bind(registry, name,
			&zwp_primary_selection_device_manager_v1_interface, 1);
	}
	(void)version;
}
static void registry_global_remove(void *, struct wl_registry *, uint32_t) {}
static const struct wl_registry_listener registry_listener = {registry_global, registry_global_remove};

int main(int argc, char **argv)
{
	setvbuf(stdout, nullptr, _IOLBF, 0);
	if (argc >= 2 && strcmp(argv[1], "globals") == 0) {
		list_globals = true;
	} else if (argc >= 2 && strcmp(argv[1], "--copy") == 0 && argc == 3) {
		job = JOB_COPY;
		text = argv[2];
	} else if (argc >= 2 && strcmp(argv[1], "--primary-copy") == 0 && argc == 3) {
		job = JOB_PRIMARY_COPY;
		text = argv[2];
	} else if (argc == 2 && strcmp(argv[1], "--paste") == 0) {
		job = JOB_PASTE;
	} else if (argc == 2 && strcmp(argv[1], "--primary-paste") == 0) {
		job = JOB_PRIMARY_PASTE;
	} else if (argc == 3 && strcmp(argv[1], "--lock") == 0) {
		job = JOB_LOCK;
		job_arg = argv[2];
	} else if (argc == 3 && strcmp(argv[1], "--idle") == 0) {
		job = JOB_IDLE;
		job_arg = argv[2];
	} else if (argc == 2 && strcmp(argv[1], "--inhibit") == 0) {
		job = JOB_INHIBIT;
	} else if (argc == 3 && strcmp(argv[1], "--power") == 0) {
		job = JOB_POWER;
		job_arg = argv[2];
	} else if (argc == 2 && strcmp(argv[1], "--menu") == 0) {
		job = JOB_MENU;
	} else if (argc == 2 && strcmp(argv[1], "--scale") == 0) {
		job = JOB_SCALE;
	} else {
		fprintf(stderr, "usage: session-client globals | --copy TEXT | --paste | --primary-copy TEXT |"
			" --primary-paste | --lock unlock|die|hold|type | --idle MS | --inhibit | --power off|on | --menu | --scale\n");
		return 2;
	}
	display = wl_display_connect(nullptr);
	if (display == nullptr) {
		fprintf(stderr, "session-client: cannot connect to the compositor\n");
		return 1;
	}
	struct wl_registry *registry = wl_display_get_registry(display);
	wl_registry_add_listener(registry, &registry_listener, nullptr);
	wl_display_roundtrip(display);
	if (list_globals) {
		return 0;
	}
	if (compositor == nullptr || shm == nullptr || wm_base == nullptr || seat == nullptr ||
	    data_manager == nullptr) {
		fprintf(stderr, "session-client: a needed global is missing\n");
		return 1;
	}
	if (job == JOB_LOCK) {
		if (lock_manager == nullptr || output == nullptr) {
			fprintf(stderr, "session-client: no session lock or no output\n");
			return 1;
		}
		wl_seat_add_listener(seat, &seat_listener, nullptr);
		session_lock = ext_session_lock_manager_v1_lock(lock_manager);
		ext_session_lock_v1_add_listener(session_lock, &lock_listener, nullptr);
		struct wl_surface *lock_surface_wl = wl_compositor_create_surface(compositor);
		struct ext_session_lock_surface_v1 *lock_surface =
			ext_session_lock_v1_get_lock_surface(session_lock, lock_surface_wl, output);
		ext_session_lock_surface_v1_add_listener(lock_surface, &lock_surface_listener, lock_surface_wl);
		printf("ready\n");
		while (!done && wl_display_dispatch(display) != -1) {
		}
		return 0;
	}
	if (job == JOB_IDLE) {
		if (idle_notifier == nullptr) {
			return 1;
		}
		ext_idle_notification_v1_add_listener(ext_idle_notifier_v1_get_idle_notification(idle_notifier,
			(uint32_t)atoi(job_arg), seat), &idle_listener, nullptr);
		printf("ready\n");
		while (wl_display_dispatch(display) != -1) {
		}
		return 0;
	}
	if (job == JOB_POWER) {
		if (power_manager == nullptr || output == nullptr) {
			return 1;
		}
		struct zwlr_output_power_v1 *power = zwlr_output_power_manager_v1_get_output_power(power_manager, output);
		zwlr_output_power_v1_add_listener(power, &power_listener, nullptr);
		zwlr_output_power_v1_set_mode(power, strcmp(job_arg, "on") == 0 ? ZWLR_OUTPUT_POWER_V1_MODE_ON
			: ZWLR_OUTPUT_POWER_V1_MODE_OFF);
		wl_display_roundtrip(display);
		wl_display_roundtrip(display);
		return 0;
	}
	bool wants_primary = job == JOB_PRIMARY_COPY || job == JOB_PRIMARY_PASTE;
	if (wants_primary && primary_manager == nullptr) {
		fprintf(stderr, "session-client: no primary selection\n");
		return 1;
	}
	xdg_wm_base_add_listener(wm_base, &wm_base_listener, nullptr);
	wl_seat_add_listener(seat, &seat_listener, nullptr);
	data_device = wl_data_device_manager_get_data_device(data_manager, seat);
	wl_data_device_add_listener(data_device, &device_listener, nullptr);
	if (primary_manager != nullptr) {
		primary_device = zwp_primary_selection_device_manager_v1_get_device(primary_manager, seat);
		zwp_primary_selection_device_v1_add_listener(primary_device, &pdevice_listener, nullptr);
	}
	surface = wl_compositor_create_surface(compositor);
	struct xdg_surface *xdg_surface = xdg_wm_base_get_xdg_surface(wm_base, surface);
	xdg_surface_add_listener(xdg_surface, &xdg_surface_listener, nullptr);
	window_xdg = xdg_surface;
	struct xdg_toplevel *toplevel = xdg_surface_get_toplevel(xdg_surface);
	xdg_toplevel_add_listener(toplevel, &toplevel_listener, nullptr);
	xdg_toplevel_set_title(toplevel, "session-client");
	xdg_toplevel_set_app_id(toplevel, "session-client");
	if (decoration_manager != nullptr) { // a frame of the compositor, so that its scale can be tested
		zxdg_toplevel_decoration_v1_set_mode(
			zxdg_decoration_manager_v1_get_toplevel_decoration(decoration_manager, toplevel),
			ZXDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE);
	}
	if (job == JOB_INHIBIT && inhibit_manager != nullptr) {
		zwp_idle_inhibit_manager_v1_create_inhibitor(inhibit_manager, surface);
		printf("inhibiting\n");
	}
	if (job == JOB_SCALE && scale_manager != nullptr) {
		wp_fractional_scale_v1_add_listener(wp_fractional_scale_manager_v1_get_fractional_scale(
			scale_manager, surface), &scale_listener, nullptr);
	}
	wl_surface_commit(surface);
	printf("ready\n");
	while (!done && wl_display_dispatch(display) != -1) {
	}
	return 0;
}
