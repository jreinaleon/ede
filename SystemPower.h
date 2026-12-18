// SPDX-FileCopyrightText: 2008-2026 EDE Authors
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * Evoke, head honcho of everything
 * Part of Equinox Desktop Environment (EDE).
 * Copyright (c) 2008-2026 EDE Authors.
 *
 * This program is licensed under terms of the 
 * GNU General Public License version 2 or newer.
 * See COPYING for details.
 */

#ifndef __SYSTEMPOWER_H__
#define __SYSTEMPOWER_H__

/*
 * Restart or power off the computer through systemd-logind (org.freedesktop.login1 on the
 * system bus). If logind says the action is not allowed or cannot be reached, the user is
 * asked whether to try the shutdown command instead. 'before_action', if given, is called
 * once the request was accepted (evoke uses it to close the session programs).
 * Returns true if the request was accepted.
 */
bool system_power_action(bool restart, void (*before_action)(void));

/* broadcast org.equinoxproject.Shutdown on the session bus, so EDE programs can save and quit */
void send_ede_quit_signal(void);

#endif
