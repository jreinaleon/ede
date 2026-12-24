// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Where the preferences are kept. With edelib: the ide.* keys of the EDE configuration
// database (ide.<group>.<name>, build commands ide.build.<language>.<which>). A build
// without edelib keeps them in ~/.config/ede/ede-ide.conf.
#pragma once

#include "IniFile.h"

namespace glimmer {

void load_preferences(IniFile &ini);
void store_preferences(const IniFile &ini);

}  // namespace glimmer
