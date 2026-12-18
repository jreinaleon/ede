/*
 *
 * Window utils
 * Copyright (c) 2009-2011 edelib authors
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this library. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef __EDELIB_WINDOWUTILS_H__
#define __EDELIB_WINDOWUTILS_H__

#include "edelib-global.h"

class Fl_Window;

namespace edelib {

/**
 * \ingroup widgets
 *
 * Center window on screen. It will take current window width and height and, including screen size, calculate correct
 * position and set window on it. The best way is to call this function before window <em>show()</em>.
 */
void window_center_on_screen(Fl_Window* win);

}
#endif
