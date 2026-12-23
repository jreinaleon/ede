// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Writing what was scanned: PNG, JPEG and PDF. A file is written beside its final name and
// renamed, so an older one is not lost if something fails. No window here.

#ifndef EDE_SCAN_CORE_SAVE_H
#define EDE_SCAN_CORE_SAVE_H

#include <functional>
#include <string>
#include <vector>

namespace scan {

// 8 bits per channel: gray (1), gray and alpha (2), RGB (3) or RGBA (4); lines with no padding
struct Image {
	std::vector<unsigned char> pixels;
	int width = 0, height = 0, depth = 0;
	int dpi = 0;  // 0: not known

	bool valid() const {
		return width > 0 && height > 0 && depth >= 1 && depth <= 4 &&
		       pixels.size() == static_cast<std::size_t>(width) * height * depth;
	}
};

enum class Format { PDF, PNG, JPEG, UNKNOWN };

// From the end of the file name, in any case
Format format_of(const std::string &path);

bool save_png(const std::string &path, const Image &image);
bool save_jpeg(const std::string &path, const Image &image);

// One page per image, of the size the paper had. `load` gives the pages one at a time.
bool save_pdf(const std::string &path, std::size_t pages, const std::function<Image(std::size_t)> &load);

// "scan.jpg", 2 -> "scan-2.jpg"
std::string numbered(const std::string &path, std::size_t number);

}  // namespace scan

#endif
