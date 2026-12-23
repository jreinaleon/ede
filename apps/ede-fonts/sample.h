// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// The sheet that shows a face, drawn from its own file: installed or not, with no
// substitute from another font.

#pragma once

#include "fonts.h"

#include <FL/Fl_Widget.H>

#include <memory>
#include <string>

class Fl_RGB_Image;

class Sample : public Fl_Widget {
public:
	Sample(int x, int y, int w, int h);
	~Sample() override;

	// shows a face with a text (the user's, or empty for the default); nullptr shows nothing
	void show_face(const fonts::Face *face, const std::string &text);
	// the height the sheet needs at the current width
	int needed_height();
	void draw() override;

private:
	struct Font;
	std::unique_ptr<Font> font;
	std::unique_ptr<Fl_RGB_Image> image;
	std::string title, text, letters;
	float scale = 0;
	bool title_covered = true, ellipsis = true;

	int render(int width, float factor, bool keep);
};
