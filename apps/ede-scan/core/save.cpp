// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "save.h"

#include <memory>
#include <algorithm>
#include <cerrno>
#include <csetjmp>
#include <cstdio>
#include <cstdlib>
#include <sys/stat.h>
#include <unistd.h>

#include <jpeglib.h>
#include <png.h>
#include <zlib.h>

namespace scan {
namespace {

constexpr int JPEG_QUALITY = 88;
// a page whose resolution is not known is written as if it had this one
constexpr int UNKNOWN_DPI = 150;

// A file written under a temporary name; kept only by commit()
class Output {
public:
	explicit Output(const std::string &path) : path_(path), temporary_(path + ".XXXXXX") {
		const int fd = mkstemp(temporary_.data());
		if (fd < 0) return;
		const mode_t mask = umask(0);
		umask(mask);
		fchmod(fd, 0666 & ~mask);
		file = fdopen(fd, "wb");
		if (!file) {
			close(fd);
			unlink(temporary_.c_str());
		}
	}
	Output(const Output &) = delete;
	Output &operator=(const Output &) = delete;
	~Output() {
		if (file) {
			std::fclose(file);
			unlink(temporary_.c_str());
		}
	}
	bool commit() {
		if (!file) return false;
		bool ok = std::fflush(file) == 0 && !std::ferror(file);
		ok = std::fclose(file) == 0 && ok;
		file = nullptr;
		ok = ok && std::rename(temporary_.c_str(), path_.c_str()) == 0;
		if (!ok) unlink(temporary_.c_str());
		return ok;
	}
	FILE *file = nullptr;

private:
	std::string path_, temporary_;
};

// Gray or RGB: what is transparent becomes white
Image opaque(const Image &in) {
	if (in.depth == 1 || in.depth == 3) return in;
	Image out;
	out.width = in.width;
	out.height = in.height;
	out.depth = in.depth - 1;
	out.dpi = in.dpi;
	const std::size_t count = static_cast<std::size_t>(in.width) * in.height;
	out.pixels.reserve(count * out.depth);
	for (std::size_t i = 0; i < count; i++) {
		const unsigned char *p = &in.pixels[i * in.depth];
		const int alpha = p[in.depth - 1];
		for (int c = 0; c < out.depth; c++)
			out.pixels.push_back(static_cast<unsigned char>((p[c] * alpha + 255 * (255 - alpha)) / 255));
	}
	return out;
}

struct JpegError {
	jpeg_error_mgr manager;
	std::jmp_buf back;
};

[[noreturn]] void jpeg_failed(j_common_ptr info) {
	std::longjmp(reinterpret_cast<JpegError *>(info->err)->back, 1);
}

// `image` is gray or RGB. The buffer is from malloc and is the caller's.
bool encode_jpeg(const Image &image, unsigned char *&buffer, unsigned long &size) {
	jpeg_compress_struct info;
	JpegError error;
	info.err = jpeg_std_error(&error.manager);
	error.manager.error_exit = jpeg_failed;
	if (setjmp(error.back)) {
		jpeg_destroy_compress(&info);
		return false;
	}
	jpeg_create_compress(&info);
	jpeg_mem_dest(&info, &buffer, &size);
	info.image_width = image.width;
	info.image_height = image.height;
	info.input_components = image.depth;
	info.in_color_space = image.depth == 1 ? JCS_GRAYSCALE : JCS_RGB;
	jpeg_set_defaults(&info);
	jpeg_set_quality(&info, JPEG_QUALITY, TRUE);
	if (image.dpi > 0 && image.dpi < 65536) {
		info.density_unit = 1;
		info.X_density = info.Y_density = static_cast<UINT16>(image.dpi);
	}
	jpeg_start_compress(&info, TRUE);
	const std::size_t line = static_cast<std::size_t>(image.width) * image.depth;
	while (info.next_scanline < info.image_height) {
		JSAMPROW row = const_cast<JSAMPROW>(&image.pixels[info.next_scanline * line]);
		jpeg_write_scanlines(&info, &row, 1);
	}
	jpeg_finish_compress(&info);
	jpeg_destroy_compress(&info);
	return true;
}

bool black_and_white(const Image &image) {
	return image.depth == 1 &&
	       std::all_of(image.pixels.begin(), image.pixels.end(), [](unsigned char v) { return v == 0 || v == 255; });
}

// One bit per pixel, compressed: what a PDF keeps a black and white page in
bool deflate_bits(const Image &image, std::vector<unsigned char> &out) {
	const std::size_t line = (static_cast<std::size_t>(image.width) + 7) / 8;
	std::vector<unsigned char> bits(line * image.height, 0);
	for (int y = 0; y < image.height; y++)
		for (int x = 0; x < image.width; x++)
			if (image.pixels[static_cast<std::size_t>(y) * image.width + x])
				bits[y * line + x / 8] |= static_cast<unsigned char>(0x80 >> (x % 8));
	uLongf size = compressBound(bits.size());
	out.resize(size);
	if (compress2(out.data(), &size, bits.data(), bits.size(), Z_BEST_COMPRESSION) != Z_OK) return false;
	out.resize(size);
	return true;
}

// A length in points with two decimals, whatever the locale
std::string points(int pixels, int dpi) {
	const long long hundredths = (static_cast<long long>(pixels) * 7200 + dpi / 2) / dpi;
	char text[32];
	std::snprintf(text, sizeof(text), "%lld.%02lld", hundredths / 100, hundredths % 100);
	return text;
}

}  // namespace

Format format_of(const std::string &path) {
	const std::size_t dot = path.rfind('.');
	if (dot == std::string::npos || path.find('/', dot) != std::string::npos) return Format::UNKNOWN;
	std::string end = path.substr(dot + 1);
	for (char &ch : end)
		if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
	if (end == "pdf") return Format::PDF;
	if (end == "png") return Format::PNG;
	if (end == "jpg" || end == "jpeg") return Format::JPEG;
	return Format::UNKNOWN;
}

std::string numbered(const std::string &path, std::size_t number) {
	const std::size_t slash = path.rfind('/'), dot = path.rfind('.');
	const bool has_end = dot != std::string::npos && (slash == std::string::npos || dot > slash + 1);
	const std::size_t at = has_end ? dot : path.size();
	return path.substr(0, at) + "-" + std::to_string(number) + path.substr(at);
}

bool save_png(const std::string &path, const Image &image) {
	if (!image.valid()) return false;
	Output out(path);
	if (!out.file) return false;
	png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
	if (!png) return false;
	png_infop info = png_create_info_struct(png);
	if (!info || setjmp(png_jmpbuf(png))) {
		png_destroy_write_struct(&png, &info);
		return false;
	}
	static const int TYPE[] = {PNG_COLOR_TYPE_GRAY, PNG_COLOR_TYPE_GRAY_ALPHA, PNG_COLOR_TYPE_RGB,
	                           PNG_COLOR_TYPE_RGB_ALPHA};
	png_init_io(png, out.file);
	png_set_IHDR(png, info, image.width, image.height, 8, TYPE[image.depth - 1], PNG_INTERLACE_NONE,
	             PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
	if (image.dpi > 0) {
		const png_uint_32 per_metre = static_cast<png_uint_32>((image.dpi * 10000LL + 127) / 254);
		png_set_pHYs(png, info, per_metre, per_metre, PNG_RESOLUTION_METER);
	}
	png_write_info(png, info);
	const std::size_t line = static_cast<std::size_t>(image.width) * image.depth;
	for (int y = 0; y < image.height; y++) png_write_row(png, &image.pixels[y * line]);
	png_write_end(png, info);
	png_destroy_write_struct(&png, &info);
	return out.commit();
}

// libjpeg's memory output is malloc'ed
using Encoded = std::unique_ptr<unsigned char, void (*)(void *)>;

bool save_jpeg(const std::string &path, const Image &image) {
	if (!image.valid()) return false;
	const Image flat = opaque(image);
	unsigned char *buffer = nullptr;
	unsigned long size = 0;
	const bool ok = encode_jpeg(flat, buffer, size);
	const Encoded owned(buffer, std::free);
	if (!ok) return false;
	Output out(path);
	return out.file && std::fwrite(buffer, 1, size, out.file) == size && out.commit();
}

bool save_pdf(const std::string &path, std::size_t pages, const std::function<Image(std::size_t)> &load) {
	if (pages == 0) return false;
	Output out(path);
	if (!out.file) return false;
	FILE *f = out.file;

	// objects: 1 catalog, 2 page tree, then page, content and picture for each page
	std::vector<long> offset(3 + pages * 3, 0);
	const auto object = [&](std::size_t n) {
		offset[n] = std::ftell(f);
		std::fprintf(f, "%zu 0 obj\n", n);
	};
	std::fputs("%PDF-1.5\n%\xe2\xe3\xcf\xd3\n", f);
	object(1);
	std::fputs("<< /Type /Catalog /Pages 2 0 R >>\nendobj\n", f);
	object(2);
	std::fprintf(f, "<< /Type /Pages /Count %zu /Kids [", pages);
	for (std::size_t i = 0; i < pages; i++) std::fprintf(f, " %zu 0 R", 3 + i * 3);
	std::fputs(" ] >>\nendobj\n", f);

	for (std::size_t i = 0; i < pages; i++) {
		const Image loaded = load(i);
		if (!loaded.valid()) return false;
		const Image image = opaque(loaded);
		const int dpi = image.dpi > 0 ? image.dpi : UNKNOWN_DPI;
		const std::string width = points(image.width, dpi), height = points(image.height, dpi);
		const std::size_t page = 3 + i * 3;

		object(page);
		std::fprintf(f,
		             "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 %s %s] /Contents %zu 0 R "
		             "/Resources << /XObject << /P %zu 0 R >> >> >>\nendobj\n",
		             width.c_str(), height.c_str(), page + 1, page + 2);
		const std::string content = "q " + width + " 0 0 " + height + " 0 0 cm /P Do Q\n";
		object(page + 1);
		std::fprintf(f, "<< /Length %zu >>\nstream\n%sendstream\nendobj\n", content.size(), content.c_str());

		object(page + 2);
		std::fprintf(f, "<< /Type /XObject /Subtype /Image /Width %d /Height %d /ColorSpace /%s ", image.width,
		             image.height, image.depth == 1 ? "DeviceGray" : "DeviceRGB");
		if (black_and_white(image)) {
			std::vector<unsigned char> data;
			if (!deflate_bits(image, data)) return false;
			std::fprintf(f, "/BitsPerComponent 1 /Filter /FlateDecode /Length %zu >>\nstream\n", data.size());
			std::fwrite(data.data(), 1, data.size(), f);
		} else {
			unsigned char *buffer = nullptr;
			unsigned long size = 0;
			const bool ok = encode_jpeg(image, buffer, size);
			const Encoded owned(buffer, std::free);
			if (!ok) return false;
			std::fprintf(f, "/BitsPerComponent 8 /Filter /DCTDecode /Length %lu >>\nstream\n", size);
			std::fwrite(buffer, 1, size, f);
		}
		std::fputs("\nendstream\nendobj\n", f);
		if (std::ferror(f)) return false;
	}

	const long xref = std::ftell(f);
	std::fprintf(f, "xref\n0 %zu\n0000000000 65535 f \n", offset.size());
	for (std::size_t n = 1; n < offset.size(); n++) std::fprintf(f, "%010ld 00000 n \n", offset[n]);
	std::fprintf(f, "trailer\n<< /Size %zu /Root 1 0 R >>\nstartxref\n%ld\n%%%%EOF\n", offset.size(), xref);
	return out.commit();
}

}  // namespace scan
