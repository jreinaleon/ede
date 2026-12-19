// SPDX-License-Identifier: GPL-2.0-or-later
// The IPC socket (docs/08-compositor.md, section 6): $XDG_RUNTIME_DIR/ede-compositor-$WAYLAND_DISPLAY.sock,
// mode 0600, only the same user, served from the Wayland event loop.
#pragma once

#include <stdbool.h>

struct server;

// `display` is the name of the Wayland socket (WAYLAND_DISPLAY). Returns false and logs why
// when the socket cannot be made; the compositor then goes on with the safeguards.
bool ipc_init(struct server *server, const char *display);
void ipc_finish(struct server *server);
