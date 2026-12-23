// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: LGPL-2.0-or-later

#include <memory>
#include <edelib/IconLoader.h>
#include <edelib/ToolBar.h>

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_SVG_Image.H>
#include <FL/Fl_Shared_Image.H>
#include <FL/fl_draw.H>

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

namespace edelib {

namespace {

constexpr int BUTTON_W = 30;
constexpr int BUTTON_H = ToolBar::HEIGHT - 4;
constexpr int ICON = 22;
constexpr int MARGIN = 4;
constexpr int GAP = 2;

// the width a button needs for its label and its icon
int fit(const Fl_Widget *w) {
	int width = 0, height = 0;
	fl_font(w->labelfont(), w->labelsize());
	fl_measure(w->label(), width, height);
	if(w->image())
		width += w->image()->w() + 4;
	return std::max(BUTTON_W, width + 14);
}

// Symbolic icons (Papirus and others) paint with "currentColor" and a style sheet, which FLTK's
// SVG reader does not know: the text colour of the widget is written in its place, and the
// accent classes of the style sheet keep their own colour.
void paint(std::string &svg, Fl_Color foreground) {
	unsigned char r = 0, g = 0, b = 0;
	Fl::get_color(foreground, r, g, b);
	char text[8];
	std::snprintf(text, sizeof text, "#%02x%02x%02x", r, g, b);

	static const std::string current = "currentColor";
	for(auto at = svg.find(current); at != std::string::npos; at = svg.find(current, at)) {
		std::string colour = text;
		const auto open = svg.rfind('<', at), close = svg.find('>', at);
		if(open != std::string::npos && close != std::string::npos) {
			const std::string element = svg.substr(open, close - open);
			const auto name = element.find("class=\"ColorScheme-");
			if(name != std::string::npos) {
				const auto from = name + 7;
				const std::string cls = element.substr(from, element.find('"', from) - from);
				const auto rule = svg.find("." + cls);
				const auto hash = rule == std::string::npos ? rule : svg.find('#', rule);
				if(cls != "ColorScheme-Text" && hash != std::string::npos)
					colour = svg.substr(hash, 7);
			}
		}
		svg.replace(at, current.size(), colour);
	}
}

// the icon file as an image of the widget's own, so reloading the theme cannot take it away
Fl_Image *load(const std::string &path, Fl_Color foreground) {
	if(path.ends_with(".svg")) {
		std::ifstream in(path, std::ios::binary);
		std::string svg{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
		paint(svg, foreground);
		auto image = std::make_unique<Fl_SVG_Image>(nullptr, svg.c_str());
		if(!image->fail())
			return image.release();
		return nullptr;
	}
	Fl_Shared_Image *shared = Fl_Shared_Image::get(path.c_str());
	if(!shared)
		return nullptr;
	Fl_Image *image = shared->copy();
	shared->release();
	return image;
}

} // namespace

bool button_icon(Fl_Widget *w, const char *name, int size) {
	if(!w || !name)
		return false;
	// a program whose windows are plain FLTK ones has not loaded the theme yet
	if(!IconLoader::inited()) {
		fl_register_images();
		IconLoader::init();
	}
	// only the theme: a file of that name in the current directory must not be picked up
	const std::string path = IconLoader::get_path(name, size <= 16 ? ICON_SIZE_TINY : ICON_SIZE_SMALL);
	if(path.empty())
		return false;
	Fl_Image *image = load(path, w->labelcolor());
	if(!image)
		return false;
	image->scale(size, size, 1, 1);
	Fl_Image *grey = image->copy();
	grey->inactive();
	grey->scale(size, size, 1, 1);
	w->bind_image(image);
	w->bind_deimage(grey);
	w->align(w->align() | FL_ALIGN_IMAGE_NEXT_TO_TEXT);
	w->redraw();
	return true;
}

ToolBar::ToolBar(int X, int Y, int W) : Fl_Group(X, Y, W, HEIGHT), next_(X + MARGIN) {
	box(FL_FLAT_BOX);
}

Fl_Button *ToolBar::button(int width, const char *tip, Fl_Callback *callback, void *data) {
	auto *b = new Fl_Button(next_, y() + 2, width, BUTTON_H);
	b->box(FL_FLAT_BOX);
	b->down_box(FL_DOWN_BOX);
	b->clear_visible_focus();
	b->copy_tooltip(tip);
	if(callback)
		b->callback(callback, data);
	return b;
}

Fl_Button *ToolBar::add(const char *icon, const char *tip, Fl_Callback *callback, void *data,
                        const char *fallback) {
	Fl_Button *b = button(BUTTON_W, tip, callback, data);
	if(!button_icon(b, icon, ICON)) {
		b->copy_label(fallback ? fallback : tip);
		b->size(fit(b), BUTTON_H);
	}
	next_ += b->w() + GAP;
	return b;
}

Fl_Button *ToolBar::add_text(const char *label, const char *tip, Fl_Callback *callback, void *data,
                             const char *icon) {
	Fl_Button *b = button(BUTTON_W, tip, callback, data);
	b->copy_label(label);
	button_icon(b, icon);
	b->size(fit(b), BUTTON_H);
	next_ += b->w() + GAP;
	return b;
}

void ToolBar::gap() { next_ += 4 * GAP; }

int ToolBar::take(int width) {
	const int at = next_;
	next_ += width + GAP;
	return at;
}

void ToolBar::finish() {
	auto *rest = new Fl_Box(next_, y(), std::max(1, x() + w() - next_ - MARGIN), HEIGHT);
	resizable(rest);
	end();
}

} // namespace edelib
