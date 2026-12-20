// SPDX-FileCopyrightText: 2008-2011 EDE Authors
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 *
 * ede-crasher, a crash handler tool
 * Part of Equinox Desktop Environment (EDE).
 * Copyright (c) 2008-2011 EDE Authors.
 *
 * This program is licensed under terms of the 
 * GNU General Public License version 2 or newer.
 * See COPYING for details.
 */

#ifndef __GDBOUTPUT_H__
#define __GDBOUTPUT_H__

#include "TempFile.h"

bool gdb_output_generate(const char *path, TempFile &t, int pid = -1);

#endif
