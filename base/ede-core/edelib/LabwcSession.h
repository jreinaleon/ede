/*
 * Helpers for the labwc Wayland session
 * Copyright (c) 2026 edelib authors
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this library. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef __EDELIB_LABWCSESSION_H__
#define __EDELIB_LABWCSESSION_H__

#include "edelib-global.h"
#include <string>

namespace edelib {

/**
 * \defgroup labwc labwc session helpers
 * Small helpers used by EDE programs running inside a labwc Wayland session,
 * where settings that X11 kept in the server (keyboard layout and the like)
 * live in labwc's configuration instead.
 */

/**
 * \ingroup labwc
 * Returns true when running in a Wayland session (WAYLAND_DISPLAY is set).
 */
EDELIB_API bool wayland_session(void);

/**
 * \ingroup labwc
 * Path of the user's labwc environment file ($XDG_CONFIG_HOME/labwc/environment).
 */
EDELIB_API std::string labwc_environment_path(void);

/**
 * \ingroup labwc
 * Reads <i>name</i> from the user's labwc environment file. Returns false if the
 * file or the variable does not exist.
 */
EDELIB_API bool labwc_environment_get(const char *name, std::string &value);

/**
 * \ingroup labwc
 * Sets <i>name</i>=<i>value</i> in the user's labwc environment file, keeping the
 * other lines; creates the file (and its directory) if needed.
 */
EDELIB_API bool labwc_environment_set(const char *name, const char *value);

/**
 * \ingroup labwc
 * Asks the running labwc to reload its configuration (SIGHUP to LABWC_PID).
 * Returns false when not running under labwc.
 */
EDELIB_API bool labwc_reconfigure(void);

/**
 * \ingroup labwc
 * Keyboard layout of the Wayland session: XKB_DEFAULT_LAYOUT from the labwc
 * environment file, else from the process environment; only the first layout
 * of a list ("es,us" gives "es"). Empty if unknown.
 */
EDELIB_API std::string session_keyboard_layout(void);

}
#endif
