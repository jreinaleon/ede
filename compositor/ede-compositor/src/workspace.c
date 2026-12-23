// SPDX-License-Identifier: GPL-2.0-or-later
// ext-workspace-v1: the workspaces for the pager. There is one group (all the outputs show
// the same workspace) and `workspace.count` workspaces (1 to WORKSPACE_COUNT); the pager may
// ask to activate one, not to create, remove or reassign them. When the workspace
// changes, its name is shown for a moment in the middle of every output (the notice).

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <wlr/types/wlr_output.h>
#include <wlr/types/wlr_output_layout.h>
#include <wlr/util/log.h>

#include "server.h"

static void workspace_commit(struct wl_listener *listener, void *data)
{
	struct server *server = wl_container_of(listener, server, workspace_commit);
	const struct wlr_ext_workspace_v1_commit_event *event = data;
	struct wlr_ext_workspace_v1_request *request;
	wl_list_for_each(request, event->requests, link) {
		if (request->type != WLR_EXT_WORKSPACE_V1_REQUEST_ACTIVATE ||
		    request->activate.workspace == nullptr) {
			continue; // deactivating is meaningless: one workspace is always shown
		}
		for (int i = 0; i < server->workspace_count; i++) {
			if (server->workspace_handles[i] == request->activate.workspace) {
				view_switch_workspace(server, i);
			}
		}
	}
}

void workspace_update(struct server *server)
{
	if (server->workspace_manager == nullptr) {
		return;
	}
	for (int i = 0; i < server->workspace_count; i++) {
		if (server->workspace_handles[i] == nullptr) {
			continue;
		}
		wlr_ext_workspace_handle_v1_set_active(server->workspace_handles[i], i == server->workspace);
	}
}

// True if the text is well-formed UTF-8 (no overlong forms, no surrogates).
static bool utf8_ok(const char *text)
{
	const unsigned char *s = (const unsigned char *)text;
	while (*s != 0) {
		int more;
		uint32_t cp;
		if (*s < 0x80) {
			s++;
			continue;
		} else if ((*s & 0xe0) == 0xc0) {
			more = 1;
			cp = *s & 0x1fu;
		} else if ((*s & 0xf0) == 0xe0) {
			more = 2;
			cp = *s & 0x0fu;
		} else if ((*s & 0xf8) == 0xf0) {
			more = 3;
			cp = *s & 0x07u;
		} else {
			return false;
		}
		for (int i = 1; i <= more; i++) {
			if ((s[i] & 0xc0) != 0x80) {
				return false;
			}
			cp = cp << 6 | (s[i] & 0x3fu);
		}
		static const uint32_t least[] = {0, 0x80, 0x800, 0x10000};
		if (cp < least[more] || cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff)) {
			return false;
		}
		s += more + 1;
	}
	return true;
}

// ---- the notice ----

static void notice_hide(struct server *server)
{
	if (server->notice != nullptr) {
		wlr_scene_node_destroy(&server->notice->node);
		server->notice = nullptr;
	}
}

static int notice_timeout(void *data)
{
	notice_hide(data);
	return 0;
}

void notice_show(struct server *server, const char *text, int ms)
{
	notice_hide(server);
	if (server->notice_layer == nullptr || ms <= 0 ||
	    server->lock_state != LOCK_NONE) {
		return;
	}
	server->notice = wlr_scene_tree_create(server->notice_layer);
	if (server->notice == nullptr) {
		return;
	}
	struct output *output;
	wl_list_for_each(output, &server->outputs, link) {
		struct wlr_box box;
		wlr_output_layout_get_box(server->output_layout, output->wlr_output, &box);
		if (output->dying || wlr_box_empty(&box)) {
			continue;
		}
		float scale = output->wlr_output->scale >= 1.0f ? output->wlr_output->scale : 1.0f;
		int width, height;
		struct wlr_buffer *buffer = decor_label(server, text, scale, &width, &height);
		if (buffer == nullptr) {
			continue; // no font: nothing to show, the switch itself is not affected
		}
		struct wlr_scene_buffer *label = wlr_scene_buffer_create(server->notice, buffer);
		wlr_buffer_drop(buffer);
		if (label == nullptr) {
			continue;
		}
		wlr_scene_buffer_set_dest_size(label, width, height);
		wlr_scene_node_set_position(&label->node, box.x + (box.width - width) / 2,
			box.y + (box.height - height) / 2);
	}
	wl_event_source_timer_update(server->notice_timer, ms);
}

void workspace_notice(struct server *server)
{
	notice_show(server, server->workspace_names[server->workspace], server->workspace_notice_ms);
}

static bool workspace_create(struct server *server, int i)
{
	char id[16];
	snprintf(id, sizeof(id), "%d", i + 1);
	struct wlr_ext_workspace_handle_v1 *handle = wlr_ext_workspace_handle_v1_create(
		server->workspace_manager, id,
		EXT_WORKSPACE_HANDLE_V1_WORKSPACE_CAPABILITIES_ACTIVATE);
	if (handle == nullptr) {
		wlr_log(WLR_ERROR, "cannot create workspace %d", i + 1);
		return false;
	}
	const uint32_t coordinate = (uint32_t)i;
	wlr_ext_workspace_handle_v1_set_name(handle, server->workspace_names[i]);
	wlr_ext_workspace_handle_v1_set_coordinates(handle, &coordinate, 1);
	wlr_ext_workspace_handle_v1_set_group(handle, server->workspace_group);
	server->workspace_handles[i] = handle;
	return true;
}

// Creates or destroys the last workspaces until there are `count`.
static const char *workspace_set_count(struct server *server, int count)
{
	if (server->workspace_manager == nullptr) {
		return "no workspaces";
	}
	for (int i = 0; i < count; i++) {
		if (server->workspace_handles[i] == nullptr && !workspace_create(server, i)) {
			return "cannot create the workspace";
		}
	}
	view_set_workspace_count(server, count);
	for (int i = count; i < WORKSPACE_COUNT; i++) {
		if (server->workspace_handles[i] != nullptr) {
			wlr_ext_workspace_handle_v1_destroy(server->workspace_handles[i]);
			server->workspace_handles[i] = nullptr;
		}
	}
	workspace_update(server);
	return nullptr;
}

const char *workspace_set(struct server *server, const char *key, const char *value)
{
	if (strcmp(key, "workspace.notice_ms") == 0) {
		char *end;
		long ms = strtol(value, &end, 10);
		if (value[0] == '\0' || *end != '\0' || ms < 0 || ms > 10000) {
			return "bad value, use 0 to 10000";
		}
		server->workspace_notice_ms = (int)ms;
		if (ms == 0) {
			notice_hide(server);
		}
		return nullptr;
	}
	if (strcmp(key, "workspace.count") == 0) {
		if (value[0] < '1' || value[0] > '0' + WORKSPACE_COUNT || value[1] != '\0') {
			return "bad value, use 1 to 4";
		}
		return workspace_set_count(server, value[0] - '0');
	}
	int n = 0;
	char rest[8] = "";
	if (sscanf(key, "workspace.%d.%7s", &n, rest) != 2 || strcmp(rest, "name") != 0 ||
	    n < 1 || n > WORKSPACE_COUNT) {
		return "unknown key";
	}
	size_t length = strlen(value);
	if (length == 0 || length >= sizeof(server->workspace_names[0])) {
		return "bad value, 1 to 63 bytes";
	}
	if (!utf8_ok(value)) {
		return "bad value, not UTF-8"; // the pager gets it as a Wayland string
	}
	memcpy(server->workspace_names[n - 1], value, length + 1);
	if (server->workspace_handles[n - 1] != nullptr) {
		wlr_ext_workspace_handle_v1_set_name(server->workspace_handles[n - 1], value);
	}
	return nullptr;
}

void workspace_output_added(struct server *server, struct wlr_output *output)
{
	if (server->workspace_group != nullptr) {
		wlr_ext_workspace_group_handle_v1_output_enter(server->workspace_group, output);
	}
}

void workspace_output_removed(struct server *server, struct wlr_output *output)
{
	if (server->workspace_group != nullptr) {
		wlr_ext_workspace_group_handle_v1_output_leave(server->workspace_group, output);
	}
}

bool workspace_init(struct server *server)
{
	server->workspace_manager = wlr_ext_workspace_manager_v1_create(server->display, 1);
	if (server->workspace_manager == nullptr) {
		wlr_log(WLR_ERROR, "cannot create ext-workspace");
		return false;
	}
	server->workspace_group = wlr_ext_workspace_group_handle_v1_create(server->workspace_manager, 0);
	if (server->workspace_group == nullptr) {
		wlr_log(WLR_ERROR, "cannot create the workspace group");
		return false;
	}
	// The notice goes above everything but the lock screen (created later, so above it).
	server->notice_layer = wlr_scene_tree_create(&server->scene->tree);
	server->notice_timer = wl_event_loop_add_timer(wl_display_get_event_loop(server->display),
		notice_timeout, server);
	if (server->notice_layer == nullptr || server->notice_timer == nullptr) {
		wlr_log(WLR_ERROR, "cannot create the workspace notice");
		return false;
	}
	server->workspace_notice_ms = 1000; // safeguard; workspace.notice_ms changes it
	server->workspace_count = WORKSPACE_COUNT; // safeguard; workspace.count changes it
	for (int i = 0; i < WORKSPACE_COUNT; i++) {
		char *name = server->workspace_names[i];
		snprintf(name, sizeof(server->workspace_names[i]), "%d", i + 1); // safeguard; workspace.N.name
		if (!workspace_create(server, i)) {
			return false;
		}
	}
	server->workspace_commit.notify = workspace_commit;
	wl_signal_add(&server->workspace_manager->events.commit, &server->workspace_commit);
	workspace_update(server);
	return true;
}

void workspace_finish(struct server *server)
{
	if (server->notice_timer != nullptr) {
		wl_event_source_remove(server->notice_timer);
		server->notice_timer = nullptr;
	}
	server->notice = nullptr; // destroyed with the scene
	if (server->workspace_manager == nullptr) {
		return;
	}
	wl_list_remove(&server->workspace_commit.link);
	server->workspace_manager = nullptr;
	server->workspace_group = nullptr;
}
