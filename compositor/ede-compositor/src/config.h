// SPDX-License-Identifier: GPL-2.0-or-later
// What the configuration (sent through the IPC) changes: keyboard settings and the
// key and mouse bindings. Only safeguards are in the code; everything else arrives here.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include <xkbcommon/xkbcommon.h>

#include "ipc_parse.h"

struct server;

constexpr int MAX_BINDINGS = 128;
constexpr int MAX_VT = 12;
constexpr int WORKSPACE_COUNT = 4; // the most there can be; workspace.count says how many

enum action {
	ACTION_SWITCH_VT,     // key; arg: console number
	ACTION_EXIT,          // key
	ACTION_EXEC,          // key; arg: program and arguments (no shell)
	ACTION_LAYER_MENU,    // key; arg: layer surface namespace, then the program that opens its menu
	ACTION_CLOSE_WINDOW,    // key: ask the window with the keyboard to close
	ACTION_MAXIMIZE_WINDOW, // key: maximize it or bring it back
	ACTION_MINIMIZE_WINDOW, // key
	ACTION_RESTORE_WINDOW,  // key: the last minimized window comes back
	ACTION_WORKSPACE,         // key; arg: workspace number (1 to WORKSPACE_COUNT)
	ACTION_NEXT_WORKSPACE,    // key
	ACTION_PREV_WORKSPACE,    // key
	ACTION_MOVE_TO_WORKSPACE, // key; arg: workspace number: the window with the keyboard goes there
	ACTION_CYCLE_WINDOW,      // key: the window least recently used comes to the front
	ACTION_TOGGLE_STICKY_KEYS, // key
	ACTION_TOGGLE_SLOW_KEYS,   // key
	ACTION_TOGGLE_BOUNCE_KEYS, // key
	ACTION_TOGGLE_MOUSE_KEYS,  // key
	ACTION_ZOOM_IN,            // key: the magnifier
	ACTION_ZOOM_OUT,           // key
	ACTION_ZOOM_RESET,         // key
	ACTION_CYCLE_PANELS,         // key
	ACTION_MOVE_WINDOW,   // mouse button
	ACTION_RESIZE_WINDOW, // mouse button
};

struct binding {
	bool used;
	uint32_t modifiers;  // WLR_MODIFIER_* of CTRL, ALT, SHIFT, LOGO
	xkb_keysym_t sym;    // key bindings (lower case, VT keys as F keys)
	uint32_t button;     // mouse bindings: BTN_*; 0 for a key binding
	enum action action;
	int vt;              // console number, or workspace number
	char arg[IPC_TEXT_MAX + 1];
};

// Safeguards until the configuration says otherwise.
constexpr int SAFE_REPEAT_RATE = 25;
constexpr int SAFE_REPEAT_DELAY = 600;

struct keyboard_config {
	char layout[65];
	char variant[65];
	char options[257];
	int repeat_rate;
	int repeat_delay;
};

// libinput settings of one kind of device; UNSET leaves what the device (libinput) has.
constexpr int POINTER_UNSET = -1;
struct libinput_config {
	int natural_scroll; // 0 or 1
	int left_handed;
	int tap;            // touchpads
	int typing_pause;   // touchpads: disable while typing
	int flat_profile;   // 1: flat, 0: adaptive
	bool has_speed;
	double speed;       // -1.0 to 1.0
};

struct pointer_config {
	struct libinput_config mouse;    // pointer.*
	struct libinput_config touchpad; // touchpad.*
	char cursor_theme[65];           // empty: the default theme
	int cursor_size;
};

constexpr int SAFE_CURSOR_PX = 24;

void config_init(struct server *server);

// Applies a set, bind or unbind command. Returns nullptr, or the reason for `error `.
const char *config_apply(struct server *server, const struct ipc_command *command);

// Compiles the keymap of the current keyboard settings; nullptr if it does not compile.
struct xkb_keymap *config_make_keymap(const struct server *server);

// The binding for this key (any of its keysyms) or button with exactly these modifiers.
const struct binding *config_find_key(const struct server *server, const xkb_keysym_t *syms,
	int count, uint32_t modifiers);
const struct binding *config_find_button(const struct server *server, uint32_t button,
	uint32_t modifiers);

// VT keysyms (Ctrl+Alt+F1 may arrive as XF86Switch_VT_1) become the F key, upper case becomes lower.
xkb_keysym_t config_normalize_sym(xkb_keysym_t sym);
