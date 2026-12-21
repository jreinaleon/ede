// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later
//
// _() for ede-calc, which also builds without ede-core (and so without edelib/Nls.h).

#ifndef EDE_CALC_TR_H
#define EDE_CALC_TR_H
#include <libintl.h>
#define _(s) gettext(s)
#endif
