// SPDX-License-Identifier: GPL-2.0-or-later
// Server-side window frames (xdg-decoration): a title bar with the title and the close,
// maximize and minimize buttons, and borders to resize by. The title bar is one ARGB
// buffer drawn with pixman and fcft; the other three sides are plain rectangles. With
// `decoration.rounded` the outer corners are cut: the top ones in the title bar buffer, the
// bottom ones as two small buffers. The client's surface is not touched. What the
// frame looks like (`decoration.*`) comes through the IPC; the values in `server.h` and
// here are only safeguards. Hit testing is geometric, from the same numbers that draw it.

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <drm_fourcc.h>
#include <fcft/fcft.h>
#include <pixman.h>
#include <wlr/interfaces/wlr_buffer.h>
#include <wlr/types/wlr_buffer.h>
#include <wlr/util/log.h>

#include "server.h"

// A pixel buffer in memory, for the title bar.
struct decor_buffer {
	struct wlr_buffer base;
	uint32_t *data;
	size_t stride;
};

static void decor_buffer_destroy(struct wlr_buffer *buffer)
{
	struct decor_buffer *self = wl_container_of(buffer, self, base);
	free(self->data);
	free(self);
}

static bool decor_buffer_access(struct wlr_buffer *buffer, uint32_t, void **data,
	uint32_t *format, size_t *stride)
{
	struct decor_buffer *self = wl_container_of(buffer, self, base);
	*data = self->data;
	*format = DRM_FORMAT_ARGB8888;
	*stride = self->stride;
	return true;
}

static void decor_buffer_end_access(struct wlr_buffer *) {}

static const struct wlr_buffer_impl decor_buffer_impl = {
	.destroy = decor_buffer_destroy,
	.begin_data_ptr_access = decor_buffer_access,
	.end_data_ptr_access = decor_buffer_end_access,
};

static struct decor_buffer *decor_buffer_create(int width, int height)
{
	if (width <= 0 || height <= 0 || width > 16384 || height > 512) {
		return nullptr;
	}
	struct decor_buffer *self = calloc(1, sizeof(*self));
	if (self == nullptr) {
		return nullptr;
	}
	self->stride = (size_t)width * 4;
	self->data = calloc((size_t)height, self->stride);
	if (self->data == nullptr) {
		free(self);
		return nullptr;
	}
	wlr_buffer_init(&self->base, &decor_buffer_impl, width, height);
	return self;
}

// Resizing is also grabbed this far outside the frame: the border alone is too thin to hit.
#define DECOR_GRAB 8
// A corner reaches at least this far along both sides, counted from the edge of the frame.
#define DECOR_CORNER 16

// The largest radius of a rounded corner, in logical pixels.
#define DECOR_RADIUS 8

struct decor {
	struct wlr_scene_tree *tree;
	struct wlr_scene_buffer *title;
	struct wlr_scene_buffer *corner[2]; // bottom left and right, only when rounded
	struct wlr_scene_rect *left, *right, *bottom;
	struct wlr_scene_rect *grab[4]; // invisible, around the frame: top, bottom, left, right
	// what the title bar was last drawn for
	int drawn_width, drawn_height;
	int border; // of the bottom corners, for their input
	bool drawn_active, drawn_maximized, drawn_has_max, drawn_has_min;
	char drawn_title[256];
	float drawn_scale;
	bool valid;
};

bool decor_parse_color(const char *text, uint32_t *argb)
{
	if (text[0] != '#' || strlen(text) != 7) {
		return false;
	}
	uint32_t value = 0;
	for (int i = 1; i < 7; i++) {
		char c = text[i];
		uint32_t digit;
		if (c >= '0' && c <= '9') {
			digit = (uint32_t)(c - '0');
		} else if (c >= 'a' && c <= 'f') {
			digit = (uint32_t)(c - 'a' + 10);
		} else if (c >= 'A' && c <= 'F') {
			digit = (uint32_t)(c - 'A' + 10);
		} else {
			return false;
		}
		value = value << 4 | digit;
	}
	*argb = 0xff000000u | value;
	return true;
}

// ---- what the frame is made of ----

bool decor_can_resize(const struct toplevel *toplevel)
{
	const struct wlr_xdg_toplevel_state *state = &toplevel->xdg_toplevel->current;
	bool fixed = state->min_width > 0 && state->min_width == state->max_width &&
		state->min_height > 0 && state->min_height == state->max_height;
	return !fixed;
}

// A dialog (it has a parent) and a window of fixed size get no maximize button.
bool decor_can_maximize(const struct toplevel *toplevel)
{
	return decor_can_resize(toplevel) && toplevel->xdg_toplevel->parent == nullptr;
}

static bool can_minimize(const struct toplevel *toplevel)
{
	return toplevel->xdg_toplevel->parent == nullptr;
}

struct decor_insets decor_insets(const struct toplevel *toplevel)
{
	struct decor_insets none = {};
	if (toplevel->decoration == nullptr || toplevel->fullscreen) {
		return none;
	}
	const struct decor_config *config = &toplevel->server->decor;
	if (toplevel->maximized) {
		return (struct decor_insets){.top = config->title_height};
	}
	return (struct decor_insets){.top = config->title_height, .left = config->border_width,
		.right = config->border_width, .bottom = config->border_width};
}

// Squares of the buttons in the coordinates of the title bar buffer (width, height).
static bool button_box(int width, int height, enum decor_part part, bool has_max, bool has_min,
	struct wlr_box *box)
{
	int pad = height / 6 < 2 ? 2 : height / 6;
	int size = height - 2 * pad;
	if (size < 6) {
		return false;
	}
	int x = width - pad - size;
	if (part == DECOR_MAXIMIZE) {
		if (!has_max) {
			return false;
		}
		x -= pad + size;
	} else if (part == DECOR_MINIMIZE) {
		if (!has_min) {
			return false;
		}
		x -= pad + size;
		if (has_max) {
			x -= pad + size;
		}
	}
	if (x < pad) {
		return false;
	}
	*box = (struct wlr_box){x, pad, size, size};
	return true;
}

static bool box_has(const struct wlr_box *box, int x, int y)
{
	return x >= box->x && y >= box->y && x < box->x + box->width && y < box->y + box->height;
}

struct decor_hit decor_hit(const struct toplevel *toplevel, double lx, double ly)
{
	struct decor_hit hit = {DECOR_NONE, 0};
	if (toplevel->decor == nullptr || !toplevel->decor->tree->node.enabled) {
		return hit;
	}
	struct decor_insets in = decor_insets(toplevel);
	struct wlr_box client = view_client_box(toplevel);
	int fw = client.width + in.left + in.right;
	int fh = client.height + in.top + in.bottom;
	int fx = (int)(lx - client.x) + in.left;
	int fy = (int)(ly - client.y) + in.top;
	int edge = toplevel->server->decor.border_width;
	bool resizable = !toplevel->maximized && decor_can_resize(toplevel) && edge > 0;
	int grab = resizable ? DECOR_GRAB : 0;
	if (lx < client.x - in.left - grab || ly < client.y - in.top - grab || fx >= fw + grab ||
	    fy >= fh + grab) {
		return hit;
	}
	if (fy >= in.top && fx >= in.left && fx < in.left + client.width && fy < in.top + client.height) {
		return hit; // the client area
	}
	// Buttons, in the title bar.
	if (fy < in.top) {
		bool has_max = decor_can_maximize(toplevel);
		bool has_min = can_minimize(toplevel);
		static const enum decor_part parts[] = {DECOR_CLOSE, DECOR_MAXIMIZE, DECOR_MINIMIZE};
		for (size_t i = 0; i < sizeof(parts) / sizeof(parts[0]); i++) {
			struct wlr_box box;
			if (button_box(fw, in.top, parts[i], has_max, has_min, &box) && box_has(&box, fx, fy)) {
				hit.part = parts[i];
				return hit;
			}
		}
	}
	// Borders: a corner reaches along both sides.
	if (resizable) {
		int corner = 3 * edge < DECOR_CORNER ? DECOR_CORNER : 3 * edge;
		uint32_t edges = 0;
		if (fx < edge) {
			edges |= WLR_EDGE_LEFT;
		} else if (fx >= fw - edge) {
			edges |= WLR_EDGE_RIGHT;
		}
		if (fy < edge) {
			edges |= WLR_EDGE_TOP;
		} else if (fy >= fh - edge) {
			edges |= WLR_EDGE_BOTTOM;
		}
		if ((edges & (WLR_EDGE_LEFT | WLR_EDGE_RIGHT)) && !(edges & (WLR_EDGE_TOP | WLR_EDGE_BOTTOM))) {
			if (fy < corner) {
				edges |= WLR_EDGE_TOP;
			} else if (fy >= fh - corner) {
				edges |= WLR_EDGE_BOTTOM;
			}
		} else if ((edges & (WLR_EDGE_TOP | WLR_EDGE_BOTTOM)) && !(edges & (WLR_EDGE_LEFT | WLR_EDGE_RIGHT))) {
			if (fx < corner) {
				edges |= WLR_EDGE_LEFT;
			} else if (fx >= fw - corner) {
				edges |= WLR_EDGE_RIGHT;
			}
		}
		if (edges != 0) {
			hit.part = DECOR_EDGE;
			hit.edges = edges;
			return hit;
		}
	}
	hit.part = fy < in.top ? DECOR_TITLE : DECOR_NONE;
	return hit;
}

// ---- drawing ----

static pixman_color_t to_pixman(uint32_t argb)
{
	pixman_color_t color = {
		.red = (uint16_t)(((argb >> 16) & 0xff) * 0x101),
		.green = (uint16_t)(((argb >> 8) & 0xff) * 0x101),
		.blue = (uint16_t)((argb & 0xff) * 0x101),
		.alpha = 0xffff,
	};
	return color;
}

static uint32_t mix(uint32_t a, uint32_t b, int percent_b)
{
	uint32_t out = 0xff000000u;
	for (int shift = 0; shift <= 16; shift += 8) {
		int ca = (int)((a >> shift) & 0xff);
		int cb = (int)((b >> shift) & 0xff);
		out |= (uint32_t)((ca * (100 - percent_b) + cb * percent_b) / 100) << shift;
	}
	return out;
}

static void fill(pixman_image_t *image, uint32_t argb, int x, int y, int w, int h)
{
	if (w <= 0 || h <= 0) {
		return;
	}
	pixman_color_t color = to_pixman(argb);
	pixman_box32_t box = {x, y, x + w, y + h};
	pixman_image_fill_boxes(PIXMAN_OP_SRC, image, &color, 1, &box);
}

static void outline(pixman_image_t *image, uint32_t argb, int x, int y, int w, int h, int t)
{
	fill(image, argb, x, y, w, t);
	fill(image, argb, x, y + h - t, w, t);
	fill(image, argb, x, y, t, h);
	fill(image, argb, x + w - t, y, t, h);
}

// A diagonal made of small squares: good enough at the size of a button.
static void diagonal(pixman_image_t *image, uint32_t argb, int x, int y, int size, bool down, int t)
{
	for (int i = 0; i < size; i++) {
		fill(image, argb, x + i, down ? y + i : y + size - 1 - i, t, t);
	}
}

static void draw_glyph_button(pixman_image_t *image, enum decor_part part, struct wlr_box box,
	uint32_t bg, uint32_t fg, bool maximized)
{
	fill(image, bg, box.x, box.y, box.width, box.height);
	int m = box.width / 4;
	int inner = box.width - 2 * m;
	int t = box.width >= 16 ? 2 : 1;
	switch (part) {
	case DECOR_CLOSE:
		diagonal(image, fg, box.x + m, box.y + m, inner, true, t);
		diagonal(image, fg, box.x + m, box.y + m, inner, false, t);
		break;
	case DECOR_MAXIMIZE:
		if (maximized) { // two overlapping squares: restore
			int d = inner / 4 + 1;
			outline(image, fg, box.x + m + d, box.y + m, inner - d, inner - d, t);
			outline(image, fg, box.x + m, box.y + m + d, inner - d, inner - d, t);
		} else {
			outline(image, fg, box.x + m, box.y + m, inner, inner, t);
		}
		break;
	case DECOR_MINIMIZE:
		fill(image, fg, box.x + m, box.y + box.height - m - t, inner, t);
		break;
	default:
		break;
	}
}

// Next code point of a UTF-8 string, 0 at the end; bad bytes give U+FFFD.
static uint32_t next_codepoint(const char **text, const char *end)
{
	const unsigned char *s = (const unsigned char *)*text;
	if ((const char *)s >= end || *s == 0) {
		return 0;
	}
	uint32_t cp = *s;
	int more = 0;
	if (cp < 0x80) {
		*text += 1;
		return cp;
	} else if ((cp & 0xe0) == 0xc0) {
		cp &= 0x1f;
		more = 1;
	} else if ((cp & 0xf0) == 0xe0) {
		cp &= 0x0f;
		more = 2;
	} else if ((cp & 0xf8) == 0xf0) {
		cp &= 0x07;
		more = 3;
	} else {
		*text += 1;
		return 0xfffd;
	}
	for (int i = 1; i <= more; i++) {
		if ((const char *)s + i >= end || (s[i] & 0xc0) != 0x80) {
			*text += i;
			return 0xfffd;
		}
		cp = cp << 6 | (s[i] & 0x3f);
	}
	*text += more + 1;
	return cp > 0x10ffff ? 0xfffd : cp;
}

// The title font for a scale: the same face at 96 dpi times the scale. Loaded when first needed.
static struct fcft_font *font_for_scale(struct server *server, float scale)
{
	int free_slot = -1;
	for (int i = 0; i < 4; i++) {
		if (server->decor_fonts[i] != nullptr && server->decor_font_scales[i] == scale) {
			return server->decor_fonts[i];
		}
		if (server->decor_fonts[i] == nullptr && free_slot < 0) {
			free_slot = i;
		}
	}
	if (free_slot < 0) { // four scales at once is more than any desktop has: start again
		for (int i = 0; i < 4; i++) {
			fcft_destroy(server->decor_fonts[i]);
			server->decor_fonts[i] = nullptr;
		}
		free_slot = 0;
	}
	char attributes[32];
	snprintf(attributes, sizeof(attributes), "dpi=%d", (int)(96.0f * scale + 0.5f));
	const char *names[] = {server->decor.font};
	struct fcft_font *font = fcft_from_name(1, names, attributes);
	if (font == nullptr) {
		if (!server->decor_font_failed) {
			wlr_log(WLR_ERROR, "cannot load the title font '%s': titles are drawn without text",
				server->decor.font);
		}
		server->decor_font_failed = true;
		return nullptr;
	}
	server->decor_fonts[free_slot] = font;
	server->decor_font_scales[free_slot] = scale;
	return font;
}

static int scaled(int value, float scale)
{
	return (int)((float)value * scale + 0.5f);
}

static void draw_text(struct fcft_font *font, pixman_image_t *image, const char *text, int x,
	int max_x, int height, uint32_t fg)
{
	if (font == nullptr || text[0] == '\0') {
		return;
	}
	pixman_color_t color = to_pixman(fg);
	pixman_image_t *source = pixman_image_create_solid_fill(&color);
	if (source == nullptr) {
		return;
	}
	int baseline = (height - font->height) / 2 + font->ascent;
	const char *end = text + strlen(text);
	for (uint32_t cp = next_codepoint(&text, end); cp != 0; cp = next_codepoint(&text, end)) {
		const struct fcft_glyph *glyph = fcft_rasterize_char_utf32(font, cp, FCFT_SUBPIXEL_NONE);
		if (glyph == nullptr) {
			continue;
		}
		if (x + glyph->advance.x > max_x) {
			break; // does not fit: the title is cut
		}
		if (pixman_image_get_format(glyph->pix) == PIXMAN_a8r8g8b8) {
			pixman_image_composite32(PIXMAN_OP_OVER, glyph->pix, nullptr, image, 0, 0, 0, 0,
				x + glyph->x, baseline - glyph->y, glyph->width, glyph->height);
		} else {
			pixman_image_composite32(PIXMAN_OP_OVER, source, glyph->pix, image, 0, 0, 0, 0,
				x + glyph->x, baseline - glyph->y, glyph->width, glyph->height);
		}
		x += glyph->advance.x;
	}
	pixman_image_unref(source);
}

// Draws the title bar into a buffer of `scale` times the logical size (width x height).
// Where the buttons are comes from the logical size, as in decor_hit(), so what is drawn is
// what is clicked.
static void draw_title_bar(struct toplevel *toplevel, struct decor_buffer *buffer, int width,
	int height, float scale, bool active, const char *title)
{
	struct server *server = toplevel->server;
	const struct decor_config *config = &server->decor;
	uint32_t bg = active ? config->active_bg : config->inactive_bg;
	uint32_t fg = active ? config->active_fg : config->inactive_fg;
	int pixel_width = scaled(width, scale);
	int pixel_height = scaled(height, scale);
	pixman_image_t *image = pixman_image_create_bits(PIXMAN_a8r8g8b8, pixel_width, pixel_height,
		buffer->data, (int)buffer->stride);
	if (image == nullptr) {
		return;
	}
	fill(image, bg, 0, 0, pixel_width, pixel_height);
	bool has_max = decor_can_maximize(toplevel);
	bool has_min = can_minimize(toplevel);
	uint32_t button_bg = mix(bg, fg, 18);
	int text_end = width;
	static const enum decor_part parts[] = {DECOR_CLOSE, DECOR_MAXIMIZE, DECOR_MINIMIZE};
	for (size_t i = 0; i < sizeof(parts) / sizeof(parts[0]); i++) {
		struct wlr_box box;
		if (!button_box(width, height, parts[i], has_max, has_min, &box)) {
			continue;
		}
		struct wlr_box pixels = {scaled(box.x, scale), scaled(box.y, scale),
			scaled(box.x + box.width, scale) - scaled(box.x, scale),
			scaled(box.y + box.height, scale) - scaled(box.y, scale)};
		draw_glyph_button(image, parts[i], pixels, button_bg, fg, toplevel->maximized);
		text_end = box.x;
	}
	int pad = height / 6 < 2 ? 2 : height / 6;
	draw_text(font_for_scale(server, scale), image, title, scaled(2 * pad, scale),
		scaled(text_end - pad, scale), pixel_height, fg);
	pixman_image_unref(image);
}

// Width in pixels of a line of text in a font (what draw_text would cover).
static int text_width(struct fcft_font *font, const char *text)
{
	int width = 0;
	const char *end = text + strlen(text);
	for (uint32_t cp = next_codepoint(&text, end); cp != 0; cp = next_codepoint(&text, end)) {
		const struct fcft_glyph *glyph = fcft_rasterize_char_utf32(font, cp, FCFT_SUBPIXEL_NONE);
		if (glyph != nullptr) {
			width += glyph->advance.x;
		}
	}
	return width;
}

struct wlr_buffer *decor_label(struct server *server, const char *text, float scale,
	int *width, int *height)
{
	// Twice the title size: it is read from across the screen, not next to a window.
	char attributes[32];
	snprintf(attributes, sizeof(attributes), "dpi=%d", (int)(2.0f * 96.0f * scale + 0.5f));
	const char *names[] = {server->decor.font};
	struct fcft_font *font = fcft_from_name(1, names, attributes);
	if (font == nullptr) {
		return nullptr; // decor_reload already said the font does not load
	}
	const struct decor_config *config = &server->decor;
	int pad = font->height / 2;
	int border = scaled(2, scale);
	int pixel_width = text_width(font, text) + 2 * pad + 2 * border;
	int pixel_height = font->height + 2 * pad + 2 * border;
	struct decor_buffer *buffer = decor_buffer_create(pixel_width, pixel_height);
	pixman_image_t *image = buffer == nullptr ? nullptr :
		pixman_image_create_bits(PIXMAN_a8r8g8b8, pixel_width, pixel_height, buffer->data,
			(int)buffer->stride);
	if (image == nullptr) {
		if (buffer != nullptr) {
			wlr_buffer_drop(&buffer->base);
		}
		fcft_destroy(font);
		return nullptr;
	}
	fill(image, config->active_bg, 0, 0, pixel_width, pixel_height);
	outline(image, mix(config->active_bg, config->active_fg, 40), 0, 0, pixel_width,
		pixel_height, border);
	draw_text(font, image, text, border + pad, pixel_width - border - pad + 1, pixel_height,
		config->active_fg);
	pixman_image_unref(image);
	fcft_destroy(font);
	*width = (int)((float)pixel_width / scale + 0.5f);
	*height = (int)((float)pixel_height / scale + 0.5f);
	return &buffer->base;
}

// The radius of the bottom corners: 0 for square ones. A corner of the client's surface must
// stay inside the curve, which a border of b pixels allows up to a radius of about 3.4 b.
static int bottom_radius(const struct decor_config *config, struct decor_insets in)
{
	if (!config->rounded || in.bottom <= 0) {
		return 0;
	}
	int radius = 3 * in.bottom;
	return radius > DECOR_RADIUS ? DECOR_RADIUS : radius;
}

// How much of the pixel at (x, y) is inside a corner of radius r whose circle has its centre
// at (cx, cy), from 0 to 1.
static float coverage(int x, int y, float cx, float cy, float r)
{
	float dx = (float)x + 0.5f - cx;
	float dy = (float)y + 0.5f - cy;
	float inside = r + 0.5f - sqrtf(dx * dx + dy * dy);
	return inside < 0.0f ? 0.0f : inside > 1.0f ? 1.0f : inside;
}

// Cuts the pixel (the buffers are premultiplied: every channel shrinks).
static void cut(uint32_t *pixel, float keep)
{
	uint32_t out = 0;
	for (int shift = 0; shift <= 24; shift += 8) {
		out |= (uint32_t)((float)((*pixel >> shift) & 0xff) * keep + 0.5f) << shift;
	}
	*pixel = out;
}

// One of the four corners of a buffer of width x height pixels.
static void round_corner(struct decor_buffer *buffer, int width, int height, int radius,
	bool right, bool bottom)
{
	float cx = right ? (float)(width - radius) : (float)radius;
	float cy = bottom ? (float)(height - radius) : (float)radius;
	for (int j = 0; j < radius && j < height; j++) {
		for (int i = 0; i < radius && i < width; i++) {
			int x = right ? width - 1 - i : i;
			int y = bottom ? height - 1 - j : j;
			uint32_t *pixel = (uint32_t *)((char *)buffer->data + (size_t)y * buffer->stride) + x;
			cut(pixel, coverage(x, y, cx, cy, (float)radius));
		}
	}
}

// The part of a corner buffer over the client's surface lets the pointer through to it.
// `border` is the border width; the client area is above and inwards of it.
static bool corner_accepts(struct wlr_scene_buffer *scene_buffer, double sx, double sy, bool right)
{
	const struct decor *decor = scene_buffer->node.data;
	int size = scene_buffer->dst_width;
	bool past_side = right ? sx >= size - decor->border : sx < decor->border;
	return past_side || sy >= size - decor->border;
}

static bool left_corner_accepts(struct wlr_scene_buffer *buffer, double *sx, double *sy)
{
	return corner_accepts(buffer, *sx, *sy, false);
}

static bool right_corner_accepts(struct wlr_scene_buffer *buffer, double *sx, double *sy)
{
	return corner_accepts(buffer, *sx, *sy, true);
}

// A bottom corner: a square of `size` logical pixels of border colour, round on the outside and
// clear where the client's surface is.
static void draw_corner(struct wlr_scene_buffer *node, int size, int border, float scale,
	uint32_t color, bool right)
{
	int pixels = scaled(size, scale);
	int edge = scaled(border, scale);
	struct decor_buffer *buffer = decor_buffer_create(pixels, pixels);
	if (buffer == nullptr) {
		wlr_log(WLR_ERROR, "cannot make a frame corner");
		return;
	}
	// the circle's centre is at the top, inwards: the client's area stays clear, the rest of
	// the square is frame as far as the curve
	float cx = right ? 0.0f : (float)pixels;
	for (int y = 0; y < pixels; y++) {
		uint32_t *row = (uint32_t *)((char *)buffer->data + (size_t)y * buffer->stride);
		for (int x = 0; x < pixels; x++) {
			bool client = y < pixels - edge && (right ? x < pixels - edge : x >= edge);
			if (!client) {
				row[x] = color;
				cut(&row[x], coverage(x, y, cx, 0.0f, (float)pixels));
			}
		}
	}
	wlr_scene_buffer_set_buffer(node, &buffer->base);
	wlr_scene_buffer_set_dest_size(node, size, size);
	wlr_buffer_drop(&buffer->base);
}

static void set_rect(struct wlr_scene_rect *rect, int x, int y, int w, int h, uint32_t argb)
{
	wlr_scene_node_set_position(&rect->node, x, y);
	wlr_scene_rect_set_size(rect, w > 0 ? w : 0, h > 0 ? h : 0);
	const float color[4] = {
		(float)((argb >> 16) & 0xff) / 255.0f,
		(float)((argb >> 8) & 0xff) / 255.0f,
		(float)(argb & 0xff) / 255.0f,
		1.0f,
	};
	wlr_scene_rect_set_color(rect, color);
}

static struct decor *decor_create(struct toplevel *toplevel)
{
	struct decor *decor = calloc(1, sizeof(*decor));
	if (decor == nullptr) {
		return nullptr;
	}
	decor->tree = wlr_scene_tree_create(toplevel->scene_tree);
	if (decor->tree != nullptr) {
		decor->title = wlr_scene_buffer_create(decor->tree, nullptr);
		const float none[4] = {};
		for (int i = 0; i < 2; i++) {
			decor->corner[i] = wlr_scene_buffer_create(decor->tree, nullptr);
			if (decor->corner[i] != nullptr) {
				decor->corner[i]->node.data = decor;
				decor->corner[i]->point_accepts_input =
					i == 0 ? left_corner_accepts : right_corner_accepts;
			}
		}
		decor->left = wlr_scene_rect_create(decor->tree, 0, 0, none);
		decor->right = wlr_scene_rect_create(decor->tree, 0, 0, none);
		decor->bottom = wlr_scene_rect_create(decor->tree, 0, 0, none);
		for (int i = 0; i < 4; i++) {
			decor->grab[i] = wlr_scene_rect_create(decor->tree, 0, 0, none);
		}
	}
	if (decor->tree == nullptr || decor->title == nullptr || decor->left == nullptr ||
	    decor->corner[0] == nullptr || decor->corner[1] == nullptr ||
	    decor->right == nullptr || decor->bottom == nullptr || decor->grab[0] == nullptr ||
	    decor->grab[1] == nullptr || decor->grab[2] == nullptr || decor->grab[3] == nullptr) {
		if (decor->tree != nullptr) {
			wlr_scene_node_destroy(&decor->tree->node);
		}
		free(decor);
		return nullptr;
	}
	return decor;
}

void decor_destroy(struct toplevel *toplevel)
{
	struct decor *decor = toplevel->decor;
	if (decor == nullptr) {
		return;
	}
	toplevel->decor = nullptr;
	wlr_scene_node_destroy(&decor->tree->node);
	free(decor);
}

void decor_update(struct toplevel *toplevel)
{
	struct server *server = toplevel->server;
	if (toplevel->decoration == nullptr || !toplevel->mapped) {
		decor_destroy(toplevel);
		return;
	}
	const struct wlr_box *geo = &toplevel->xdg_toplevel->base->geometry;
	if (geo->width <= 0 || geo->height <= 0) {
		return;
	}
	if (toplevel->decor == nullptr) {
		toplevel->decor = decor_create(toplevel);
		if (toplevel->decor == nullptr) {
			wlr_log(WLR_ERROR, "no memory for a window frame");
			return;
		}
	}
	struct decor *decor = toplevel->decor;
	struct decor_insets in = decor_insets(toplevel);
	if (in.top == 0) {
		wlr_scene_node_set_enabled(&decor->tree->node, false);
		return;
	}
	wlr_scene_node_set_enabled(&decor->tree->node, true);

	int width = geo->width;
	int height = geo->height;
	const struct decor_config *config = &server->decor;
	bool active = toplevel->active;
	uint32_t color = active ? config->active_bg : config->inactive_bg;
	// round corners take the ends of the three sides
	int radius = toplevel->maximized ? 0 : bottom_radius(config, in);
	int sides = height + in.bottom - radius;
	int inner = radius > in.left ? radius - in.left : 0;
	set_rect(decor->left, -in.left, 0, in.left, sides, color);
	set_rect(decor->right, width, 0, in.right, sides, color);
	set_rect(decor->bottom, inner, height, width - 2 * inner, in.bottom, color);
	for (int i = 0; i < 2; i++) {
		wlr_scene_node_set_position(&decor->corner[i]->node,
			i == 0 ? -in.left : width + in.right - radius, height + in.bottom - radius);
		wlr_scene_node_set_enabled(&decor->corner[i]->node, radius > 0);
	}
	decor->border = in.bottom;
	wlr_scene_node_set_enabled(&decor->left->node, in.left > 0);
	wlr_scene_node_set_enabled(&decor->right->node, in.right > 0);
	wlr_scene_node_set_enabled(&decor->bottom->node, in.bottom > 0);

	int total = width + in.left + in.right;
	int tall = height + in.top + in.bottom;
	const int grab = DECOR_GRAB;
	const struct wlr_box around[4] = {
		{-in.left - grab, -in.top - grab, total + 2 * grab, grab},
		{-in.left - grab, height + in.bottom, total + 2 * grab, grab},
		{-in.left - grab, -in.top, grab, tall},
		{width + in.right, -in.top, grab, tall},
	};
	for (int i = 0; i < 4; i++) {
		wlr_scene_node_set_position(&decor->grab[i]->node, around[i].x, around[i].y);
		wlr_scene_rect_set_size(decor->grab[i], around[i].width, around[i].height);
		wlr_scene_node_set_enabled(&decor->grab[i]->node,
			!toplevel->maximized && decor_can_resize(toplevel));
	}
	struct wlr_box client = view_client_box(toplevel);
	float scale = output_scale_at(server, client.x + client.width / 2.0, client.y + client.height / 2.0);
	const char *title = toplevel->xdg_toplevel->title != nullptr ? toplevel->xdg_toplevel->title : "";
	bool has_max = decor_can_maximize(toplevel);
	bool has_min = can_minimize(toplevel);
	if (decor->valid && decor->drawn_width == total && decor->drawn_height == in.top &&
	    decor->drawn_active == active && decor->drawn_maximized == toplevel->maximized &&
	    decor->drawn_has_max == has_max && decor->drawn_has_min == has_min &&
	    decor->drawn_scale == scale &&
	    strncmp(decor->drawn_title, title, sizeof(decor->drawn_title) - 1) == 0) {
		return;
	}
	char shown[sizeof(decor->drawn_title)];
	size_t length = strnlen(title, sizeof(shown) - 1);
	memcpy(shown, title, length);
	shown[length] = '\0';

	struct decor_buffer *buffer = decor_buffer_create(scaled(total, scale), scaled(in.top, scale));
	if (buffer == nullptr) {
		wlr_log(WLR_ERROR, "cannot make the title bar");
		return;
	}
	draw_title_bar(toplevel, buffer, total, in.top, scale, active, shown);
	if (config->rounded && !toplevel->maximized) {
		int top = in.top / 2 < DECOR_RADIUS ? in.top / 2 : DECOR_RADIUS;
		for (int i = 0; i < 2; i++) {
			round_corner(buffer, scaled(total, scale), scaled(in.top, scale),
				scaled(top, scale), i == 1, false);
		}
	}
	wlr_scene_buffer_set_buffer(decor->title, &buffer->base);
	wlr_scene_buffer_set_dest_size(decor->title, total, in.top); // logical size: sharp at any scale
	wlr_buffer_drop(&buffer->base);
	wlr_scene_node_set_position(&decor->title->node, -in.left, -in.top);
	if (radius > 0) {
		draw_corner(decor->corner[0], radius, in.bottom, scale, color, false);
		draw_corner(decor->corner[1], radius, in.bottom, scale, color, true);
	}
	decor->drawn_width = total;
	decor->drawn_height = in.top;
	decor->drawn_active = active;
	decor->drawn_maximized = toplevel->maximized;
	decor->drawn_has_max = has_max;
	decor->drawn_has_min = has_min;
	decor->drawn_scale = scale;
	memcpy(decor->drawn_title, shown, length + 1);
	decor->valid = true;
}

// ---- setup ----

static void drop_fonts(struct server *server)
{
	for (int i = 0; i < 4; i++) {
		if (server->decor_fonts[i] != nullptr) {
			fcft_destroy(server->decor_fonts[i]);
			server->decor_fonts[i] = nullptr;
		}
	}
	server->decor_font_failed = false;
}

// The scale of an output changed or a window moved to another one: redraw what needs it.
void decor_rescale(struct server *server)
{
	struct toplevel *toplevel;
	wl_list_for_each(toplevel, &server->toplevels, link) {
		if (toplevel->decor != nullptr) {
			decor_update(toplevel);
		}
	}
}

// A new configuration (or the first one): forget the fonts and redraw every frame.
void decor_reload(struct server *server)
{
	drop_fonts(server);
	struct toplevel *toplevel;
	wl_list_for_each(toplevel, &server->toplevels, link) {
		if (toplevel->decor != nullptr) {
			toplevel->decor->valid = false;
		}
		decor_update(toplevel);
		if (toplevel->maximized || toplevel->fullscreen) {
			view_refit(server);
		}
	}
}

bool decor_init(struct server *server)
{
	if (!fcft_init(FCFT_LOG_COLORIZE_NEVER, false, FCFT_LOG_CLASS_ERROR)) {
		wlr_log(WLR_ERROR, "cannot start fcft");
		return false;
	}
	server->decor = (struct decor_config){
		.title_height = 24,
		.border_width = 4,
		.font = "sans:size=10",
		.active_bg = 0xff2f5d8a,
		.active_fg = 0xffffffff,
		.inactive_bg = 0xff4a4a4a,
		.inactive_fg = 0xffc0c0c0,
		.double_click_ms = 400,
		.placement = PLACE_CASCADE,
	};
	decor_reload(server);
	return true;
}

void decor_finish(struct server *server)
{
	drop_fonts(server);
	fcft_fini();
}
