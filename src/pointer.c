// SPDX-License-Identifier: GPL-2.0-or-later
// Mice and touchpads (libinput settings) and the cursor theme and size.
// Keys of `set`: pointer.* for mice, touchpad.* for touchpads (natural_scroll, left_handed,
// accel_speed, accel_profile; touchpad.tap, touchpad.disable_while_typing) and
// cursor.theme, cursor.size. Nothing is configured until a key arrives: a device keeps what
// libinput gives it. A setting reaches the devices that exist and the ones that come later.
#include <errno.h>
#include <libinput.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <wlr/backend/libinput.h>
#include <wlr/util/log.h>

#include "config.h"
#include "server.h"

// Safeguards of the cursor, whatever the configuration says.
static constexpr int CURSOR_SIZE_MIN = 8;
static constexpr int CURSOR_SIZE_MAX = 128;

static void reset_libinput_config(struct libinput_config *config)
{
	config->natural_scroll = POINTER_UNSET;
	config->left_handed = POINTER_UNSET;
	config->tap = POINTER_UNSET;
	config->typing_pause = POINTER_UNSET;
	config->flat_profile = POINTER_UNSET;
	config->has_speed = false;
	config->speed = 0.0;
}

void pointer_config_init(struct server *server)
{
	struct pointer_config *pc = &server->pointer_config;
	reset_libinput_config(&pc->mouse);
	reset_libinput_config(&pc->touchpad);
	pc->cursor_theme[0] = '\0';
	pc->cursor_size = SAFE_CURSOR_PX;
}

static bool is_touchpad(struct libinput_device *handle)
{
	return libinput_device_config_tap_get_finger_count(handle) > 0;
}

static void apply_device(struct pointer_device *pointer)
{
	if (!wlr_input_device_is_libinput(pointer->device)) {
		return; // a virtual pointer
	}
	struct libinput_device *handle = wlr_libinput_get_device_handle(pointer->device);
	if (handle == nullptr) {
		return;
	}
	const struct pointer_config *pc = &pointer->server->pointer_config;
	bool touchpad = is_touchpad(handle);
	const struct libinput_config *lc = touchpad ? &pc->touchpad : &pc->mouse;
	// Every setter is checked in the sense that an unsupported one is only a debug line.
	if (lc->natural_scroll != POINTER_UNSET && libinput_device_config_scroll_has_natural_scroll(handle)) {
		libinput_device_config_scroll_set_natural_scroll_enabled(handle, lc->natural_scroll);
	}
	if (lc->left_handed != POINTER_UNSET && libinput_device_config_left_handed_is_available(handle)) {
		libinput_device_config_left_handed_set(handle, lc->left_handed);
	}
	if (lc->has_speed && libinput_device_config_accel_is_available(handle)) {
		libinput_device_config_accel_set_speed(handle, lc->speed);
	}
	if (lc->flat_profile != POINTER_UNSET && libinput_device_config_accel_is_available(handle)) {
		libinput_device_config_accel_set_profile(handle, lc->flat_profile
			? LIBINPUT_CONFIG_ACCEL_PROFILE_FLAT : LIBINPUT_CONFIG_ACCEL_PROFILE_ADAPTIVE);
	}
	if (touchpad) {
		if (lc->tap != POINTER_UNSET) {
			libinput_device_config_tap_set_enabled(handle, lc->tap
				? LIBINPUT_CONFIG_TAP_ENABLED : LIBINPUT_CONFIG_TAP_DISABLED);
		}
		if (lc->typing_pause != POINTER_UNSET && libinput_device_config_dwt_is_available(handle)) {
			libinput_device_config_dwt_set_enabled(handle, lc->typing_pause
				? LIBINPUT_CONFIG_DWT_ENABLED : LIBINPUT_CONFIG_DWT_DISABLED);
		}
	}
}

static void pointer_destroy(struct wl_listener *listener, void *data)
{
	(void)data;
	struct pointer_device *pointer = wl_container_of(listener, pointer, destroy);
	wl_list_remove(&pointer->destroy.link);
	wl_list_remove(&pointer->link);
	free(pointer);
}

void pointer_add(struct server *server, struct wlr_input_device *device)
{
	struct pointer_device *pointer = calloc(1, sizeof(*pointer));
	if (pointer == nullptr) {
		wlr_log(WLR_ERROR, "out of memory: pointer settings not applied");
		return;
	}
	pointer->server = server;
	pointer->device = device;
	pointer->destroy.notify = pointer_destroy;
	wl_signal_add(&device->events.destroy, &pointer->destroy);
	wl_list_insert(&server->pointers, &pointer->link);
	apply_device(pointer);
}

void pointer_finish(struct server *server)
{
	struct pointer_device *pointer, *tmp;
	wl_list_for_each_safe(pointer, tmp, &server->pointers, link) {
		wl_list_remove(&pointer->destroy.link);
		wl_list_remove(&pointer->link);
		free(pointer);
	}
}

static const char *parse_bool(const char *text, int *out)
{
	if (strcmp(text, "0") != 0 && strcmp(text, "1") != 0) {
		return "bad value, use 0 or 1";
	}
	*out = text[0] == '1';
	return nullptr;
}

static const char *parse_speed(const char *text, double *out)
{
	char *end = nullptr;
	errno = 0;
	double value = strtod(text, &end);
	if (text[0] == '\0' || errno != 0 || *end != '\0' || !isfinite(value) || value < -1.0 || value > 1.0) {
		return "speed is a number from -1 to 1";
	}
	*out = value;
	return nullptr;
}

static const char *set_libinput(struct libinput_config *lc, bool touchpad, const char *name, const char *value)
{
	if (strcmp(name, "natural_scroll") == 0) {
		return parse_bool(value, &lc->natural_scroll);
	} else if (strcmp(name, "left_handed") == 0) {
		return parse_bool(value, &lc->left_handed);
	} else if (strcmp(name, "accel_speed") == 0) {
		lc->has_speed = true;
		const char *reason = parse_speed(value, &lc->speed);
		lc->has_speed = reason == nullptr;
		return reason;
	} else if (strcmp(name, "accel_profile") == 0) {
		if (strcmp(value, "flat") != 0 && strcmp(value, "adaptive") != 0) {
			return "profile is flat or adaptive";
		}
		lc->flat_profile = value[0] == 'f';
		return nullptr;
	} else if (touchpad && strcmp(name, "tap") == 0) {
		return parse_bool(value, &lc->tap);
	} else if (touchpad && strcmp(name, "disable_while_typing") == 0) {
		return parse_bool(value, &lc->typing_pause);
	}
	return "unknown key";
}

// The theme name goes to the environment of the programs started later (XCURSOR_*), so a
// theme name must be a plain file name.
static bool theme_name_ok(const char *text)
{
	size_t length = strlen(text);
	if (length >= sizeof(((struct pointer_config *)nullptr)->cursor_theme)) {
		return false;
	}
	for (size_t i = 0; i < length; i++) {
		unsigned char c = (unsigned char)text[i];
		if (c < 0x20 || c == 0x7f || c == '/' || c == '\\') {
			return false;
		}
	}
	return strcmp(text, ".") != 0 && strcmp(text, "..") != 0;
}

static const char *apply_cursor(struct server *server)
{
	struct pointer_config *pc = &server->pointer_config;
	const char *theme = pc->cursor_theme[0] != '\0' ? pc->cursor_theme : nullptr;
	struct wlr_xcursor_manager *manager = wlr_xcursor_manager_create(theme, (uint32_t)pc->cursor_size);
	if (manager == nullptr) {
		return "cannot load the cursor theme";
	}
	struct wlr_xcursor_manager *old = server->cursor_mgr;
	server->cursor_mgr = manager;
	output_reload_cursor(server);
	wlr_cursor_set_xcursor(server->cursor, server->cursor_mgr, "default");
	if (old != nullptr) {
		wlr_xcursor_manager_destroy(old);
	}
	// Programs started from now on (and X11 ones) use the same theme.
	char size[16];
	snprintf(size, sizeof(size), "%d", pc->cursor_size);
	setenv("XCURSOR_SIZE", size, 1);
	if (theme != nullptr) {
		setenv("XCURSOR_THEME", theme, 1);
	} else {
		unsetenv("XCURSOR_THEME");
	}
	return nullptr;
}

const char *pointer_set(struct server *server, const char *key, const char *value)
{
	struct pointer_config *pc = &server->pointer_config;
	const char *reason;
	if (strncmp(key, "cursor.", strlen("cursor.")) == 0) {
		const char *name = key + strlen("cursor.");
		if (strcmp(name, "theme") == 0) {
			if (!theme_name_ok(value)) {
				return "bad value";
			}
			char old[sizeof(pc->cursor_theme)];
			memcpy(old, pc->cursor_theme, sizeof(old));
			memcpy(pc->cursor_theme, value, strlen(value) + 1);
			reason = apply_cursor(server);
			if (reason != nullptr) {
				memcpy(pc->cursor_theme, old, sizeof(old)); // the old theme stays
			}
			return reason;
		} else if (strcmp(name, "size") == 0) {
			char *end = nullptr;
			errno = 0;
			long size = strtol(value, &end, 10);
			if (value[0] == '\0' || errno != 0 || *end != '\0' || size < CURSOR_SIZE_MIN || size > CURSOR_SIZE_MAX) {
				return "value out of range";
			}
			int old = pc->cursor_size;
			pc->cursor_size = (int)size;
			reason = apply_cursor(server);
			if (reason != nullptr) {
				pc->cursor_size = old;
			}
			return reason;
		}
		return "unknown key";
	}
	bool touchpad = strncmp(key, "touchpad.", strlen("touchpad.")) == 0;
	const char *name = key + (touchpad ? strlen("touchpad.") : strlen("pointer."));
	reason = set_libinput(touchpad ? &pc->touchpad : &pc->mouse, touchpad, name, value);
	if (reason == nullptr) {
		struct pointer_device *pointer;
		wl_list_for_each(pointer, &server->pointers, link) {
			apply_device(pointer);
		}
	}
	return reason;
}
