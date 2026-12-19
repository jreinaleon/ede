/*
 *
 * Window utils
 * Copyright (c) 1998-2006 by Bill Spitzak and others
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

#include <edelib/WindowUtils.h>

#include <FL/Fl.H>
#include <FL/Fl_Window.H>

namespace edelib {

void window_center_on_screen(Fl_Window *win) {
	int X, Y, W, H;
	Fl::screen_xywh(X, Y, W, H);
	win->position(X + W/2 - win->w()/2, Y + H/2 - win->h()/2);
}

}
