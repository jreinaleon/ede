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
#include <wlr/types/wlr_layer_shell_v1.h>
#include <wlr/types/wlr_output_layout.h>
#include <wlr/types/wlr_scene.h>
#include <wlr/types/wlr_seat.h>
#include <wlr/types/wlr_xcursor_manager.h>
#include <wlr/types/wlr_xdg_decoration_v1.h>
#include <wlr/types/wlr_xdg_shell.h>
#include <wlr/util/box.h>

#include "config.h"

// What a scene node with data stands for: the first field of the structure it points to.
enum node_kind {
	NODE_TOPLEVEL = 1,
	NODE_LAYER,
};

// The four layers of wlr-layer-shell, bottom to top: background, bottom, top, overlay.
constexpr int LAYER_COUNT = 4;

// Settings of an output that may arrive before the output exists (hotplug).
constexpr int MAX_OUTPUT_CONFIGS = 16;
struct output_config {
	bool used;
	char name[64];
	int scale;
};

struct layer; // layer.c
struct fcft_font;

// Where new windows open.
enum placement {
	PLACE_CASCADE,
	PLACE_CENTER,
};

// Look of the window frames and window behaviour: set through the IPC (`decoration.*`,
// `window.*`). The values here are safeguards for when no configuration arrives.
struct decor_config {
	int title_height;
	int border_width;
	char font[129];
	uint32_t active_bg, active_fg, inactive_bg, inactive_fg; // 0xAARRGGBB
	int double_click_ms;
	enum placement placement;
};

// What the pointer is over on a window frame.
enum decor_part {
	DECOR_NONE,
	DECOR_TITLE,
	DECOR_CLOSE,
	DECOR_MAXIMIZE,
	DECOR_MINIMIZE,
	DECOR_EDGE, // resize: see decor_hit.edges
};

struct decor_hit {
	enum decor_part part;
	uint32_t edges; // WLR_EDGE_* when part is DECOR_EDGE
};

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
	struct wl_listener layout_change;

	// Event-loop sources added by main(); each is removed explicitly at the end.
	struct wl_event_source *sources[8];
	int n_sources;

	// outputs (output.c)
	struct wl_list outputs; // struct output.link
	struct wl_listener new_output;
	bool output_ready;
	struct output_config output_configs[MAX_OUTPUT_CONFIGS];

	// layers (layer.c): stacking order is background, bottom, windows, top, popups of
	// layer surfaces, overlay
	struct wlr_scene_tree *layer_trees[LAYER_COUNT];
	struct wlr_scene_tree *windows_tree;
	struct wlr_scene_tree *fullscreen_tree; // above the top layer: a full screen window covers the panel
	struct wlr_scene_tree *popup_tree;
	struct wlr_layer_shell_v1 *layer_shell;
	struct wl_listener new_layer_surface;
	struct layer *exclusive_layer; // holds the keyboard until it unmaps
	bool layer_ready;

	// windows (view.c)
	struct wlr_xdg_shell *xdg_shell;
	struct wl_listener new_xdg_toplevel;
	struct wl_listener new_xdg_popup;
	struct wl_list toplevels; // struct toplevel.link, most recently focused first
	struct wlr_xdg_decoration_manager_v1 *xdg_decoration_manager;
	struct wl_listener new_xdg_decoration;
	struct decor_config decor;
	struct fcft_font *decor_font; // nullptr: titles are drawn without text
	int cascade_step;
	struct toplevel *focused; // the window drawn as active (kept even with no keyboard)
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
	// A press on a frame button waits for its release over the same button.
	struct toplevel *press_toplevel;
	enum decor_part press_part;
	// The last press on a title bar, for the double click.
	struct toplevel *click_toplevel;
	uint32_t click_time;
	enum decor_part cursor_part; // what the cursor image was last set for
	uint32_t cursor_edges;
};

struct output {
	struct wl_list link;
	struct server *server;
	struct wlr_output *wlr_output;
	struct wl_list layers[LAYER_COUNT]; // struct layer.link
	struct wlr_box usable; // what the layer surfaces leave free, in layout coordinates
	bool dying;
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
	enum node_kind kind; // first: see node_kind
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
	struct wl_listener request_minimize;
	struct wl_listener set_title;

	// server-side decoration (xdg-decoration): the frame is ours when it is set
	struct wlr_xdg_toplevel_decoration_v1 *decoration;
	struct wl_listener decoration_request_mode;
	struct wl_listener decoration_destroy;
	struct decor *decor;

	bool mapped;
	bool active; // it has the keyboard: the frame is drawn in the active colours
	bool maximized;
	bool fullscreen;
	bool minimized;
	struct wlr_box saved; // client area before maximize or full screen, in layout coordinates
};

// output.c
bool output_init(struct server *server);
void output_finish(struct server *server);
struct output *output_at_cursor(struct server *server);
// Applies `output.NAME.scale` (kept for an output that is not there yet). Returns a reason or nullptr.
const char *output_set_scale(struct server *server, const char *name, int scale);
// Test only (--test-protocols, headless backend): add an output / remove one by name.
const char *output_test_add(struct server *server, char *name, size_t size);
const char *output_test_remove(struct server *server, const char *name);

// layer.c
bool layer_init(struct server *server);
void layer_finish(struct server *server);
void layer_arrange(struct output *output); // places the layer surfaces, updates output->usable
void layer_output_gone(struct output *output); // the output is being destroyed
bool layer_click_focus(struct layer *layer); // gives the keyboard to a clicked layer surface

// decor.c
struct decor;
bool decor_init(struct server *server);
void decor_finish(struct server *server);
// The frame this window has now: nothing when the client draws its own or it is full screen,
// only the title bar when maximized.
struct decor_insets {
	int top, left, right, bottom;
};
struct decor_insets decor_insets(const struct toplevel *toplevel);
void decor_update(struct toplevel *toplevel);       // layout and drawing after any change
void decor_destroy(struct toplevel *toplevel);
void decor_reload(struct server *server);           // the configuration changed
struct decor_hit decor_hit(const struct toplevel *toplevel, double lx, double ly);
bool decor_can_maximize(const struct toplevel *toplevel);
bool decor_can_resize(const struct toplevel *toplevel);
// Parses "#rrggbb"; false if it is not that.
bool decor_parse_color(const char *text, uint32_t *argb);

// view.c
void view_rescue_offscreen(struct server *server); // windows that lost their output come back
bool view_init(struct server *server);
void view_finish(struct server *server);
void view_focus(struct toplevel *toplevel);
struct toplevel *view_at(struct server *server, double lx, double ly,
	struct wlr_surface **surface, double *sx, double *sy);
// Same, and also says which layer surface is under the point (a toplevel and a layer never both).
struct toplevel *scene_pick(struct server *server, double lx, double ly,
	struct wlr_surface **surface, double *sx, double *sy, struct layer **layer);
struct wlr_box view_client_box(const struct toplevel *toplevel); // the client area in layout coordinates
void view_set_maximized(struct toplevel *toplevel, bool maximized);
void view_set_fullscreen(struct toplevel *toplevel, bool fullscreen);
void view_set_minimized(struct toplevel *toplevel, bool minimized);
void view_close(struct toplevel *toplevel);
void view_refit(struct server *server); // the area for windows changed: maximized ones follow
struct toplevel *view_current(struct server *server);          // the window that has the keyboard
void view_restore_minimized(struct server *server);            // the last minimized one comes back
// A press on a window frame (always consumed: the client never sees it) and the release that
// finishes a click on a frame button.
void view_decoration_press(struct toplevel *toplevel, struct decor_hit hit, uint32_t button,
	uint32_t time);
void view_decoration_release(struct server *server);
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
