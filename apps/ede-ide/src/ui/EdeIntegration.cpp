// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "EdeIntegration.h"

#include "ede-ide-config.h"

#if HAVE_EDELIB
#include <edelib/Db.h>
#endif

namespace glimmer {

std::string ede_preferred_terminal() {
#if HAVE_EDELIB
    // Same key as ede-launch.
    edelib::Db db;
    if (db.open_default())
        return db.get("preferred.terminal", "");
#endif
    return {};
}

}  // namespace glimmer
