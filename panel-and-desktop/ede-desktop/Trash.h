// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef __EDE_DESKTOP_TRASH_H__
#define __EDE_DESKTOP_TRASH_H__

#include <string>

/*
 * The home trash of the freedesktop.org Trash specification ($XDG_DATA_HOME/Trash), the one
 * the GTK and Qt programs use. Files of other file systems are not handled.
 */

/* where the trashed files are; created if missing */
std::string trash_files_dir(void);

bool trash_has_items(void);

/* moves a file or folder to the trash; on failure 'error' says why */
bool trash_put(const std::string &path, std::string &error);

/* removes everything in the trash for good */
bool trash_empty(std::string &error);

#endif
