// SPDX-FileCopyrightText: 2013 Sanel Zukan
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 *
 * Copyright (C) 2013 Sanel Zukan
 * 
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 * 
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 * 
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
 */

#ifndef __EDE_DESKTOP_GLOBAL_H__
#define __EDE_DESKTOP_GLOBAL_H__

#include <edelib/Db.h>

/* alias it so we don't have to use EDELIB_NS_PREPEND */
EDELIB_NS_USING_AS(Db, DesktopConfig)

#define EDE_DESKTOP_DAMAGE_CHILD_LABEL    0x10
#define EDE_DESKTOP_DAMAGE_OVERLAY        0x20
#define EDE_DESKTOP_DAMAGE_CLEAR_OVERLAY  0x30

#define EDE_DESKTOP_DESKTOP_EXT ".desktop"

#endif
