// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// _() for ede-ide, which also builds without ede-core (and so without edelib/Nls.h).

#pragma once

#include <libintl.h>

#ifndef _
#define _(s) gettext(s)
#endif

#ifndef N_
#define N_(s) (s)
#endif
