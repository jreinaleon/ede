/*
 * Helpers for the EDE compositor session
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

#ifndef __EDELIB_COMPOSITORSESSION_H__
#define __EDELIB_COMPOSITORSESSION_H__

#include "edelib-global.h"
#include <string>
#include <string_view>

namespace edelib {

/**
 * \defgroup compositor EDE compositor session helpers
 * Settings of the compositor (keyboard, pointer, window frames, key bindings) live in
 * the configuration database (Db). A program changes one with compositor_setting_set(),
 * which saves it in the user's database and tells the running compositor through its
 * IPC socket, so no restart is needed. Plan: ede/docs/08-compositor.md.
 */

/**
 * \ingroup compositor
 * Path of the IPC socket of the compositor of this session
 * ($XDG_RUNTIME_DIR/ede-compositor-$WAYLAND_DISPLAY.sock); empty if the environment
 * does not allow one.
 */
EDELIB_API std::string compositor_socket_path(void);

/**
 * \ingroup compositor
 * True when the session runs on the EDE compositor (its IPC socket can be reached).
 */
EDELIB_API bool compositor_session(void);

/**
 * \ingroup compositor
 * Sends one command line to the compositor and waits for the reply ("ok" or
 * "error REASON"; at most three seconds). Returns false if there is no connection or
 * the compositor refused the line; the reply goes to <i>reply</i> when it is not NULL.
 * Control characters in the line are refused.
 */
EDELIB_API bool compositor_command(const std::string &line, std::string *reply = NULL);

/**
 * \ingroup compositor
 * Keyboard of the system (what localectl shows; on Debian, Ubuntu and Mint it is
 * /etc/default/keyboard), else the XKB_DEFAULT_* variables. Fields are empty when unknown.
 */
struct EDELIB_API SystemKeyboard {
	std::string model;
	std::string layout;
	std::string variant;
	std::string options;
};

/**
 * \ingroup compositor
 * Reads the keyboard of the system from <i>path</i> (default /etc/default/keyboard).
 */
EDELIB_API SystemKeyboard system_keyboard(const char *path = NULL);

/**
 * \ingroup compositor
 * Value of a compositor setting: the user's, else the package's (Db), and for
 * keyboard.layout, keyboard.variant and keyboard.options, when neither has one, the
 * keyboard of the system. <i>fallback</i> if there is no value at all.
 */
EDELIB_API std::string compositor_setting(std::string_view key, std::string_view fallback = {});

/**
 * \ingroup compositor
 * Saves a setting in the user's database and sends it to the running compositor
 * (<tt>set KEY VALUE</tt>). Returns false if it could not be saved or the compositor
 * refused it; without a compositor session it is only saved.
 */
EDELIB_API bool compositor_setting_set(std::string_view key, std::string_view value);

}
#endif
