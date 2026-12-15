/*
 * One instance of a program per user session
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

#ifndef __EDELIB_SINGLEINSTANCE_H__
#define __EDELIB_SINGLEINSTANCE_H__

#include "edelib-global.h"

namespace edelib {

/**
 * \ingroup widgets
 *
 * Called in the running instance with the arguments (without the program name) that a
 * second instance was started with, so it can show what was asked (a tab, a file...).
 */
typedef void (*SingleInstanceCallback)(int argc, const char *const *argv, void *data);

/**
 * \ingroup widgets
 *
 * Keep one instance of a program per user. Call it at the start of main(), before any window.
 *
 * The first instance gets true and keeps the claim until it exits (also if it crashes): it is
 * an abstract Unix socket named after the user and \e name, served from the FLTK loop.
 *
 * A later instance gets false and should exit at once. Before returning, it sends its
 * arguments (argv[1] onwards) to the running instance, which passes them to the callback of
 * single_instance_callback(), and asks the compositor to raise the window whose app_id is
 * \e name (wlr-foreign-toplevel-management: restore it if minimized and activate it). Without
 * that protocol the window is not raised.
 *
 * If the claim cannot be checked (socket error), it returns true: better two windows than none.
 *
 * \param name program name, as given to EDE_APPLICATION (it is also the app_id of its windows)
 * \param argc and \param argv from main()
 */
EDELIB_API bool single_instance(const char *name, int argc = 0, char **argv = 0);

/**
 * \ingroup widgets
 *
 * Set the function that receives the arguments of later instances; see single_instance().
 */
EDELIB_API void single_instance_callback(SingleInstanceCallback cb, void *data = 0);

/**
 * \ingroup widgets
 *
 * Ask the compositor to raise (restore if minimized, then activate) the windows with this
 * app_id and, if given, this title. A program cannot raise its own window on Wayland
 * without xdg-activation, which FLTK 1.4 lacks; this goes through
 * wlr-foreign-toplevel-management instead. Does nothing without that protocol.
 */
EDELIB_API void toplevel_raise(const char *app_id, const char *title = 0);

}

#endif
