// SPDX-FileCopyrightText: 2026 EDE Authors
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * Taskbar windows from the Wayland compositor (wlr-foreign-toplevel-management)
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

#ifndef __WAYLANDTOPLEVELS_H__
#define __WAYLANDTOPLEVELS_H__

class Taskbar;

/*
 * The taskbar lists every window of the compositor, native Wayland and Xwayland alike, through
 * zwlr_foreign_toplevel_manager_v1 (labwc, sway, wayfire...). Returns false when the compositor
 * does not offer it.
 */
bool wl_toplevels_start(Taskbar *tb);
void wl_toplevels_stop(void);

/* actions on the window of a task button ('handle' is TaskButton::get_toplevel()) */
void wl_toplevel_activate(void *handle);
void wl_toplevel_close(void *handle);
void wl_toplevel_minimize(void *handle);
void wl_toplevel_toggle_maximize(void *handle);
bool wl_toplevel_is_minimized(void *handle);

#endif
