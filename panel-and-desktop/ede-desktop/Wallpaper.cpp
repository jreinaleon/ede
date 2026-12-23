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

#include <algorithm>
#include <cstddef>
#include <FL/Fl_Group.H>
#include <FL/Fl_Shared_Image.H>
#include <FL/Fl_RGB_Image.H>
#include <FL/fl_draw.H>
#include <edelib/Debug.h>

#include "Wallpaper.h"

/*
 * 'orig' repeated until it covers the area, or nullptr when it is already large enough (or is
 * not a plain pixel image) and can be shown as it is.
 */
static std::unique_ptr<Fl_Image> create_tile(const Fl_Image *orig, int X, int Y, int W, int H) {
	/* don't tile large image */
	if(orig->w() >= W && orig->h() >= H)
		return nullptr;

	const int iw = orig->w(), ih = orig->h(), depth = orig->d();
	if(iw <= 0 || ih <= 0 || depth <= 0 || orig->count() != 1)
		return nullptr;

	const int tw = W + X - (X % iw);
	const int th = H + Y - (Y % ih);
	const uchar *src = reinterpret_cast<const uchar*>(orig->data()[0]);
	const std::size_t src_line = orig->ld() ? orig->ld() : iw * depth;

	std::unique_ptr<uchar[]> dest(new uchar[static_cast<std::size_t>(tw) * th * depth]);
	uchar *out = dest.get();

	for(int j = 0; j < th; j++) {
		const uchar *line = src + (j % ih) * src_line;
		for(int i = 0; i < tw; i++)
			out = std::copy_n(line + (i % iw) * depth, depth, out);
	}

	auto tiled = std::make_unique<Fl_RGB_Image>(dest.get(), tw, th, depth);
	tiled->alloc_array = 1; /* the image frees the pixels from here on */
	dest.release();
	return tiled;
}

Wallpaper::~Wallpaper() = default;

bool Wallpaper::load(const char *path, int s) {
	E_ASSERT(path != NULL);
	
	/* in case this function gets multiple calls */
	if(wpath == path && state == s)
		return true;

	Fl_Shared_Image *img = Fl_Shared_Image::get(path);
	E_RETURN_VAL_IF_FAIL(img != NULL, false);
	
	if(s != WALLPAPER_CENTER && s != WALLPAPER_TILE && s != WALLPAPER_STRETCH)
		s = WALLPAPER_CENTER;
	
	if(s == WALLPAPER_TILE) {
		std::unique_ptr<Fl_Image> tiled = create_tile(img->image(), x(), y(), w(), h());

		image(tiled ? tiled.get() : img);
		scaled = std::move(tiled);
	} else if(s == WALLPAPER_STRETCH && (img->w() != w() || img->h() != h())) {
		/*
		 * Copy the underlying image: in FLTK 1.4 Fl_Shared_Image::copy(W, H) returns
		 * another shared image that must be released, not deleted, and deleting it
		 * broke the image cache (the wallpaper vanished when it was stretched again).
		 */
		std::unique_ptr<Fl_Image> stretched(img->image()->copy(w(), h()));
		img->release();

		image(stretched.get());
		scaled = std::move(stretched);
	} else {
		image(img);
		scaled.reset();
	}

	/* set root pixmap for pseudo transparency */
	
	state = s;
	/* prevent self assignment or bad things will happen */
	if(wpath != path) wpath = path;

	return true;
}

void Wallpaper::draw(void) {
	E_RETURN_IF_FAIL(image() != NULL);

	int ix, iy, iw, ih;
	Fl_Image* im = image();

	iw = im->w();
	ih = im->h();

	E_RETURN_IF_FAIL(iw > 0 && ih > 0);

	if(state == WALLPAPER_CENTER) {
		ix = (w()/2) - (iw/2);
		iy = (h()/2) - (ih/2);
		ix += x();
		iy += y();
	} else {
		ix = x();
		iy = y();
	}

	im->draw(ix, iy);

}

int Wallpaper::handle(int event) {
	switch(event) {
		/* Route all DND events to parent (desktop), otherwise desktop will not get them if Wallpaper is visible */
		case FL_DND_ENTER:
		case FL_DND_DRAG:
		case FL_DND_LEAVE:
		case FL_DND_RELEASE:
		case FL_PASTE:
			return parent()->handle(event);
	}

	return 0;
}

void Wallpaper::resize(int X, int Y, int W, int H) {
	if(X == x() && Y == y() && W == w() && H == h())
		return;
	
	Fl_Box::resize(X, Y, W, H);
	if(image()) {
		/*
		 * It is safe to call 'load()' again, as Fl_Shared_Image::get() will cache successfully loaded image.
		 * Also benefit is that image transormations (scaling, tiling) will be done again on original image, so
		 * there will be no lost data.
		 *
		 * TODO: Fl_Shared_Image will eat a memory; this needs some investigation.
		 *
		 * load() does nothing when path and mode are unchanged, so forget the path first
		 * or the stretched or tiled image would keep the old size.
		 */
		std::string path = wpath;
		wpath.clear();
		load(path.c_str(), state);
	}
}
