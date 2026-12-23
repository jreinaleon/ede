// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// A PDF document, on poppler-glib, with no window. All places are given in points (1/72 inch)
// from the top left corner of the page, whatever poppler uses inside.
#pragma once

#include <memory>
#include <string>
#include <utility>
#include <vector>

struct _PopplerDocument;
struct _PopplerPage;

namespace docv {

struct Point {
	double x = 0, y = 0;
};

struct Rect {
	double x1 = 0, y1 = 0, x2 = 0, y2 = 0;
	bool contains(Point p) const { return p.x >= x1 && p.x <= x2 && p.y >= y1 && p.y <= y2; }
};

struct Size {
	double w = 0, h = 0;
};

// Pixels of a page, three bytes each (red, green, blue)
struct Picture {
	int w = 0, h = 0;
	double scale = 1;  // pixels per point really used (smaller than asked for a huge page)
	std::vector<unsigned char> rgb;
};

struct Link {
	Rect area;
	int page = -1;    // destination inside the document (from 0), or -1
	double top = 0;   // place in that page
	std::string uri;  // address outside the document, or empty
};

struct Heading {
	std::string title;
	int page = -1;
	double top = 0;
	std::vector<Heading> children;
};

enum class Status { OK, NEEDS_PASSWORD, FAILED };

class Document {
public:
	// 'message' gets the text of poppler when the result is FAILED
	static Status open(const std::string &path, const std::string &password,
	                   std::unique_ptr<Document> &out, std::string &message);
	~Document();
	Document(const Document &) = delete;
	Document &operator=(const Document &) = delete;

	int pages() const { return static_cast<int>(sizes_.size()); }
	Size size(int page) const;
	const std::string &title() const { return title_; }
	std::vector<std::pair<std::string, std::string>> properties() const;  // key (author, ...) and value

	// rotation: quarter turns clockwise (0 to 3)
	Picture render(int page, double scale, int rotation) const;
	std::vector<Rect> search(int page, const std::string &text) const;
	std::vector<Link> links(int page) const;
	std::vector<Heading> outline() const;

	// Text selected from 'from' to 'to' in one page, and the rectangles that cover it
	std::string text(int page, Point from, Point to) const;
	std::vector<Rect> selection(int page, Point from, Point to) const;

private:
	Document() = default;
	_PopplerPage *page_at(int page) const;  // new reference, or null

	_PopplerDocument *doc_ = nullptr;
	std::vector<Size> sizes_;
	std::string title_;
};

// The most pixels one page is rendered with: a safeguard against huge pages and zooms
constexpr double MAX_PAGE_PIXELS = 24e6;

// UTF-8 made safe to show: invalid bytes and control characters become spaces
std::string printable(const char *text);

}  // namespace docv
