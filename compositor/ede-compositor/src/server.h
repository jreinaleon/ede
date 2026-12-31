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
#include <wlr/types/wlr_ext_workspace_v1.h>
#include <wlr/types/wlr_foreign_toplevel_management_v1.h>
#include <wlr/types/wlr_idle_inhibit_v1.h>
#include <wlr/types/wlr_idle_notify_v1.h>
#include <wlr/types/wlr_session_lock_v1.h>
#include <wlr/types/wlr_layer_shell_v1.h>
#include <wlr/types/wlr_output_layout.h>
#include <wlr/types/wlr_scene.h>
#include <wlr/types/wlr_seat.h>
#include <wlr/types/wlr_xcursor_manager.h>
#include <wlr/types/wlr_xdg_decoration_v1.h>
#include <wlr/types/wlr_xdg_shell.h>
#include <wlr/util/box.h>

#include "a11y.h"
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
	float scale; // 1.0 to 4.0, in steps of 1/120 (what wp-fractional-scale can say)
	int width, height, refresh; // mode; width 0: the preferred one. refresh in mHz, 0: the highest
	bool positioned; // false: to the right of the outputs already there
	int x, y;        // in layout coordinates
};

// Safeguards of what a configuration can ask of an output.
constexpr int OUTPUT_SIZE_MAX = 16384;
constexpr int OUTPUT_REFRESH_MAX = 1000000; // mHz
constexpr int OUTPUT_POSITION_MAX = 32767;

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
	bool rounded; // the outer corners of the frames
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

// Session lock (lock.c).
enum lock_state {
	LOCK_NONE,
	LOCK_LOCKING, // asked; `locked` is not sent yet
	LOCK_LOCKED,
	LOCK_ORPHAN,  // the locking client died: still locked, a new lock can take over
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

	// wlr-output-management (output.c): display settings programs read and change the outputs
	struct wlr_output_manager_v1 *output_manager;
	struct wl_listener output_apply;
	struct wl_listener output_test;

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
	struct layer *menu_layer;      // holds the keyboard until its menu closes (layer-menu)
	bool layer_ready;

	// windows (view.c)
	struct wlr_xdg_shell *xdg_shell;
	struct wl_listener new_xdg_toplevel;
	struct wl_listener new_xdg_popup;
	struct wl_list toplevels; // struct toplevel.link, most recently focused first
	struct wlr_xdg_decoration_manager_v1 *xdg_decoration_manager;
	struct wl_listener new_xdg_decoration;
	struct decor_config decor;
	// Title fonts, one per scale in use (frames of outputs with different scales); a scale
	// whose font cannot be loaded draws titles without text.
	struct fcft_font *decor_fonts[4];
	float decor_font_scales[4];
	bool decor_font_failed; // the configured name did not load: say it once
	int cascade_step;
	struct toplevel *focused; // the window drawn as active (kept even with no keyboard)
	bool view_ready;

	// workspaces (view.c, workspace.c): one is shown at a time; the others' windows are hidden
	int workspace; // the one shown, 0 .. workspace_count - 1
	int workspace_count; // workspace.count, 1 .. WORKSPACE_COUNT
	struct wlr_ext_workspace_manager_v1 *workspace_manager; // nullptr until workspace_init
	struct wlr_ext_workspace_group_handle_v1 *workspace_group;
	struct wlr_ext_workspace_handle_v1 *workspace_handles[WORKSPACE_COUNT];
	struct wl_listener workspace_commit;
	char workspace_names[WORKSPACE_COUNT][64]; // workspace.N.name: the pager and the notice show it
	int workspace_notice_ms;                 // workspace.notice_ms: how long the name is shown, 0 never
	struct wlr_scene_tree *notice_layer;     // above the panels and full screen windows
	struct wlr_scene_tree *notice;           // the name of the workspace just shown, or nullptr
	struct wl_event_source *notice_timer;
	// wlr-foreign-toplevel-management (foreign.c): the taskbar
	struct wlr_foreign_toplevel_manager_v1 *foreign_manager;
	bool taskbar_all_workspaces; // list the windows of every workspace, not only the shown one

	// idle and power (idle.c)
	struct wlr_idle_notifier_v1 *idle_notifier;
	struct wlr_idle_inhibit_manager_v1 *idle_inhibit;
	struct wl_listener new_idle_inhibitor;
	struct wl_listener power_set_mode;
	bool idle_ready;

	// session lock (lock.c)
	enum lock_state lock_state;
	struct wlr_session_lock_v1 *lock;
	struct wlr_scene_tree *lock_tree; // above everything; disabled while not locked
	struct wlr_scene_rect *lock_background;
	struct wl_listener new_lock;
	struct wl_listener lock_new_surface;
	struct wl_listener lock_unlock;
	struct wl_listener lock_destroy;
	bool lock_ready;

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
	// drag and drop: the icon of the drag hangs from drag_tree, which follows the pointer
	struct wl_listener request_start_drag;
	struct wl_listener start_drag;
	struct wl_listener drag_destroy;
	struct wlr_scene_tree *drag_tree; // nullptr until the first drag with an icon
	// protocols.c: primary selection, cursor shape, xdg-activation
	struct wl_listener request_set_primary_selection;
	struct wl_listener cursor_shape_request;
	struct wl_listener activation_request;
	bool protocols_ready;
	struct wl_list keyboards; // struct keyboard.link
	// Keys whose press the compositor consumed: their release is not sent to the client.
	bool consumed[768];
	// The Super key that is down with nothing else pressed since (0: none): releasing it runs
	// the binding of the key alone.
	uint32_t tap_keycode;

	struct a11y a11y; // accessibility (a11y.c, magnifier.c, a11y_bus.c)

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
	struct pointer_config pointer_config;
	struct wl_list pointers; // struct pointer_device.link: libinput devices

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
	// magnifier.c: what the scene is drawn into while this output is magnified
	struct wlr_swapchain *zoom_swapchain;
	struct wlr_buffer *zoom_source;
	bool zoom_locked; // magnified: software cursor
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

struct pointer_device {
	struct wl_list link;
	struct server *server;
	struct wlr_input_device *device;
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
	struct wl_listener set_app_id;

	// foreign.c: the handle the taskbar sees (exists while the window is mapped)
	struct wlr_foreign_toplevel_handle_v1 *foreign;
	struct wl_listener foreign_request_maximize;
	struct wl_listener foreign_request_minimize;
	struct wl_listener foreign_request_activate;
	struct wl_listener foreign_request_fullscreen;
	struct wl_listener foreign_request_close;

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
	int workspace; // where it is shown (it is hidden while another one is shown)
	struct wlr_box saved; // client area before maximize or full screen, in layout coordinates
};

// output.c
bool output_init(struct server *server);
void output_finish(struct server *server);
struct output *output_at_cursor(struct server *server);
// Applies `output.NAME.scale` (kept for an output that is not there yet). Returns a reason or nullptr.
const char *output_set_scale(struct server *server, const char *name, float scale);
// `output.NAME.mode` (width 0: preferred) and `output.NAME.position` (positioned false: automatic).
const char *output_set_mode(struct server *server, const char *name, int width, int height, int refresh);
const char *output_set_position(struct server *server, const char *name, bool positioned, int x, int y);
// What a window frame is drawn for: the scale of the output under the point (1 if none).
float output_scale_at(struct server *server, double lx, double ly);
// Test only (--test-protocols, headless backend): add an output / remove one by name.
const char *output_test_add(struct server *server, char *name, size_t size);
const char *output_test_remove(struct server *server, const char *name);

// layer.c
bool layer_init(struct server *server);
void layer_finish(struct server *server);
void layer_arrange(struct output *output); // places the layer surfaces, updates output->usable
void layer_output_gone(struct output *output); // the output is being destroyed
// Gives the keyboard to the surface with this namespace until the menu it opens is closed.
void layer_menu_keyboard(struct server *server, const char *name);
void layer_cycle_keyboard(struct server *server);
// The area for the popups of a layer surface, in its coordinates.
bool layer_popup_area(const struct wlr_layer_surface_v1 *layer_surface, struct wlr_box *box);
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
void decor_rescale(struct server *server);          // an output changed: redraw frames whose scale changed
struct decor_hit decor_hit(const struct toplevel *toplevel, double lx, double ly);
bool decor_can_maximize(const struct toplevel *toplevel);
bool decor_can_resize(const struct toplevel *toplevel);
// Parses "#rrggbb"; false if it is not that.
bool decor_parse_color(const char *text, uint32_t *argb);
// A box with one line of text in the colours of the active title bar, drawn at `scale`;
// `width` and `height` get its logical size. nullptr if the font does not load. The caller
// drops the buffer.
struct wlr_buffer *decor_label(struct server *server, const char *text, float scale,
	int *width, int *height);

// foreign.c: wlr-foreign-toplevel-management for the taskbar
bool foreign_init(struct server *server);
void foreign_finish(struct server *server);
void foreign_sync(struct toplevel *toplevel);   // list the window or not, as its workspace says
void foreign_reload(struct server *server);     // the setting taskbar_all_workspaces changed
void foreign_remove(struct toplevel *toplevel); // it was unmapped
void foreign_update(struct toplevel *toplevel); // title, application id or state changed

// workspace.c: ext-workspace-v1 for the pager
bool workspace_init(struct server *server);
void workspace_finish(struct server *server);
void workspace_update(struct server *server);          // the workspace shown changed
void workspace_output_added(struct server *server, struct wlr_output *output);
void workspace_output_removed(struct server *server, struct wlr_output *output);
// workspace.count, workspace.N.name and workspace.notice_ms. Returns a reason or nullptr.
const char *workspace_set(struct server *server, const char *key, const char *value);
void workspace_notice(struct server *server); // shows the name of the workspace for a moment
void notice_show(struct server *server, const char *text, int ms); // the same box, any text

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
// "X,Y WxH;..." of the windows on screen, frames included, for a screenshot of one of them
void view_list_boxes(struct server *server, char *text, size_t size);
void view_restore_minimized(struct server *server);            // the last minimized one comes back
bool view_visible(const struct toplevel *toplevel);            // mapped, not minimized, on the shown workspace
void view_activate(struct toplevel *toplevel);                 // bring it to the user: workspace, minimized, focus
void view_switch_workspace(struct server *server, int workspace);
void view_move_to_workspace(struct toplevel *toplevel, int workspace);
void view_set_workspace_count(struct server *server, int count); // the last ones go or come
void view_cycle(struct server *server);                        // the window least recently used comes to the front
// A press on a window frame (always consumed: the client never sees it) and the release that
// finishes a click on a frame button.
void view_decoration_press(struct toplevel *toplevel, struct decor_hit hit, uint32_t button,
	uint32_t time);
void view_decoration_release(struct server *server);
void view_begin_interactive(struct toplevel *toplevel, enum cursor_mode mode,
	uint32_t edges, bool by_compositor);

// idle.c: ext-idle-notify, idle-inhibit, output power
bool idle_init(struct server *server);
void idle_finish(struct server *server);
void idle_activity(struct server *server);       // an input event: the user is there
void idle_update_inhibit(struct server *server); // a window appeared, hid or went away

// lock.c: ext-session-lock
bool lock_init(struct server *server);
void lock_finish(struct server *server);
bool lock_active(const struct server *server);   // locked or being locked: input goes to the locker
void lock_arrange(struct server *server);        // the layout changed
bool lock_surface_at(struct server *server, double lx, double ly, struct wlr_surface **surface,
	double *sx, double *sy);

// protocols.c: primary selection, viewporter, cursor-shape, xdg-activation (after input_init)
bool protocols_init(struct server *server);
void protocols_finish(struct server *server);

// main.c: the applier said `ready` (or the wait ended): turn the input on, start the desktop.
void startup_ready(struct server *server);

// input.c
bool input_init(struct server *server);
void input_finish(struct server *server);
void input_reset_cursor_mode(struct server *server);
// A key that passed the filters of a11y.c: bindings and the focused client.
void input_process_key(struct keyboard *keyboard, uint32_t time, uint32_t keycode, bool pressed);
// Mouse keys: the pointer moves and clicks as with a mouse.
void input_move_pointer(struct server *server, double dx, double dy);
void input_button(struct server *server, uint32_t time, uint32_t button, bool pressed);
uint32_t input_now_ms(void);

// pointer.c: libinput settings of mice and touchpads, cursor theme and size
void pointer_config_init(struct server *server);
void pointer_add(struct server *server, struct wlr_input_device *device);
void pointer_finish(struct server *server);
// `set` of pointer.*, touchpad.* and cursor.*: nullptr or the reason for `error `
const char *pointer_set(struct server *server, const char *key, const char *value);
void output_reload_cursor(struct server *server);
// Compiles the keymap of the keyboard settings and gives it to every real keyboard.
// False (and nothing changes) if it does not compile.
bool input_apply_keyboard_config(struct server *server);
