// SPDX-License-Identifier: GPL-2.0-or-later
// See config.h.

#include "config.h"

#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

#include <linux/input-event-codes.h>
#include <wlr/types/wlr_keyboard.h>
#include <wlr/util/log.h>

#include "server.h"

static constexpr uint32_t BINDING_MODIFIERS =
	WLR_MODIFIER_CTRL | WLR_MODIFIER_ALT | WLR_MODIFIER_SHIFT | WLR_MODIFIER_LOGO;

void config_init(struct server *server)
{
	server->keyboard_config.repeat_rate = SAFE_REPEAT_RATE;
	server->keyboard_config.repeat_delay = SAFE_REPEAT_DELAY;
	pointer_config_init(server);
}

xkb_keysym_t config_normalize_sym(xkb_keysym_t sym)
{
	if (sym >= XKB_KEY_XF86Switch_VT_1 && sym <= XKB_KEY_XF86Switch_VT_12) {
		return XKB_KEY_F1 + (sym - XKB_KEY_XF86Switch_VT_1);
	}
	return xkb_keysym_to_lower(sym);
}

// ---- key combinations ----

static const char *parse_modifier(const char *name, size_t length, uint32_t *modifier)
{
	static const struct {
		const char *name;
		uint32_t modifier;
	} names[] = {
		{"Ctrl", WLR_MODIFIER_CTRL}, {"Alt", WLR_MODIFIER_ALT},
		{"Shift", WLR_MODIFIER_SHIFT}, {"Super", WLR_MODIFIER_LOGO},
	};
	for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
		if (strlen(names[i].name) == length && memcmp(names[i].name, name, length) == 0) {
			*modifier = names[i].modifier;
			return nullptr;
		}
	}
	return "bad combo";
}

// "Ctrl+Alt+F1", "Super+T", "Alt+Button1": modifiers, then a key name or a mouse button.
static const char *parse_combo(const char *combo, uint32_t *modifiers, xkb_keysym_t *sym,
	uint32_t *button)
{
	*modifiers = 0;
	*sym = XKB_KEY_NoSymbol;
	*button = 0;
	const char *p = combo;
	for (;;) {
		const char *plus = strchr(p, '+');
		if (plus == nullptr) {
			break;
		}
		uint32_t modifier = 0;
		if (parse_modifier(p, (size_t)(plus - p), &modifier) != nullptr || (*modifiers & modifier) != 0) {
			return "bad combo";
		}
		*modifiers |= modifier;
		p = plus + 1;
	}
	if (*p == '\0') {
		return "bad combo";
	}
	if (strncmp(p, "Button", 6) == 0 && p[6] >= '1' && p[6] <= '9' && p[7] == '\0') {
		switch (p[6]) {
		case '1': *button = BTN_LEFT; break;
		case '2': *button = BTN_MIDDLE; break;
		case '3': *button = BTN_RIGHT; break;
		case '8': *button = BTN_SIDE; break;
		case '9': *button = BTN_EXTRA; break;
		default: return "bad combo";
		}
		return nullptr;
	}
	xkb_keysym_t found = xkb_keysym_from_name(p, XKB_KEYSYM_NO_FLAGS);
	if (found == XKB_KEY_NoSymbol) {
		return "unknown key";
	}
	*sym = config_normalize_sym(found);
	return nullptr;
}

static bool same_trigger(const struct binding *a, const struct binding *b)
{
	return a->modifiers == b->modifiers && a->sym == b->sym && a->button == b->button;
}

static const char *parse_vt(const char *text, int *vt)
{
	char *end = nullptr;
	errno = 0;
	long value = strtol(text, &end, 10);
	if (text[0] == '\0' || errno != 0 || *end != '\0' || value < 1 || value > MAX_VT) {
		return "bad console number";
	}
	*vt = (int)value;
	return nullptr;
}

static const char *parse_workspace(const char *text, int *number)
{
	char *end = nullptr;
	errno = 0;
	long value = strtol(text, &end, 10);
	if (text[0] == '\0' || errno != 0 || *end != '\0' || value < 1 || value > WORKSPACE_COUNT) {
		return "bad workspace number";
	}
	*number = (int)value;
	return nullptr;
}

// The actions for accessibility, which take no argument.
static bool a11y_action(const char *name, enum action *action)
{
	static const struct {
		const char *name;
		enum action action;
	} actions[] = {
		{"toggle-sticky-keys", ACTION_TOGGLE_STICKY_KEYS},
		{"toggle-slow-keys", ACTION_TOGGLE_SLOW_KEYS},
		{"toggle-bounce-keys", ACTION_TOGGLE_BOUNCE_KEYS},
		{"toggle-mouse-keys", ACTION_TOGGLE_MOUSE_KEYS},
		{"zoom-in", ACTION_ZOOM_IN},
		{"zoom-out", ACTION_ZOOM_OUT},
		{"zoom-reset", ACTION_ZOOM_RESET},
		{"cycle-panels", ACTION_CYCLE_PANELS},
	};
	for (size_t i = 0; i < sizeof(actions) / sizeof(actions[0]); i++) {
		if (strcmp(name, actions[i].name) == 0) {
			*action = actions[i].action;
			return true;
		}
	}
	return false;
}

static const char *do_bind(struct server *server, const struct ipc_command *command)
{
	struct binding binding = {.used = true};
	const char *reason = parse_combo(command->name, &binding.modifiers, &binding.sym, &binding.button);
	if (reason != nullptr) {
		return reason;
	}
	bool is_mouse = binding.button != 0;
	const char *action = command->action;
	const char *arg = command->text;
	bool wants_mouse = false;
	if (strcmp(action, "switch-vt") == 0) {
		binding.action = ACTION_SWITCH_VT;
		reason = parse_vt(arg, &binding.vt);
		if (reason != nullptr) {
			return reason;
		}
	} else if (strcmp(action, "exit") == 0) {
		binding.action = ACTION_EXIT;
		if (arg[0] != '\0') {
			return "this action takes no argument";
		}
	} else if (strcmp(action, "exec") == 0) {
		binding.action = ACTION_EXEC;
		char copy[IPC_TEXT_MAX + 1];
		char *words[IPC_ARGS_MAX + 1];
		memcpy(copy, arg, strlen(arg) + 1);
		if (ipc_split_args(copy, words, IPC_ARGS_MAX) < 1) {
			return "bad program line";
		}
	} else if (strcmp(action, "layer-menu") == 0) {
		// "NAMESPACE PROGRAM...": the layer surface that opens a menu, and what asks it to
		binding.action = ACTION_LAYER_MENU;
		char copy[IPC_TEXT_MAX + 1];
		char *words[IPC_ARGS_MAX + 1];
		memcpy(copy, arg, strlen(arg) + 1);
		if (ipc_split_args(copy, words, IPC_ARGS_MAX) < 2) {
			return "a surface name and a program line are needed";
		}
	} else if (strcmp(action, "close-window") == 0 || strcmp(action, "maximize-window") == 0 ||
	           strcmp(action, "minimize-window") == 0 || strcmp(action, "restore-window") == 0) {
		binding.action = action[0] == 'c' ? ACTION_CLOSE_WINDOW :
			action[1] == 'a' ? ACTION_MAXIMIZE_WINDOW :
			action[1] == 'i' ? ACTION_MINIMIZE_WINDOW : ACTION_RESTORE_WINDOW;
		if (arg[0] != '\0') {
			return "this action takes no argument";
		}
	} else if (strcmp(action, "workspace") == 0 || strcmp(action, "move-to-workspace") == 0) {
		binding.action = action[0] == 'w' ? ACTION_WORKSPACE : ACTION_MOVE_TO_WORKSPACE;
		reason = parse_workspace(arg, &binding.vt);
		if (reason != nullptr) {
			return reason;
		}
	} else if (strcmp(action, "next-workspace") == 0 || strcmp(action, "prev-workspace") == 0 ||
	           strcmp(action, "cycle-window") == 0) {
		binding.action = action[0] == 'n' ? ACTION_NEXT_WORKSPACE :
			action[0] == 'p' ? ACTION_PREV_WORKSPACE : ACTION_CYCLE_WINDOW;
		if (arg[0] != '\0') {
			return "this action takes no argument";
		}
	} else if (a11y_action(action, &binding.action)) {
		if (arg[0] != '\0') {
			return "this action takes no argument";
		}
	} else if (strcmp(action, "move-window") == 0 || strcmp(action, "resize-window") == 0) {
		binding.action = action[0] == 'm' ? ACTION_MOVE_WINDOW : ACTION_RESIZE_WINDOW;
		wants_mouse = true;
		if (arg[0] != '\0') {
			return "this action takes no argument";
		}
	} else {
		return "unknown action";
	}
	if (is_mouse != wants_mouse) {
		return "the action does not fit this combo";
	}
	memcpy(binding.arg, arg, strlen(arg) + 1);

	struct binding *free_slot = nullptr;
	for (int i = 0; i < MAX_BINDINGS; i++) {
		struct binding *slot = &server->bindings[i];
		if (slot->used && same_trigger(slot, &binding)) {
			*slot = binding;
			return nullptr;
		}
		if (!slot->used && free_slot == nullptr) {
			free_slot = slot;
		}
	}
	if (free_slot == nullptr) {
		return "too many bindings";
	}
	*free_slot = binding;
	return nullptr;
}

static const char *do_unbind(struct server *server, const struct ipc_command *command)
{
	struct binding wanted = {};
	const char *reason = parse_combo(command->name, &wanted.modifiers, &wanted.sym, &wanted.button);
	if (reason != nullptr) {
		return reason;
	}
	for (int i = 0; i < MAX_BINDINGS; i++) {
		if (server->bindings[i].used && same_trigger(&server->bindings[i], &wanted)) {
			server->bindings[i] = (struct binding){};
		}
	}
	return nullptr; // unbinding what is not bound is not an error
}

const struct binding *config_find_key(const struct server *server, const xkb_keysym_t *syms,
	int count, uint32_t modifiers)
{
	modifiers &= BINDING_MODIFIERS;
	for (int i = 0; i < MAX_BINDINGS; i++) {
		const struct binding *binding = &server->bindings[i];
		if (!binding->used || binding->button != 0 || binding->modifiers != modifiers) {
			continue;
		}
		for (int j = 0; j < count; j++) {
			if (config_normalize_sym(syms[j]) == binding->sym) {
				return binding;
			}
		}
	}
	return nullptr;
}

const struct binding *config_find_button(const struct server *server, uint32_t button,
	uint32_t modifiers)
{
	modifiers &= BINDING_MODIFIERS;
	for (int i = 0; i < MAX_BINDINGS; i++) {
		const struct binding *binding = &server->bindings[i];
		if (binding->used && binding->button == button && binding->modifiers == modifiers) {
			return binding;
		}
	}
	return nullptr;
}

// ---- keyboard settings ----

static bool xkb_text_ok(const char *text, size_t max)
{
	size_t length = strlen(text);
	if (length > max) {
		return false;
	}
	for (size_t i = 0; i < length; i++) {
		unsigned char c = (unsigned char)text[i];
		bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
			c == '_' || c == ',' || c == ':' || c == '-' || c == '+' || c == '(' || c == ')';
		if (!ok) {
			return false;
		}
	}
	return true;
}

static const char *parse_range(const char *text, int low, int high, int *out)
{
	char *end = nullptr;
	errno = 0;
	long value = strtol(text, &end, 10);
	if (text[0] == '\0' || errno != 0 || *end != '\0' || value < low || value > high) {
		return "value out of range";
	}
	*out = (int)value;
	return nullptr;
}

struct xkb_keymap *config_make_keymap(const struct server *server)
{
	const struct keyboard_config *kc = &server->keyboard_config;
	struct xkb_context *context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
	if (context == nullptr) {
		return nullptr;
	}
	// An empty name means the XKB_DEFAULT_* variables or the library's default ("us").
	struct xkb_rule_names names = {
		.layout = kc->layout[0] != '\0' ? kc->layout : nullptr,
		.variant = kc->variant[0] != '\0' ? kc->variant : nullptr,
		.options = kc->options[0] != '\0' ? kc->options : nullptr,
	};
	struct xkb_keymap *keymap = xkb_keymap_new_from_names(context, &names, XKB_KEYMAP_COMPILE_NO_FLAGS);
	xkb_context_unref(context);
	return keymap;
}

// "1", "1.5", "2.25": digits with at most one point, 1.0 to 4.0. The result is a multiple of 1/120,
// which is all wp-fractional-scale can express, so what the output uses is what clients are told.
static const char *parse_scale(const char *text, float *out)
{
	size_t length = strlen(text);
	if (length == 0 || length > 8) {
		return "bad value";
	}
	int points = 0;
	for (size_t i = 0; i < length; i++) {
		if (text[i] == '.') {
			points++;
		} else if (text[i] < '0' || text[i] > '9') {
			return "bad value";
		}
	}
	if (points > 1 || text[0] == '.' || text[length - 1] == '.') {
		return "bad value";
	}
	double value = strtod(text, nullptr);
	if (value < 1.0 || value > 4.0) {
		return "out of range";
	}
	*out = (float)((double)(long)(value * 120.0 + 0.5) / 120.0);
	return nullptr;
}

// Digits only (with an optional minus sign), within [min, max]; *text moves past them.
static bool parse_part(const char **text, long min, long max, int *out)
{
	const char *p = *text;
	bool negative = *p == '-';
	if (negative) {
		p++;
	}
	if (*p < '0' || *p > '9') {
		return false;
	}
	long value = 0;
	while (*p >= '0' && *p <= '9') {
		value = value * 10 + (*p++ - '0');
		if (value > 10000000) {
			return false;
		}
	}
	value = negative ? -value : value;
	if (value < min || value > max) {
		return false;
	}
	*text = p;
	*out = (int)value;
	return true;
}

// Moves *text past `c`; false if something else is there.
static bool skip(const char **text, char c)
{
	if (**text != c) {
		return false;
	}
	(*text)++;
	return true;
}

// "preferred", "1920x1080" or "1920x1080@59940" (the refresh rate in mHz).
static const char *set_output_mode(struct server *server, const char *name, const char *text)
{
	int width = 0, height = 0, refresh = 0;
	if (strcmp(text, "preferred") != 0) {
		const char *p = text;
		if (!parse_part(&p, 1, OUTPUT_SIZE_MAX, &width) || !skip(&p, 'x') ||
		    !parse_part(&p, 1, OUTPUT_SIZE_MAX, &height)) {
			return "bad value";
		}
		if (*p == '@') {
			p++;
			if (!parse_part(&p, 1, OUTPUT_REFRESH_MAX, &refresh)) {
				return "bad value";
			}
		}
		if (*p != '\0') {
			return "bad value";
		}
	}
	return output_set_mode(server, name, width, height, refresh);
}

// "auto" or "X,Y".
static const char *set_output_position(struct server *server, const char *name, const char *text)
{
	if (strcmp(text, "auto") == 0) {
		return output_set_position(server, name, false, 0, 0);
	}
	int x = 0, y = 0;
	const char *p = text;
	if (!parse_part(&p, -OUTPUT_POSITION_MAX, OUTPUT_POSITION_MAX, &x) || !skip(&p, ',') ||
	    !parse_part(&p, -OUTPUT_POSITION_MAX, OUTPUT_POSITION_MAX, &y) || *p != '\0') {
		return "bad value";
	}
	return output_set_position(server, name, true, x, y);
}

// output.NAME.scale N: the scale of an output (whole or fractional, 1 to 4).
// output.NAME.mode and output.NAME.position: see above.
static const char *set_output(struct server *server, const struct ipc_command *command)
{
	const char *name = command->name + strlen("output.");
	const char *dot = strrchr(name, '.');
	if (dot == nullptr || dot == name || (strcmp(dot, ".scale") != 0 &&
	    strcmp(dot, ".mode") != 0 && strcmp(dot, ".position") != 0)) {
		return "unknown key";
	}
	char output_name[64];
	size_t length = (size_t)(dot - name);
	if (length >= sizeof(output_name)) {
		return "bad output name";
	}
	memcpy(output_name, name, length);
	output_name[length] = '\0';
	if (strcmp(dot, ".mode") == 0) {
		return set_output_mode(server, output_name, command->text);
	}
	if (strcmp(dot, ".position") == 0) {
		return set_output_position(server, output_name, command->text);
	}
	float scale = 1.0f;
	const char *reason = parse_scale(command->text, &scale);
	if (reason != nullptr) {
		return reason;
	}
	return output_set_scale(server, output_name, scale);
}

static const char *set_text_ok(const char *value, size_t max)
{
	size_t length = strlen(value);
	if (length > max) {
		return "bad value";
	}
	for (size_t i = 0; i < length; i++) {
		unsigned char c = (unsigned char)value[i];
		bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
			c == ' ' || c == '_' || c == ',' || c == ':' || c == '-' || c == '+' || c == '=' ||
			c == '.' || c == '(' || c == ')';
		if (!ok) {
			return "bad value";
		}
	}
	return nullptr;
}

// decoration.* and window.*: the look of the frames and where windows open.
static const char *set_window(struct server *server, const struct ipc_command *command)
{
	struct decor_config *dc = &server->decor;
	const char *key = command->name;
	const char *value = command->text;
	const char *reason = nullptr;
	if (strcmp(key, "decoration.title_height") == 0) {
		reason = parse_range(value, 16, 64, &dc->title_height);
	} else if (strcmp(key, "decoration.border_width") == 0) {
		reason = parse_range(value, 1, 16, &dc->border_width);
	} else if (strcmp(key, "decoration.rounded") == 0) {
		if (strcmp(value, "0") != 0 && strcmp(value, "1") != 0) {
			return "bad value, use 0 or 1";
		}
		dc->rounded = value[0] == '1';
	} else if (strcmp(key, "decoration.font") == 0) {
		reason = set_text_ok(value, sizeof(dc->font) - 1);
		if (reason == nullptr && value[0] == '\0') {
			reason = "bad value";
		}
		if (reason == nullptr) {
			memcpy(dc->font, value, strlen(value) + 1);
		}
	} else if (strcmp(key, "decoration.active_bg") == 0 || strcmp(key, "decoration.active_fg") == 0 ||
	           strcmp(key, "decoration.inactive_bg") == 0 || strcmp(key, "decoration.inactive_fg") == 0) {
		uint32_t *color = strcmp(key, "decoration.active_bg") == 0 ? &dc->active_bg :
			strcmp(key, "decoration.active_fg") == 0 ? &dc->active_fg :
			strcmp(key, "decoration.inactive_bg") == 0 ? &dc->inactive_bg : &dc->inactive_fg;
		if (!decor_parse_color(value, color)) {
			reason = "bad color, use #rrggbb";
		}
	} else if (strcmp(key, "window.double_click_ms") == 0) {
		reason = parse_range(value, 100, 2000, &dc->double_click_ms);
	} else if (strcmp(key, "window.taskbar_all_workspaces") == 0) {
		if (strcmp(value, "0") != 0 && strcmp(value, "1") != 0) {
			return "bad value, use 0 or 1";
		}
		server->taskbar_all_workspaces = value[0] == '1';
		foreign_reload(server);
		return nullptr;
	} else if (strcmp(key, "window.placement") == 0) {
		if (strcmp(value, "cascade") == 0) {
			dc->placement = PLACE_CASCADE;
		} else if (strcmp(value, "center") == 0) {
			dc->placement = PLACE_CENTER;
		} else {
			reason = "placement is cascade or center";
		}
	} else {
		return "unknown key";
	}
	if (reason == nullptr) {
		decor_reload(server);
	}
	return reason;
}

static const char *do_set(struct server *server, const struct ipc_command *command)
{
	struct keyboard_config *kc = &server->keyboard_config;
	const char *key = command->name;
	const char *value = command->text;
	if (strncmp(key, "output.", strlen("output.")) == 0) {
		return set_output(server, command);
	}
	if (strncmp(key, "decoration.", strlen("decoration.")) == 0 ||
	    strncmp(key, "window.", strlen("window.")) == 0) {
		return set_window(server, command);
	}
	if (strncmp(key, "workspace.", strlen("workspace.")) == 0) {
		return workspace_set(server, key, value);
	}
	if (a11y_is_key(key)) {
		return a11y_set(server, key, value);
	}
	if (strncmp(key, "pointer.", strlen("pointer.")) == 0 ||
	    strncmp(key, "touchpad.", strlen("touchpad.")) == 0 ||
	    strncmp(key, "cursor.", strlen("cursor.")) == 0) {
		return pointer_set(server, key, value);
	}
	if (strcmp(key, "keyboard.layout") == 0 || strcmp(key, "keyboard.variant") == 0 ||
	    strcmp(key, "keyboard.options") == 0) {
		char *field = key[9] == 'l' ? kc->layout : key[9] == 'v' ? kc->variant : kc->options;
		size_t max = key[9] == 'o' ? sizeof(kc->options) - 1 : sizeof(kc->layout) - 1;
		if (!xkb_text_ok(value, max)) {
			return "bad value";
		}
		memcpy(field, value, strlen(value) + 1);
	} else if (strcmp(key, "keyboard.repeat_rate") == 0) {
		const char *reason = parse_range(value, 0, 200, &kc->repeat_rate);
		if (reason != nullptr) {
			return reason;
		}
	} else if (strcmp(key, "keyboard.repeat_delay") == 0) {
		const char *reason = parse_range(value, 1, 10000, &kc->repeat_delay);
		if (reason != nullptr) {
			return reason;
		}
	} else {
		return "unknown key";
	}
	if (!input_apply_keyboard_config(server)) {
		// The value stays: the next set (a layout and its variant go one by one) tries again.
		return "keymap does not compile, the previous one stays";
	}
	return nullptr;
}

const char *config_apply(struct server *server, const struct ipc_command *command)
{
	switch (command->type) {
	case IPC_SET:
		return do_set(server, command);
	case IPC_BIND:
		return do_bind(server, command);
	case IPC_UNBIND:
		return do_unbind(server, command);
	default:
		return "not a configuration command";
	}
}
