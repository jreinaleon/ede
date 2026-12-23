// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef EDE_REMOTE_VIEWER_H
#define EDE_REMOTE_VIEWER_H

#include "connection.h"

// The window of one VNC session, run in a process of its own. Returns the exit status.
int run_viewer(const remote::Connection &c);

#endif
