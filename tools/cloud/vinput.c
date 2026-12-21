/*
 * vinput: a persistent virtual pointer and keyboard for testing EDE in a headless compositor.
 *
 * Reads commands, one per line, from a FIFO (reopened at each EOF, so several writers can
 * follow each other):
 *   move X Y          absolute pointer position on the output
 *   click [right|middle]
 *   dclick            double click with the left button
 *   press | release   left button down / up (move between them to drag)
 *   wheel N           N steps of the vertical wheel (negative: up)
 *   keydown NAME, keyup NAME   press or release only
 *   key NAME          a keysym name: Return, Escape, F2, Down, BackSpace, a...
 *   type TEXT         ASCII text, with Shift where the layout needs it
 *
 * Usage: vinput FIFO [WIDTH HEIGHT]   (output size, default 1280 720: labwc headless)
 * Needs zwlr_virtual_pointer_manager_v1 and zwp_virtual_keyboard_manager_v1 (labwc has both).
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <sys/mman.h>
#include <linux/input-event-codes.h>
#include <wayland-client.h>
#include <xkbcommon/xkbcommon.h>
#include "wlr-virtual-pointer-unstable-v1-client-protocol.h"
#include "virtual-keyboard-unstable-v1-client-protocol.h"

static struct wl_display *dpy;
static struct wl_seat *seat;
static struct zwlr_virtual_pointer_manager_v1 *pm;
static struct zwp_virtual_keyboard_manager_v1 *km;
static struct zwlr_virtual_pointer_v1 *ptr;
static struct zwp_virtual_keyboard_v1 *kbd;
static struct xkb_keymap *keymap;
static int out_w = 1280, out_h = 720;

static void reg_global(void *d, struct wl_registry *r, uint32_t name, const char *iface, uint32_t v) {
	(void)d; (void)v;
	if(!strcmp(iface, wl_seat_interface.name))
		seat = wl_registry_bind(r, name, &wl_seat_interface, 1);
	else if(!strcmp(iface, zwlr_virtual_pointer_manager_v1_interface.name))
		pm = wl_registry_bind(r, name, &zwlr_virtual_pointer_manager_v1_interface, 1);
	else if(!strcmp(iface, zwp_virtual_keyboard_manager_v1_interface.name))
		km = wl_registry_bind(r, name, &zwp_virtual_keyboard_manager_v1_interface, 1);
}
static void reg_remove(void *d, struct wl_registry *r, uint32_t n) { (void)d; (void)r; (void)n; }
static const struct wl_registry_listener registry_listener = { reg_global, reg_remove };

static uint32_t now_ms(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (uint32_t)(t.tv_sec * 1000 + t.tv_nsec / 1000000);
}

static void sync_out(void) {
	wl_display_flush(dpy);
	wl_display_roundtrip(dpy);
}

static void button(uint32_t b, int pressed) {
	zwlr_virtual_pointer_v1_button(ptr, now_ms(), b, pressed);
	zwlr_virtual_pointer_v1_frame(ptr);
	sync_out();
}

static void key_raw(uint32_t code, int pressed) {
	zwp_virtual_keyboard_v1_key(kbd, now_ms(), code, pressed);
	sync_out();
}

static void set_shift(int on) {
	/* Shift is mod index 0 in the default keymap */
	zwp_virtual_keyboard_v1_modifiers(kbd, on ? 1 : 0, 0, 0, 0);
	sync_out();
}

/* evdev code and level (0 plain, 1 Shift) that produce a keysym in the keymap */
static int find_key(xkb_keysym_t sym, int *shift) {
	xkb_keycode_t min = xkb_keymap_min_keycode(keymap), max = xkb_keymap_max_keycode(keymap);
	for(int level = 0; level < 2; level++) {
		for(xkb_keycode_t kc = min; kc <= max; kc++) {
			const xkb_keysym_t *syms;
			int n = xkb_keymap_key_get_syms_by_level(keymap, kc, 0, level, &syms);
			if(n > 0 && syms[0] == sym) {
				*shift = level;
				return (int)kc - 8;
			}
		}
	}
	return -1;
}

static void press_sym(xkb_keysym_t sym) {
	int shift = 0, code = find_key(sym, &shift);
	if(code < 0) {
		fprintf(stderr, "vinput: no key for keysym 0x%x\n", sym);
		return;
	}
	if(shift) set_shift(1);
	key_raw((uint32_t)code, 1);
	usleep(20000);
	key_raw((uint32_t)code, 0);
	if(shift) set_shift(0);
	usleep(20000);
}

static void run(const char *line) {
	int x, y;
	if(sscanf(line, "move %d %d", &x, &y) == 2) {
		zwlr_virtual_pointer_v1_motion_absolute(ptr, now_ms(), (uint32_t)x, (uint32_t)y, (uint32_t)out_w, (uint32_t)out_h);
		zwlr_virtual_pointer_v1_frame(ptr);
		sync_out();
	} else if(!strncmp(line, "click", 5)) {
		uint32_t b = strstr(line, "right") ? BTN_RIGHT : strstr(line, "middle") ? BTN_MIDDLE : BTN_LEFT;
		button(b, 1);
		usleep(30000);
		button(b, 0);
	} else if(!strcmp(line, "dclick")) {
		button(BTN_LEFT, 1); usleep(20000); button(BTN_LEFT, 0);
		usleep(60000);
		button(BTN_LEFT, 1); usleep(20000); button(BTN_LEFT, 0);
	} else if(!strcmp(line, "press")) {
		button(BTN_LEFT, 1);
	} else if(!strcmp(line, "release")) {
		button(BTN_LEFT, 0);
	} else if(sscanf(line, "wheel %d", &x) == 1) {
		zwlr_virtual_pointer_v1_axis_source(ptr, 0);
		zwlr_virtual_pointer_v1_axis_discrete(ptr, now_ms(), 0, wl_fixed_from_int(15 * x), x);
		zwlr_virtual_pointer_v1_frame(ptr);
		sync_out();
	} else if(!strncmp(line, "keydown ", 8) || !strncmp(line, "keyup ", 6)) {
		/* to hold a key while others are pressed; no modifier state is sent */
		int down = line[3] == 'd', shift = 0;
		xkb_keysym_t sym = xkb_keysym_from_name(line + (down ? 8 : 6), XKB_KEYSYM_NO_FLAGS);
		int code = sym == XKB_KEY_NoSymbol ? -1 : find_key(sym, &shift);
		if(code < 0) fprintf(stderr, "vinput: unknown key in '%s'\n", line);
		else key_raw((uint32_t)code, down);
	} else if(!strncmp(line, "key ", 4)) {
		xkb_keysym_t sym = xkb_keysym_from_name(line + 4, XKB_KEYSYM_NO_FLAGS);
		if(sym == XKB_KEY_NoSymbol) fprintf(stderr, "vinput: unknown key '%s'\n", line + 4);
		else press_sym(sym);
	} else if(!strncmp(line, "type ", 5)) {
		for(const char *p = line + 5; *p; p++)
			press_sym(xkb_utf32_to_keysym((unsigned char)*p));
	} else if(*line) {
		fprintf(stderr, "vinput: unknown command '%s'\n", line);
		return;
	}
	printf("done: %s\n", line);
	fflush(stdout);
}

int main(int argc, char **argv) {
	if(argc != 2 && argc != 4) {
		fprintf(stderr, "usage: %s FIFO [WIDTH HEIGHT]\n", argv[0]);
		return 1;
	}
	if(argc == 4) {
		out_w = atoi(argv[2]);
		out_h = atoi(argv[3]);
	}

	dpy = wl_display_connect(NULL);
	if(!dpy) {
		fprintf(stderr, "vinput: cannot connect to the Wayland display\n");
		return 1;
	}
	struct wl_registry *reg = wl_display_get_registry(dpy);
	wl_registry_add_listener(reg, &registry_listener, NULL);
	wl_display_roundtrip(dpy);
	if(!seat || !pm || !km) {
		fprintf(stderr, "vinput: the compositor lacks virtual pointer or keyboard\n");
		return 1;
	}

	ptr = zwlr_virtual_pointer_manager_v1_create_virtual_pointer(pm, seat);
	kbd = zwp_virtual_keyboard_manager_v1_create_virtual_keyboard(km, seat);

	/* default keymap (us); the same one is used to find the keys */
	struct xkb_context *ctx = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
	struct xkb_rule_names names = { 0 };
	keymap = xkb_keymap_new_from_names(ctx, &names, XKB_KEYMAP_COMPILE_NO_FLAGS);
	char *km_str = xkb_keymap_get_as_string(keymap, XKB_KEYMAP_FORMAT_TEXT_V1);
	size_t len = strlen(km_str) + 1;
	int fd = memfd_create("vinput-keymap", 0);
	if(fd < 0 || write(fd, km_str, len) != (ssize_t)len) {
		fprintf(stderr, "vinput: cannot pass the keymap\n");
		return 1;
	}
	zwp_virtual_keyboard_v1_keymap(kbd, WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1, fd, (uint32_t)len);
	sync_out();

	char line[512];
	for(;;) {
		FILE *f = fopen(argv[1], "r");
		if(!f) {
			perror(argv[1]);
			return 1;
		}
		while(fgets(line, sizeof line, f)) {
			line[strcspn(line, "\n")] = 0;
			run(line);
		}
		fclose(f);
	}
}
