// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "document.h"

#include <algorithm>
#include <cmath>
#include <filesystem>

#include <cairo.h>
#include <poppler.h>

namespace docv {
namespace {

struct Unref {
	void operator()(void *p) const {
		if (p) g_object_unref(p);
	}
};
using PageRef = std::unique_ptr<PopplerPage, Unref>;

constexpr int MAX_OUTLINE_DEPTH = 32;

// what cairo hands out
using Surface = std::unique_ptr<cairo_surface_t, void (*)(cairo_surface_t *)>;
using Cairo = std::unique_ptr<cairo_t, void (*)(cairo_t *)>;

std::string take(char *text) {
	std::string ret = printable(text);
	g_free(text);
	return ret;
}

// The place a destination points at. PDF measures 'top' from the bottom of the page.
bool destination(const Document &doc, PopplerDocument *pdf, const PopplerDest *dest, int &page, double &top) {
	if (!dest) return false;
	PopplerDest *named = nullptr;
	if (dest->type == POPPLER_DEST_NAMED) {
		named = poppler_document_find_dest(pdf, dest->named_dest);
		if (!named) return false;
		dest = named;
	}
	const int number = dest->page_num - 1;
	const bool ok = number >= 0 && number < doc.pages();
	if (ok) {
		page = number;
		top = 0;
		const bool has_top = (dest->type == POPPLER_DEST_XYZ && dest->change_top) ||
		                     dest->type == POPPLER_DEST_FITH || dest->type == POPPLER_DEST_FITBH ||
		                     dest->type == POPPLER_DEST_FITR;
		if (has_top) top = std::clamp(doc.size(number).h - dest->top, 0.0, doc.size(number).h);
	}
	if (named) poppler_dest_free(named);
	return ok;
}

void walk(const Document &doc, PopplerDocument *pdf, PopplerIndexIter *iter, std::vector<Heading> &out, int depth) {
	do {
		PopplerAction *action = poppler_index_iter_get_action(iter);
		if (!action) continue;
		Heading h;
		h.title = printable(action->any.title);
		if (action->type == POPPLER_ACTION_GOTO_DEST)
			destination(doc, pdf, action->goto_dest.dest, h.page, h.top);
		poppler_action_free(action);
		PopplerIndexIter *child = poppler_index_iter_get_child(iter);
		if (child) {
			if (depth < MAX_OUTLINE_DEPTH) walk(doc, pdf, child, h.children, depth + 1);
			poppler_index_iter_free(child);
		}
		out.push_back(std::move(h));
	} while (poppler_index_iter_next(iter));
}

// The rectangle of the selection functions goes from the first point to the last one
PopplerRectangle span(Point from, Point to) {
	PopplerRectangle r{};
	r.x1 = from.x;
	r.y1 = from.y;
	r.x2 = to.x;
	r.y2 = to.y;
	return r;
}

}  // namespace

std::string printable(const char *text) {
	if (!text) return {};
	const std::unique_ptr<char, void (*)(void *)> valid(g_utf8_make_valid(text, -1), g_free);
	std::string ret = valid.get();
	for (char &c : ret)
		if (static_cast<unsigned char>(c) < 0x20 || c == 0x7f) c = ' ';
	return ret;
}

Status Document::open(const std::string &path, const std::string &password,
                      std::unique_ptr<Document> &out, std::string &message) {
	out.reset();
	std::error_code ec;
	if (!std::filesystem::is_regular_file(path, ec)) {
		message = ec ? ec.message() : std::string();
		return Status::FAILED;
	}
	const std::string full = std::filesystem::absolute(path, ec).string();
	GError *error = nullptr;
	char *uri = g_filename_to_uri(full.c_str(), nullptr, &error);
	PopplerDocument *pdf = nullptr;
	if (uri) pdf = poppler_document_new_from_file(uri, password.empty() ? nullptr : password.c_str(), &error);
	g_free(uri);
	if (!pdf) {
		Status status = Status::FAILED;
		if (error && g_error_matches(error, POPPLER_ERROR, POPPLER_ERROR_ENCRYPTED)) status = Status::NEEDS_PASSWORD;
		message = printable(error ? error->message : nullptr);
		g_clear_error(&error);
		return status;
	}

	std::unique_ptr<Document> doc(new Document);
	doc->doc_ = pdf;
	const int n = poppler_document_get_n_pages(pdf);
	if (n <= 0) {
		message.clear();
		return Status::FAILED;
	}
	doc->sizes_.reserve(n);
	for (int i = 0; i < n; i++) {
		Size s{595, 842};  // a broken page is shown as an empty A4 one
		PageRef page(poppler_document_get_page(pdf, i));
		if (page) {
			double w = 0, h = 0;
			poppler_page_get_size(page.get(), &w, &h);
			if (std::isfinite(w) && std::isfinite(h) && w >= 1 && h >= 1) s = {w, h};
		}
		doc->sizes_.push_back(s);
	}
	doc->title_ = take(poppler_document_get_title(pdf));
	out = std::move(doc);
	return Status::OK;
}

Document::~Document() {
	if (doc_) g_object_unref(doc_);
}

Size Document::size(int page) const {
	if (page < 0 || page >= pages()) return {};
	return sizes_[page];
}

_PopplerPage *Document::page_at(int page) const {
	if (page < 0 || page >= pages()) return nullptr;
	return poppler_document_get_page(doc_, page);
}

std::vector<std::pair<std::string, std::string>> Document::properties() const {
	std::vector<std::pair<std::string, std::string>> ret;
	auto add = [&ret](const char *key, const std::string &value) {
		if (!value.empty()) ret.emplace_back(key, value);
	};
	add("title", title_);
	add("author", take(poppler_document_get_author(doc_)));
	add("subject", take(poppler_document_get_subject(doc_)));
	add("keywords", take(poppler_document_get_keywords(doc_)));
	add("creator", take(poppler_document_get_creator(doc_)));
	add("producer", take(poppler_document_get_producer(doc_)));
	return ret;
}

Picture Document::render(int page, double scale, int rotation) const {
	Picture pic;
	PageRef p(page_at(page));
	if (!p || !std::isfinite(scale) || scale <= 0) return pic;
	rotation &= 3;
	const Size s = size(page);
	const double pw = (rotation & 1) ? s.h : s.w, ph = (rotation & 1) ? s.w : s.h;
	if (pw * ph * scale * scale > MAX_PAGE_PIXELS) scale = std::sqrt(MAX_PAGE_PIXELS / (pw * ph));
	const int w = std::clamp(static_cast<int>(std::lround(pw * scale)), 1, 32000);
	const int h = std::clamp(static_cast<int>(std::lround(ph * scale)), 1, 32000);

	const Surface surface(cairo_image_surface_create(CAIRO_FORMAT_RGB24, w, h), cairo_surface_destroy);
	if (cairo_surface_status(surface.get()) != CAIRO_STATUS_SUCCESS) return pic;
	Cairo context(cairo_create(surface.get()), cairo_destroy);
	cairo_t *cr = context.get();
	cairo_set_source_rgb(cr, 1, 1, 1);
	cairo_paint(cr);
	cairo_scale(cr, scale, scale);
	if (rotation == 1) cairo_translate(cr, s.h, 0);
	if (rotation == 2) cairo_translate(cr, s.w, s.h);
	if (rotation == 3) cairo_translate(cr, 0, s.w);
	cairo_rotate(cr, rotation * std::acos(-1.0) / 2);
	poppler_page_render(p.get(), cr);
	context.reset();
	cairo_surface_flush(surface.get());

	pic.w = w;
	pic.h = h;
	pic.scale = scale;
	pic.rgb.resize(static_cast<size_t>(w) * h * 3);
	const unsigned char *data = cairo_image_surface_get_data(surface.get());
	const int stride = cairo_image_surface_get_stride(surface.get());
	unsigned char *to = pic.rgb.data();
	for (int y = 0; y < h; y++) {
		const auto *row = reinterpret_cast<const uint32_t *>(data + static_cast<size_t>(y) * stride);
		for (int x = 0; x < w; x++) {
			*to++ = static_cast<unsigned char>(row[x] >> 16);
			*to++ = static_cast<unsigned char>(row[x] >> 8);
			*to++ = static_cast<unsigned char>(row[x]);
		}
	}
	return pic;
}

std::vector<Rect> Document::search(int page, const std::string &text) const {
	std::vector<Rect> ret;
	PageRef p(page_at(page));
	if (!p || text.empty()) return ret;
	const double h = size(page).h;
	GList *found = poppler_page_find_text(p.get(), text.c_str());
	for (GList *l = found; l; l = l->next) {
		auto *r = static_cast<PopplerRectangle *>(l->data);
		ret.push_back({std::min(r->x1, r->x2), h - std::max(r->y1, r->y2),
		               std::max(r->x1, r->x2), h - std::min(r->y1, r->y2)});
		poppler_rectangle_free(r);
	}
	g_list_free(found);
	return ret;
}

std::vector<Link> Document::links(int page) const {
	std::vector<Link> ret;
	PageRef p(page_at(page));
	if (!p) return ret;
	const double h = size(page).h;
	GList *mapping = poppler_page_get_link_mapping(p.get());
	for (GList *l = mapping; l; l = l->next) {
		const auto *m = static_cast<PopplerLinkMapping *>(l->data);
		Link link;
		link.area = {std::min(m->area.x1, m->area.x2), h - std::max(m->area.y1, m->area.y2),
		             std::max(m->area.x1, m->area.x2), h - std::min(m->area.y1, m->area.y2)};
		if (m->action->type == POPPLER_ACTION_GOTO_DEST) {
			destination(*this, doc_, m->action->goto_dest.dest, link.page, link.top);
		} else if (m->action->type == POPPLER_ACTION_URI && m->action->uri.uri) {
			link.uri = m->action->uri.uri;
		}
		if (link.page >= 0 || !link.uri.empty()) ret.push_back(std::move(link));
	}
	poppler_page_free_link_mapping(mapping);
	return ret;
}

std::vector<Heading> Document::outline() const {
	std::vector<Heading> ret;
	PopplerIndexIter *iter = poppler_index_iter_new(doc_);
	if (iter) {
		walk(*this, doc_, iter, ret, 0);
		poppler_index_iter_free(iter);
	}
	return ret;
}

std::string Document::text(int page, Point from, Point to) const {
	PageRef p(page_at(page));
	if (!p) return {};
	PopplerRectangle r = span(from, to);
	char *raw = poppler_page_get_selected_text(p.get(), POPPLER_SELECTION_GLYPH, &r);
	std::string ret = raw ? raw : "";
	g_free(raw);
	return ret;
}

std::vector<Rect> Document::selection(int page, Point from, Point to) const {
	std::vector<Rect> ret;
	PageRef p(page_at(page));
	if (!p) return ret;
	constexpr double SCALE = 4;  // the region has whole numbers: ask for it enlarged
	PopplerRectangle r = span(from, to);
	cairo_region_t *region = poppler_page_get_selected_region(p.get(), SCALE, POPPLER_SELECTION_GLYPH, &r);
	if (!region) return ret;
	const int n = cairo_region_num_rectangles(region);
	for (int i = 0; i < n; i++) {
		cairo_rectangle_int_t c;
		cairo_region_get_rectangle(region, i, &c);
		ret.push_back({c.x / SCALE, c.y / SCALE, (c.x + c.width) / SCALE, (c.y + c.height) / SCALE});
	}
	cairo_region_destroy(region);
	return ret;
}

}  // namespace docv
