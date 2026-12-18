// SPDX-FileCopyrightText: 2026 EDE Authors
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * Workspaces from the Wayland compositor (ext-workspace-v1)
 * Copyright (C) 2026 EDE Authors
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 */

#ifndef __WAYLANDWORKSPACES_H__
#define __WAYLANDWORKSPACES_H__

#include <string>
#include <vector>

/*
 * Under a compositor that offers ext_workspace_manager_v1 (labwc >= 0.8.3, sway, niri...)
 * the pager takes the workspaces from that protocol; without it the pager hides.
 * 'changed' runs in the FLTK loop after each batch of changes from the compositor.
 */
bool wl_workspaces_start(void (*changed)(void *data), void *data);
void wl_workspaces_stop(void);

struct WlWorkspace {
	std::string name;
	bool        active;
};

/* visible workspaces, in the compositor's order */
std::vector<WlWorkspace> wl_workspaces_list(void);

/* activates the n-th workspace of wl_workspaces_list() */
void wl_workspaces_activate(int n);

#endif
