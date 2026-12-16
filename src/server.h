// SPDX-License-Identifier: GPL-2.0-or-later
// Shared state of the compositor. Phase 8.1.2: configuration through the IPC, bindings, startup.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include <wayland-server-core.h>
#include <wlr/backend.h>
#include <wlr/backend/session.h>
#include <wlr/render/allocator.h>
#include <wlr/render/wlr_renderer.h>
#include <wlr/types/wlr_cursor.h>
#include <wlr/types/wlr_output_layout.h>
#include <wlr/types/wlr_scene.h>
#include <wlr/types/wlr_seat.h>
#include <wlr/types/wlr_xcursor_manager.h>
#include <wlr/types/wlr_xdg_shell.h>
#include <wlr/util/box.h>

#include "config.h"

enum cursor_mode {
	CURSOR_PASSTHROUGH,
	CURSOR_MOVE,
	CURSOR_RESIZE,
};

struct server {
	struct wl_display *display;
	struct wlr_backend *backend;
	struct wlr_session *session; // nullptr when there is no VT (nested, headless)
	struct wlr_renderer *renderer;
	struct wlr_allocator *allocator;
	struct wlr_scene *scene;
	struct wlr_scene_output_layout *scene_layout;
	struct wlr_output_layout *output_layout;

	// Event-loop sources added by main(); each is removed explicitly at the end.
	struct wl_event_source *sources[8];
	int n_sources;

	// outputs (output.c)
	struct wl_list outputs; // struct output.link
	struct wl_listener new_output;
	bool output_ready;

	// windows (view.c)
	struct wlr_xdg_shell *xdg_shell;
	struct wl_listener new_xdg_toplevel;
	struct wl_listener new_xdg_popup;
	struct wl_list toplevels; // struct toplevel.link, most recently focused first
	bool view_ready;

	// input (input.c)
	struct wlr_cursor *cursor;
	struct wlr_xcursor_manager *cursor_mgr;
	struct wl_listener cursor_motion;
	struct wl_listener cursor_motion_absolute;
	struct wl_listener cursor_button;
	struct wl_listener cursor_axis;
	struct wl_listener cursor_frame;

	struct wlr_seat *seat;
	struct wl_listener new_input;
	struct wl_listener request_cursor;
	struct wl_listener pointer_focus_change;
	struct wl_listener request_set_selection;
	struct wl_list keyboards; // struct keyboard.link
	// Keys whose press the compositor consumed: their release is not sent to the client.
	bool consumed[768];

	// Virtual keyboard and pointer: only with --test-protocols (any client could
	// inject input through them).
	struct wl_listener new_virtual_keyboard;
	struct wl_listener new_virtual_pointer;
	bool test_protocols;
	bool input_ready;

	// configuration (config.c) and IPC (ipc.c)
	struct ipc *ipc; // nullptr if the socket could not be made
	struct binding bindings[MAX_BINDINGS];
	struct keyboard_config keyboard_config;

	// startup: input stays off (black screen, nothing reaches the clients) until the
	// applier says `ready` or the wait ends; then the desktop program is started.
	bool started;
	bool input_enabled;
	char **desktop_command; // nullptr if none
	struct wl_event_source *ready_timer;

	enum cursor_mode cursor_mode;
	struct toplevel *grabbed_toplevel;
	bool grab_by_compositor; // the press that started the grab was not sent to the client
	double grab_x, grab_y;
	struct wlr_box grab_geobox;
	uint32_t resize_edges;
};

struct output {
	struct wl_list link;
	struct server *server;
	struct wlr_output *wlr_output;
	struct wl_listener frame;
	struct wl_listener request_state;
	struct wl_listener destroy;
};

struct keyboard {
	struct wl_list link;
	struct server *server;
	struct wlr_keyboard *wlr_keyboard;
	bool managed; // a real keyboard: the configured keymap applies (not a virtual one)
	struct wl_listener modifiers;
	struct wl_listener key;
	struct wl_listener destroy;
};

struct toplevel {
	struct wl_list link;
	struct server *server;
	struct wlr_xdg_toplevel *xdg_toplevel;
	struct wlr_scene_tree *scene_tree;
	struct wl_listener map;
	struct wl_listener unmap;
	struct wl_listener commit;
	struct wl_listener destroy;
	struct wl_listener request_move;
	struct wl_listener request_resize;
	struct wl_listener request_maximize;
	struct wl_listener request_fullscreen;
};

// output.c
bool output_init(struct server *server);
void output_finish(struct server *server);

// view.c
bool view_init(struct server *server);
void view_finish(struct server *server);
void view_focus(struct toplevel *toplevel);
struct toplevel *view_at(struct server *server, double lx, double ly,
	struct wlr_surface **surface, double *sx, double *sy);
void view_begin_interactive(struct toplevel *toplevel, enum cursor_mode mode,
	uint32_t edges, bool by_compositor);

// main.c: the applier said `ready` (or the wait ended): turn the input on, start the desktop.
void startup_ready(struct server *server);

// input.c
bool input_init(struct server *server);
void input_finish(struct server *server);
void input_reset_cursor_mode(struct server *server);
// Compiles the keymap of the keyboard settings and gives it to every real keyboard.
// False (and nothing changes) if it does not compile.
bool input_apply_keyboard_config(struct server *server);
