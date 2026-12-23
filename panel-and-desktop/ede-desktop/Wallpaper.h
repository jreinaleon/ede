// SPDX-FileCopyrightText: 2006-2013 Sanel Zukan
// SPDX-License-Identifier: GPL-2.0-or-later

/*
 *
 * Copyright (C) 2006-2013 Sanel Zukan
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

#ifndef __WALLPAPER_H__
#define __WALLPAPER_H__

#include <FL/Fl_Box.H>
#include <edelib/edelib-global.h>
#include <string.h>
#include <memory>
#include <string>

enum {
	WALLPAPER_CENTER,
	WALLPAPER_STRETCH,
	WALLPAPER_TILE
};

class Fl_Image;

class Wallpaper : public Fl_Box { 
private:
	int       state;
	std::unique_ptr<Fl_Image> scaled; /* the stretched or tiled copy being shown, if any */
	std::string wpath;

public:
	Wallpaper(int X, int Y, int W, int H) : Fl_Box(X, Y, W, H),
		state(WALLPAPER_CENTER) { }
	~Wallpaper();

	bool load(const char *path, int s);

	void draw(void);
	int handle(int event);
	void resize(int X, int Y, int W, int H);
};

#endif
