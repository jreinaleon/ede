// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// Built into every game when ede-core is there: the "rounded corners" setting of EDE.
// A static object, so that no game has to call anything.

#include <edelib/Rounded.h>

namespace {

struct Rounded {
    Rounded() { edelib::rounded_corners_from_settings(); }
} rounded;

}  // namespace
