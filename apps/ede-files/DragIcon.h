// What travels under the pointer while files are dragged: the icon of the file and its name.
#pragma once

#include <string>

#include <FL/Fl.H>
#include <FL/fl_draw.H>
#include <FL/Fl_Image.H>
#include <FL/filename.H>
#include <FL/platform.H>

// Sets the icon of the next Fl::dnd(). image may be null; path is the file the pointer is on,
// count the number of files dragged.
inline void drag_icon(Fl_Image *image, const char *path, int count) {
	static Fl_Image *img;
	static std::string label;
	static int width, height;

	img = image;
	label = fl_filename_name(path);
	if (count > 1) label += " (+" + std::to_string(count - 1) + ")";

	width = 128;
	// a small icon sits under the pointer, in the middle of 32 px: the name stays clear of it
	const int top = img ? (img->h() > 32 ? img->h() : 32) + 2 : 0;
	height = top + 18;

	fl_wl_dnd_icon(width, height, [](void *) {
		const int at = img ? (img->h() > 32 ? img->h() : 32) + 2 : 0;
		if (img) img->draw((width - img->w()) / 2, img->h() < 32 ? (32 - img->h()) / 2 : 0);

		fl_font(FL_HELVETICA, 12);
		int w = 0, h = 0;
		fl_measure(label.c_str(), w, h, 0);
		w = w + 8 < width ? w + 8 : width;
		const int x = (width - w) / 2;
		fl_color(FL_SELECTION_COLOR);
		fl_rectf(x, at, w, 16);
		fl_color(fl_contrast(FL_FOREGROUND_COLOR, FL_SELECTION_COLOR));
		fl_push_clip(x, at, w, 16);
		fl_draw(label.c_str(), x + 4, at, w - 8, 16, FL_ALIGN_LEFT, 0, 0);
		fl_pop_clip();
	}, nullptr);
}
