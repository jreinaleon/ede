// SPDX-License-Identifier: GPL-2.0-or-later
// ext-workspace-v1: the workspaces for the pager. There is one group (all the outputs show
// the same workspace) and WORKSPACE_COUNT workspaces; the pager may ask to activate one.
// Nothing can be created, removed or reassigned: the number is fixed.

#include <stdio.h>

#include <wlr/types/wlr_output.h>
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
		for (int i = 0; i < WORKSPACE_COUNT; i++) {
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
	for (int i = 0; i < WORKSPACE_COUNT; i++) {
		wlr_ext_workspace_handle_v1_set_active(server->workspace_handles[i], i == server->workspace);
	}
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
	for (int i = 0; i < WORKSPACE_COUNT; i++) {
		char name[16];
		snprintf(name, sizeof(name), "%d", i + 1);
		struct wlr_ext_workspace_handle_v1 *handle = wlr_ext_workspace_handle_v1_create(
			server->workspace_manager, name,
			EXT_WORKSPACE_HANDLE_V1_WORKSPACE_CAPABILITIES_ACTIVATE);
		if (handle == nullptr) {
			wlr_log(WLR_ERROR, "cannot create workspace %d", i + 1);
			return false;
		}
		const uint32_t coordinate = (uint32_t)i;
		wlr_ext_workspace_handle_v1_set_name(handle, name);
		wlr_ext_workspace_handle_v1_set_coordinates(handle, &coordinate, 1);
		wlr_ext_workspace_handle_v1_set_group(handle, server->workspace_group);
		server->workspace_handles[i] = handle;
	}
	server->workspace_commit.notify = workspace_commit;
	wl_signal_add(&server->workspace_manager->events.commit, &server->workspace_commit);
	workspace_update(server);
	return true;
}

void workspace_finish(struct server *server)
{
	if (server->workspace_manager == nullptr) {
		return;
	}
	wl_list_remove(&server->workspace_commit.link);
	server->workspace_manager = nullptr;
	server->workspace_group = nullptr;
}
