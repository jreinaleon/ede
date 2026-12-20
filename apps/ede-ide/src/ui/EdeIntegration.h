// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Settings shared with the rest of EDE, read through edelib when the
// editor is built with it.
#pragma once

#include <string>

namespace glimmer {

// Preferred terminal of EDE ([Preferred] terminal in ede-launch.conf), or
// an empty string without edelib or when it is not set.
std::string ede_preferred_terminal();

}  // namespace glimmer
