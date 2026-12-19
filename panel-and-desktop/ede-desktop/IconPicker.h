// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 * Icon picker for the launcher dialog
 * Copyright (C) 2026 Jose Reina Leon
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
 */

#ifndef __ICONPICKER_H__
#define __ICONPICKER_H__

#include <functional>
#include <string>

/*
 * Called with the chosen icon: a theme icon name (no directory, no extension), or the full
 * path of a file picked with Browse. Not called when the picker is cancelled.
 */
using IconPickedFn = std::function<void(const std::string &icon)>;

/*
 * Show the icon picker. It is not modal and returns at once: the icons of the theme are
 * listed by name and drawn as they scroll into view, a few at a time from an idle callback,
 * so the desktop keeps running while it is open. Calling it again while it is open raises it
 * and replaces the callback.
 */
void icon_picker_show(IconPickedFn done);

/* Bring the picker to the front, if open. */
void icon_picker_raise(void);

/* Close the picker, if open, without calling its callback. */
void icon_picker_hide(void);

#endif
