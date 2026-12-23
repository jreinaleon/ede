// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// The document and the layout, on a PDF made here with cairo (text, outline and links).

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <unistd.h>

#include <cairo-pdf.h>

#include "document.h"
#include "layout.h"

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

using namespace docv;

static void make_pdf(const std::string &path) {
	cairo_surface_t *s = cairo_pdf_surface_create(path.c_str(), 300, 400);
	cairo_t *cr = cairo_create(s);
	cairo_pdf_surface_set_metadata(s, CAIRO_PDF_METADATA_TITLE, "A test");
	cairo_select_font_face(cr, "sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_NORMAL);
	cairo_set_font_size(cr, 20);
	const int first = cairo_pdf_surface_add_outline(s, CAIRO_PDF_OUTLINE_ROOT, "One", "page=1", CAIRO_PDF_OUTLINE_FLAG_OPEN);
	cairo_move_to(cr, 20, 50);
	cairo_show_text(cr, "apple banana");
	cairo_tag_begin(cr, CAIRO_TAG_LINK, "page=2 pos=[0 100]");
	cairo_move_to(cr, 20, 100);
	cairo_show_text(cr, "go on");
	cairo_tag_end(cr, CAIRO_TAG_LINK);
	cairo_tag_begin(cr, CAIRO_TAG_LINK, "uri='https://example.org/'");
	cairo_move_to(cr, 20, 150);
	cairo_show_text(cr, "web");
	cairo_tag_end(cr, CAIRO_TAG_LINK);
	cairo_show_page(cr);
	cairo_pdf_surface_add_outline(s, first, "Two", "page=2 pos=[0 100]", CAIRO_PDF_OUTLINE_FLAG_OPEN);
	cairo_move_to(cr, 20, 100);
	cairo_show_text(cr, "cherry");
	cairo_rectangle(cr, 0, 0, 30, 30);  // a black mark in the top left corner
	cairo_fill(cr);
	cairo_show_page(cr);
	cairo_destroy(cr);
	cairo_surface_destroy(s);
}

static bool dark(const Picture &p, int x, int y) { return p.rgb[(static_cast<size_t>(y) * p.w + x) * 3] < 60; }

int main() {
	char pattern[] = "/tmp/ede-docview-test-XXXXXX";
	if (!mkdtemp(pattern)) return 1;
	const std::string dir = pattern, path = dir + "/a file.pdf", bad = dir + "/bad.pdf";
	make_pdf(path);

	std::unique_ptr<Document> doc;
	std::string message;
	CHECK(Document::open(dir + "/none.pdf", "", doc, message) == Status::FAILED);
	CHECK(Document::open(dir, "", doc, message) == Status::FAILED);
	FILE *f = std::fopen(bad.c_str(), "w");
	std::fputs("not a PDF", f);
	std::fclose(f);
	CHECK(Document::open(bad, "", doc, message) == Status::FAILED && !doc);
	CHECK(Document::open(path, "", doc, message) == Status::OK);
	if (!doc) return 1;

	CHECK(doc->pages() == 2);
	CHECK(doc->size(0).w == 300 && doc->size(0).h == 400);
	CHECK(doc->size(7).w == 0);
	CHECK(doc->title() == "A test");
	CHECK(!doc->properties().empty());

	const auto found = doc->search(0, "banana");
	CHECK(found.size() == 1);
	// the text stands on the baseline at y = 50, measured from the top
	CHECK(found.size() == 1 && found[0].y1 < 45 && found[0].y2 > 45 && found[0].y2 < 62 && found[0].x1 > 60);
	CHECK(doc->search(0, "cherry").empty() && doc->search(1, "CHERRY").size() == 1);

	CHECK(doc->text(0, {0, 0}, {300, 60}).find("apple banana") != std::string::npos);
	const auto sel = doc->selection(0, {0, 0}, {300, 60});
	CHECK(!sel.empty() && sel[0].y1 < 50 && sel[0].y2 > 40 && sel[0].y2 < 70);

	const auto links = doc->links(0);
	CHECK(links.size() == 2);
	int inside = 0, outside = 0;
	for (const Link &l : links) {
		if (l.page == 1) {
			inside++;
			CHECK(l.area.y1 < 95 && l.area.y2 > 90 && l.area.y2 < 115);
			CHECK(std::abs(l.top - 100) < 2);
		}
		if (l.uri == "https://example.org/") outside++;
	}
	CHECK(inside == 1 && outside == 1);

	const auto outline = doc->outline();
	CHECK(outline.size() == 1 && outline[0].title == "One" && outline[0].page == 0);
	CHECK(outline.size() == 1 && outline[0].children.size() == 1 && outline[0].children[0].page == 1);

	Picture p = doc->render(1, 2, 0);
	CHECK(p.w == 600 && p.h == 800 && dark(p, 10, 10) && !dark(p, 590, 10));
	p = doc->render(1, 1, 1);  // turned clockwise: the mark goes to the top right
	CHECK(p.w == 400 && p.h == 300 && dark(p, 390, 10) && !dark(p, 10, 10));
	p = doc->render(1, 1, 2);
	CHECK(dark(p, 290, 390) && !dark(p, 10, 10));
	p = doc->render(1, 1, 3);
	CHECK(dark(p, 10, 290) && !dark(p, 10, 10));
	p = doc->render(1, 1000, 0);
	CHECK(p.scale < 1000 && static_cast<double>(p.w) * p.h <= MAX_PAGE_PIXELS * 1.01);
	CHECK(doc->render(5, 1, 0).rgb.empty());

	const Size s{300, 400};
	for (int r = 0; r < 4; r++) {
		const Point q = unturn(turn(Point{10, 20}, s, r), s, r);
		CHECK(q.x == 10 && q.y == 20);
	}
	Layout layout;
	layout.set({s, {100, 100}}, 1, 0, 500);
	CHECK(layout.width() == 500 && layout.box(0).x == 100 && layout.box(1).y == 400 + 2 * Layout::GAP);
	CHECK(layout.page_at(0) == 0 && layout.page_at(405) == 0 && layout.page_at(410) == 1 && layout.page_at(9999) == 1);
	layout.set({s}, 2, 1, 100);
	CHECK(layout.box(0).w == 800 && layout.box(0).h == 600 && layout.width() == 800 + 2 * Layout::GAP);
	CHECK(fit_width(300, 616) == 2 && fit_page(s, 616, 416) == 1);

	CHECK(valid_page_ranges("1", 9) && valid_page_ranges("1-3,5,9", 9));
	for (const char *wrong : {"", "0", "10", "3-1", "1,", ",1", "1-", "a", "1 2", "-o raw", "99999999999"})
		CHECK(!valid_page_ranges(wrong, 9));

	std::remove(path.c_str());
	std::remove(bad.c_str());
	rmdir(dir.c_str());
	std::printf("%s\n", failures ? "test_document: FAILED" : "test_document: ok");
	return failures ? 1 : 0;
}
