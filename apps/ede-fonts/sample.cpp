// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "sample.h"

#include <edelib/Nls.h>

#include <FL/Fl.H>
#include <FL/Fl_RGB_Image.H>
#include <FL/Fl_Window.H>
#include <FL/platform.H>
#include <FL/fl_draw.H>

#include <fontconfig/fontconfig.h>
#include <fontconfig/fcfreetype.h>
#include <pango/pangocairo.h>
#include <pango/pangofc-fontmap.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace {
constexpr int MARGIN = 10, SPACING = 8;
constexpr int SIZES[] = {10, 12, 14, 18, 24, 36, 48, 72};
constexpr int TEXT_SIZE = 20;
constexpr int MAX_HEIGHT = 4000;
constexpr std::size_t SYMBOLS = 80;
constexpr const char *SCALE_BITMAPS = "/etc/fonts/conf.d/10-scale-bitmap-fonts.conf";
}  // namespace

// a font map that knows one file, and the description that picks the face in it
struct Sample::Font {
	PangoFontMap *map = nullptr;
	PangoFontDescription *desc = nullptr;

	explicit Font(const fonts::Face &face) {
		FcConfig *config = FcConfigCreate();
		if (!config) return;
		// the system's rule that brings bitmap color fonts (emoji) to the size asked for
		FcConfigParseAndLoad(config, reinterpret_cast<const FcChar8 *>(SCALE_BITMAPS), FcFalse);
		FcConfigAppFontAddFile(config, reinterpret_cast<const FcChar8 *>(face.file.c_str()));
		int count = 0;
		if (FcPattern *p = FcFreeTypeQuery(reinterpret_cast<const FcChar8 *>(face.file.c_str()),
		                                   static_cast<unsigned>(face.index), nullptr, &count)) {
			desc = pango_fc_font_description_from_pattern(p, FALSE);
			FcPatternDestroy(p);
		}
		map = pango_cairo_font_map_new_for_font_type(CAIRO_FONT_TYPE_FT);
		if (map) pango_fc_font_map_set_config(PANGO_FC_FONT_MAP(map), config);
		FcConfigDestroy(config);  // the map keeps its own reference
	}
	~Font() {
		if (desc) pango_font_description_free(desc);
		if (map) g_object_unref(map);
	}
	Font(const Font &) = delete;
	Font &operator=(const Font &) = delete;
};

Sample::Sample(int x, int y, int w, int h) : Fl_Widget(x, y, w, h) {}
Sample::~Sample() = default;

void Sample::show_face(const fonts::Face *face, const std::string &user_text) {
	font.reset();
	image.reset();
	title.clear();
	text.clear();
	letters.clear();
	if (face) {
		font = std::make_unique<Font>(*face);
		title = fonts::printable(face->family + "  " + face->style);
		const std::string standard = _("The quick brown fox jumps over the lazy dog. 0123456789");
		const std::string alphabet =
		    "abcdefghijklmnopqrstuvwxyz\nABCDEFGHIJKLMNOPQRSTUVWXYZ\n0123456789 .,:;!?'\"()[]{}@#&%+-*/=<>";
		if (!user_text.empty()) text = user_text;
		if (fonts::covers(*face, "abcdefghijklmnopqrstuvwxyzABCXYZ")) {
			letters = alphabet;
			if (text.empty()) text = standard;
		} else {
			// a symbol font or one for another script: its own characters
			letters = fonts::some_characters(*face, SYMBOLS);
			if (text.empty()) text = fonts::some_characters(*face, 16);
		}
		title_covered = fonts::covers(*face, title);
		ellipsis = fonts::covers(*face, "\u2026");
		// the boxes Pango draws for a missing character are enormous in a bitmap color font
		if (fonts::details(*face).color) {
			letters = fonts::only_covered(*face, letters);
			text = fonts::only_covered(*face, text);
		}
	}
	redraw();
}

// lays the sheet out, and draws it when `keep`; returns the height in FLTK units
int Sample::render(int width, float factor, bool keep) {
	if (!font || !font->map || !font->desc || width <= 2 * MARGIN) return 0;
	const int pw = std::max(1, static_cast<int>(std::lround(width * factor)));

	using Context = std::unique_ptr<PangoContext, void (*)(gpointer)>;
	using Layout = std::unique_ptr<PangoLayout, void (*)(gpointer)>;
	struct Block { Layout layout; int y, label; };
	const Context context(pango_font_map_create_context(font->map), g_object_unref);
	std::vector<Block> blocks;
	int y = MARGIN;
	// `own` is false for a title the face has no letters for: the desktop's font then
	const Context plain(pango_font_map_create_context(pango_cairo_font_map_get_default()), g_object_unref);
	auto add = [&](const std::string &s, int size, int label, bool own = true) {
		Layout owned(pango_layout_new(own ? context.get() : plain.get()), g_object_unref);
		PangoLayout *layout = owned.get();
		PangoFontDescription *d = own ? pango_font_description_copy(font->desc)
		                              : pango_font_description_from_string("Sans");
		pango_font_description_set_absolute_size(d, size * factor * PANGO_SCALE);
		pango_layout_set_font_description(layout, d);
		pango_font_description_free(d);
		PangoAttrList *attrs = pango_attr_list_new();
		pango_attr_list_insert(attrs, pango_attr_fallback_new(FALSE));
		if (own) pango_layout_set_attributes(layout, attrs);
		pango_attr_list_unref(attrs);
		pango_layout_set_width(layout, static_cast<int>((width - 2 * MARGIN - (label ? 30 : 0)) * factor) * PANGO_SCALE);
		pango_layout_set_wrap(layout, PANGO_WRAP_WORD_CHAR);
		// each size on one line, cut at the edge
		if (label && ellipsis) pango_layout_set_ellipsize(layout, PANGO_ELLIPSIZE_END);
		else if (label) pango_layout_set_width(layout, -1);
		pango_layout_set_text(layout, s.c_str(), static_cast<int>(s.size()));
		int h = 0;
		pango_layout_get_pixel_size(layout, nullptr, &h);
		const int logical = static_cast<int>(std::ceil(h / factor));
		if (y + logical > MAX_HEIGHT) return;
		blocks.push_back({std::move(owned), y, label});
		y += logical + SPACING;
	};
	add(title, TEXT_SIZE + 8, 0, title_covered);
	add(letters, TEXT_SIZE, 0);
	y += SPACING;
	std::string line = text;
	std::ranges::replace(line, '\n', ' ');
	for (int size : SIZES) add(line, size, size);
	const int height = y + MARGIN - SPACING;

	const int ph = std::max(1, static_cast<int>(std::lround(height * factor)));
	cairo_surface_t *surface = keep ? cairo_image_surface_create(CAIRO_FORMAT_RGB24, pw, ph) : nullptr;
	if (surface && cairo_surface_status(surface) == CAIRO_STATUS_SUCCESS) {
		cairo_t *cr = cairo_create(surface);
		uchar br, bg, bb, fr, fg, fb;
		Fl::get_color(FL_BACKGROUND2_COLOR, br, bg, bb);
		Fl::get_color(FL_FOREGROUND_COLOR, fr, fg, fb);
		cairo_set_source_rgb(cr, br / 255.0, bg / 255.0, bb / 255.0);
		cairo_paint(cr);
		cairo_set_source_rgb(cr, fr / 255.0, fg / 255.0, fb / 255.0);
		for (const Block &b : blocks) {
			const int x = MARGIN + (b.label ? 30 : 0);
			if (b.label) {
				// the size, in the desktop's font, level with the first line
				const Layout owned(pango_cairo_create_layout(cr), g_object_unref);
				PangoLayout *number = owned.get();
				PangoFontDescription *d = pango_font_description_from_string("Sans");
				pango_font_description_set_absolute_size(d, 11 * factor * PANGO_SCALE);
				pango_layout_set_font_description(number, d);
				pango_font_description_free(d);
				const std::string n = std::to_string(b.label);
				pango_layout_set_text(number, n.c_str(), -1);
				cairo_move_to(cr, MARGIN * factor,
				              b.y * factor + (pango_layout_get_baseline(b.layout.get()) - pango_layout_get_baseline(number)) / PANGO_SCALE);
				pango_cairo_show_layout(cr, number);
			}
			cairo_move_to(cr, x * factor, b.y * factor);
			pango_cairo_update_layout(cr, b.layout.get());
			pango_cairo_show_layout(cr, b.layout.get());
		}
		cairo_destroy(cr);
		cairo_surface_flush(surface);
		const int stride = cairo_image_surface_get_stride(surface);
		const unsigned char *data = cairo_image_surface_get_data(surface);
		std::unique_ptr<uchar[]> rgb(new uchar[static_cast<std::size_t>(pw) * ph * 3]);
		uchar *out = rgb.get();
		for (int row = 0; row < ph; row++) {
			const auto *in = reinterpret_cast<const uint32_t *>(data + static_cast<std::size_t>(row) * stride);
			for (int col = 0; col < pw; col++) {
				*out++ = static_cast<uchar>(in[col] >> 16);
				*out++ = static_cast<uchar>(in[col] >> 8);
				*out++ = static_cast<uchar>(in[col]);
			}
		}
		image = std::make_unique<Fl_RGB_Image>(rgb.get(), pw, ph, 3);
		image->alloc_array = 1; // the image frees the pixels from here on
		rgb.release();
		image->scale(width, height, 0, 1);
	}
	if (surface) cairo_surface_destroy(surface);
	return height;
}

int Sample::needed_height() { return render(w(), 1.0f, false); }

void Sample::draw() {
	fl_rectf(x(), y(), w(), h(), FL_BACKGROUND2_COLOR);
	if (!font) return;
	// pixels per FLTK unit, so that the letters are sharp on any screen
	float factor = 1;
	if (Fl_Window *top = top_window()) {
		factor = Fl::screen_scale(top->screen_num());
		if (fl_wl_display() && top->shown()) factor *= static_cast<float>(std::max(1, fl_wl_buffer_scale(top)));
	}
	if (!image || image->w() != w() || factor != scale) {
		scale = factor;
		image.reset();
		render(w(), factor, true);
	}
	if (image) image->draw(x(), y());
}
