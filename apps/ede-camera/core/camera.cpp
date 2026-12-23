// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "camera.h"

#include <algorithm>
#include <cerrno>
#include <csetjmp>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <linux/videodev2.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <system_error>
#include <unistd.h>

#include <jpeglib.h>

namespace camera {
namespace {

// Safeguards against a camera that answers nonsense
constexpr int MAX_SIDE = 8192;
constexpr unsigned MAX_ENTRIES = 256;
constexpr unsigned BUFFERS = 4;

int control(int fd, unsigned long request, void *argument) {
	int rc;
	do rc = ioctl(fd, request, argument);
	while (rc < 0 && errno == EINTR);
	return rc;
}

Error error_of(int number) {
	if (number == EBUSY) return Error::BUSY;
	if (number == EACCES || number == EPERM) return Error::DENIED;
	return Error::FAILED;
}

// The formats read here, the cheapest to read first
int cost(std::uint32_t format) {
	switch (format) {
		case V4L2_PIX_FMT_RGB24: return 0;
		case V4L2_PIX_FMT_BGR24: return 1;
		case V4L2_PIX_FMT_YUYV: return 2;
		case V4L2_PIX_FMT_UYVY: return 3;
		case V4L2_PIX_FMT_NV12: return 4;
		case V4L2_PIX_FMT_YUV420: return 5;
		case V4L2_PIX_FMT_MJPEG: return 6;
		case V4L2_PIX_FMT_JPEG: return 7;
		case V4L2_PIX_FMT_GREY: return 8;
		default: return -1;
	}
}

// True if the device takes pictures; fills its name
bool is_capture(int fd, std::string *name) {
	v4l2_capability caps{};
	if (control(fd, VIDIOC_QUERYCAP, &caps) != 0) return false;
	// one camera often has a second node for its metadata
	const std::uint32_t has = caps.capabilities & V4L2_CAP_DEVICE_CAPS ? caps.device_caps : caps.capabilities;
	if (!(has & V4L2_CAP_VIDEO_CAPTURE) || !(has & V4L2_CAP_STREAMING)) return false;
	if (name) {
		const char *card = reinterpret_cast<const char *>(caps.card);
		name->assign(card, strnlen(card, sizeof(caps.card)));
	}
	return true;
}

double fps_of(int fd, std::uint32_t format, int width, int height) {
	double best = 0;
	for (unsigned i = 0; i < MAX_ENTRIES; i++) {
		v4l2_frmivalenum interval{};
		interval.index = i;
		interval.pixel_format = format;
		interval.width = width;
		interval.height = height;
		if (control(fd, VIDIOC_ENUM_FRAMEINTERVALS, &interval) != 0) break;
		const bool discrete = interval.type == V4L2_FRMIVAL_TYPE_DISCRETE;
		const v4l2_fract f = discrete ? interval.discrete : interval.stepwise.min;
		if (f.numerator && f.denominator) best = std::max(best, double(f.denominator) / f.numerator);
		if (!discrete) break;
	}
	return best > 0 ? best : 30;
}

std::vector<Mode> enumerate(int fd) {
	std::vector<Mode> all;
	auto add = [&](std::uint32_t format, unsigned width, unsigned height) {
		if (width == 0 || height == 0 || width > MAX_SIDE || height > MAX_SIDE) return;
		all.push_back({format, int(width), int(height), fps_of(fd, format, width, height)});
	};
	for (unsigned f = 0; f < MAX_ENTRIES; f++) {
		v4l2_fmtdesc format{};
		format.index = f;
		format.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
		if (control(fd, VIDIOC_ENUM_FMT, &format) != 0) break;
		if (cost(format.pixelformat) < 0) continue;
		for (unsigned s = 0; s < MAX_ENTRIES; s++) {
			v4l2_frmsizeenum size{};
			size.index = s;
			size.pixel_format = format.pixelformat;
			if (control(fd, VIDIOC_ENUM_FRAMESIZES, &size) != 0) break;
			if (size.type == V4L2_FRMSIZE_TYPE_DISCRETE) {
				add(format.pixelformat, size.discrete.width, size.discrete.height);
				continue;
			}
			// any size in a range: the usual ones that fit
			static const unsigned USUAL[][2] = {{1920, 1080}, {1280, 720}, {640, 480}, {320, 240}};
			const v4l2_frmsize_stepwise &r = size.stepwise;
			for (const auto &u : USUAL)
				if (u[0] >= r.min_width && u[0] <= r.max_width && u[1] >= r.min_height && u[1] <= r.max_height)
					add(format.pixelformat, u[0], u[1]);
			break;
		}
	}
	return all;
}

unsigned char clamp(int v) { return static_cast<unsigned char>(v < 0 ? 0 : v > 255 ? 255 : v); }

// BT.601, limited range: what webcams give
void yuv(int y, int u, int v, unsigned char *rgb) {
	const int c = 298 * (y - 16) + 128, d = u - 128, e = v - 128;
	rgb[0] = clamp((c + 409 * e) >> 8);
	rgb[1] = clamp((c - 100 * d - 208 * e) >> 8);
	rgb[2] = clamp((c + 516 * d) >> 8);
}

struct JpegError {
	jpeg_error_mgr manager;
	std::jmp_buf jump;
};

void jpeg_fail(j_common_ptr info) { std::longjmp(reinterpret_cast<JpegError *>(info->err)->jump, 1); }
void jpeg_quiet(j_common_ptr) {}

// The USB cameras' MJPEG often leaves the Huffman tables out; libjpeg-turbo supplies them.
// No object with a destructor lives here: longjmp() would skip it.
bool read_jpeg(const unsigned char *data, std::size_t size, int width, int height, unsigned char *rgb) {
	jpeg_decompress_struct jpeg{};
	JpegError error;
	jpeg.err = jpeg_std_error(&error.manager);
	error.manager.error_exit = jpeg_fail;
	error.manager.output_message = jpeg_quiet;
	if (setjmp(error.jump)) {
		jpeg_destroy_decompress(&jpeg);
		return false;
	}
	jpeg_create_decompress(&jpeg);
	jpeg_mem_src(&jpeg, data, size);
	jpeg_read_header(&jpeg, TRUE);
	if (jpeg.image_width != unsigned(width) || jpeg.image_height != unsigned(height)) {
		jpeg_destroy_decompress(&jpeg);
		return false;
	}
	jpeg.out_color_space = JCS_RGB;
	jpeg_start_decompress(&jpeg);
	while (jpeg.output_scanline < jpeg.output_height) {
		JSAMPROW row = rgb + static_cast<std::size_t>(jpeg.output_scanline) * width * 3;
		jpeg_read_scanlines(&jpeg, &row, 1);
	}
	jpeg_finish_decompress(&jpeg);
	jpeg_destroy_decompress(&jpeg);
	return true;
}

}  // namespace

std::vector<Info> list(const std::string &dev) {
	namespace fs = std::filesystem;
	std::vector<std::pair<int, std::string>> nodes;
	std::error_code error;
	for (fs::directory_iterator it(dev, error), end; !error && it != end; it.increment(error)) {
		const std::string name = it->path().filename();
		int number = 0;
		if (std::sscanf(name.c_str(), "video%d", &number) == 1) nodes.emplace_back(number, it->path());
	}
	std::sort(nodes.begin(), nodes.end());

	std::vector<Info> found;
	for (const auto &[number, path] : nodes) {
		const int fd = ::open(path.c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
		// a camera that may not be opened is still listed, so that it can be said why
		if (fd < 0) {
			if (errno == EACCES || errno == EBUSY) found.push_back({path, path});
			continue;
		}
		std::string name;
		if (is_capture(fd, &name) && !enumerate(fd).empty()) found.push_back({path, name.empty() ? path : name});
		::close(fd);
	}
	return found;
}

std::vector<Mode> choose_modes(std::vector<Mode> all) {
	std::erase_if(all, [](const Mode &m) { return cost(m.format) < 0; });
	std::stable_sort(all.begin(), all.end(), [](const Mode &a, const Mode &b) {
		const long area_a = long(a.width) * a.height, area_b = long(b.width) * b.height;
		if (area_a != area_b) return area_a > area_b;
		if (a.width != b.width) return a.width > b.width;
		// more than 30 pictures a second are of no use here
		const double fa = std::min(a.fps, 30.0), fb = std::min(b.fps, 30.0);
		if (fa != fb) return fa > fb;
		return cost(a.format) < cost(b.format);
	});
	auto last = std::unique(all.begin(), all.end(),
	                        [](const Mode &a, const Mode &b) { return a.width == b.width && a.height == b.height; });
	all.erase(last, all.end());
	return all;
}

std::size_t preferred_mode(const std::vector<Mode> &modes) {
	for (std::size_t i = 0; i < modes.size(); i++)
		if (modes[i].width <= 1280 && modes[i].height <= 720) return i;
	return modes.empty() ? 0 : modes.size() - 1;
}

bool decode(std::uint32_t format, int width, int height, std::size_t stride, const unsigned char *data,
            std::size_t size, Frame &out) {
	if (width <= 0 || height <= 0 || width > MAX_SIDE || height > MAX_SIDE || !data) return false;
	const std::size_t w = width, h = height;
	out.width = width;
	out.height = height;
	out.rgb.resize(w * h * 3);
	if (format == V4L2_PIX_FMT_MJPEG || format == V4L2_PIX_FMT_JPEG)
		return size > 2 && read_jpeg(data, size, width, height, out.rgb.data());

	std::size_t line = w, chroma_bytes = 0;
	switch (format) {
		case V4L2_PIX_FMT_RGB24:
		case V4L2_PIX_FMT_BGR24: line = w * 3; break;
		case V4L2_PIX_FMT_YUYV:
		case V4L2_PIX_FMT_UYVY: line = (w + w % 2) * 2; break;
		case V4L2_PIX_FMT_GREY:
		case V4L2_PIX_FMT_NV12:
		case V4L2_PIX_FMT_YUV420: break;
		default: return false;
	}
	stride = std::max(stride, line);
	const std::size_t half_h = (h + 1) / 2;
	if (format == V4L2_PIX_FMT_NV12) chroma_bytes = stride * half_h;
	if (format == V4L2_PIX_FMT_YUV420) chroma_bytes = 2 * (stride / 2) * half_h;
	// the last line may come without its padding
	const std::size_t needed = chroma_bytes ? stride * h + chroma_bytes : stride * (h - 1) + line;
	if (size < needed) return false;

	for (std::size_t y = 0; y < h; y++) {
		const unsigned char *in = data + y * stride;
		unsigned char *to = out.rgb.data() + y * w * 3;
		for (std::size_t x = 0; x < w; x++, to += 3) {
			switch (format) {
				case V4L2_PIX_FMT_RGB24: std::memcpy(to, in + x * 3, 3); break;
				case V4L2_PIX_FMT_BGR24:
					to[0] = in[x * 3 + 2];
					to[1] = in[x * 3 + 1];
					to[2] = in[x * 3];
					break;
				case V4L2_PIX_FMT_GREY: to[0] = to[1] = to[2] = in[x]; break;
				case V4L2_PIX_FMT_YUYV: {
					const unsigned char *p = in + (x / 2) * 4;
					yuv(in[x * 2], p[1], p[3], to);
					break;
				}
				case V4L2_PIX_FMT_UYVY: {
					const unsigned char *p = in + (x / 2) * 4;
					yuv(in[x * 2 + 1], p[0], p[2], to);
					break;
				}
				case V4L2_PIX_FMT_NV12: {
					const unsigned char *p = data + stride * h + (y / 2) * stride + (x / 2) * 2;
					yuv(in[x], p[0], p[1], to);
					break;
				}
				default: {  // YUV420: the U plane, then the V plane
					const unsigned char *u = data + stride * h + (y / 2) * (stride / 2) + x / 2;
					yuv(in[x], *u, u[(stride / 2) * half_h], to);
					break;
				}
			}
		}
	}
	return true;
}

void mirror(Frame &frame) {
	const std::size_t line = static_cast<std::size_t>(frame.width) * 3;
	for (int y = 0; y < frame.height; y++) {
		unsigned char *row = frame.rgb.data() + y * line;
		for (int a = 0, b = frame.width - 1; a < b; a++, b--)
			std::swap_ranges(row + a * 3, row + a * 3 + 3, row + b * 3);
	}
}

std::vector<Mode> Device::modes(const std::string &path, Error &error) {
	const int fd = ::open(path.c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
	if (fd < 0) {
		error = error_of(errno);
		return {};
	}
	std::vector<Mode> found = choose_modes(enumerate(fd));
	::close(fd);
	error = found.empty() ? Error::FAILED : Error::NONE;
	return found;
}

Error Device::open(const std::string &path, const Mode &mode) {
	close();
	fd_ = ::open(path.c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
	if (fd_ < 0) return error_of(errno);
	auto fail = [this](int number) {
		const Error e = error_of(number);
		close();
		return e;
	};

	v4l2_format format{};
	format.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
	format.fmt.pix.width = mode.width;
	format.fmt.pix.height = mode.height;
	format.fmt.pix.pixelformat = mode.format;
	format.fmt.pix.field = V4L2_FIELD_ANY;
	if (control(fd_, VIDIOC_S_FMT, &format) != 0) return fail(errno);
	// the camera answers what it will really give
	if (cost(format.fmt.pix.pixelformat) < 0 || format.fmt.pix.width > MAX_SIDE || format.fmt.pix.height > MAX_SIDE)
		return fail(EINVAL);
	mode_ = {format.fmt.pix.pixelformat, int(format.fmt.pix.width), int(format.fmt.pix.height), mode.fps};
	stride_ = format.fmt.pix.bytesperline;

	v4l2_streamparm rate{};
	rate.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
	rate.parm.capture.timeperframe.numerator = 1;
	rate.parm.capture.timeperframe.denominator = static_cast<std::uint32_t>(std::min(mode.fps, 30.0) + 0.5);
	control(fd_, VIDIOC_S_PARM, &rate);  // not every camera lets it be chosen

	v4l2_requestbuffers request{};
	request.count = BUFFERS;
	request.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
	request.memory = V4L2_MEMORY_MMAP;
	if (control(fd_, VIDIOC_REQBUFS, &request) != 0) return fail(errno);
	if (request.count == 0) return fail(ENOMEM);
	for (unsigned i = 0; i < request.count && i < MAX_ENTRIES; i++) {
		v4l2_buffer buffer{};
		buffer.index = i;
		buffer.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
		buffer.memory = V4L2_MEMORY_MMAP;
		if (control(fd_, VIDIOC_QUERYBUF, &buffer) != 0) return fail(errno);
		void *data = mmap(nullptr, buffer.length, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, buffer.m.offset);
		if (data == MAP_FAILED) return fail(errno);
		buffers_.push_back({data, buffer.length});
		if (control(fd_, VIDIOC_QBUF, &buffer) != 0) return fail(errno);
	}
	int type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
	if (control(fd_, VIDIOC_STREAMON, &type) != 0) return fail(errno);
	return Error::NONE;
}

void Device::close() {
	if (fd_ >= 0) {
		int type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
		control(fd_, VIDIOC_STREAMOFF, &type);
	}
	for (const Buffer &b : buffers_) munmap(b.data, b.size);
	buffers_.clear();
	if (fd_ >= 0) ::close(fd_);
	fd_ = -1;
}

Got Device::read(Frame &out) {
	if (fd_ < 0) return Got::LOST;
	v4l2_buffer newest{};
	bool have = false;
	// at most one round of the buffers, so that a fast camera cannot keep the window busy
	for (std::size_t i = 0; i < buffers_.size(); i++) {
		v4l2_buffer buffer{};
		buffer.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
		buffer.memory = V4L2_MEMORY_MMAP;
		if (control(fd_, VIDIOC_DQBUF, &buffer) != 0) {
			if (errno == EAGAIN || errno == EIO) break;  // EIO: a passing fault
			return Got::LOST;
		}
		if (buffer.index >= buffers_.size()) return Got::LOST;
		if (have && control(fd_, VIDIOC_QBUF, &newest) != 0) return Got::LOST;
		newest = buffer;
		have = true;
	}
	if (!have) return Got::NOTHING;
	const Buffer &b = buffers_[newest.index];
	const bool good = !(newest.flags & V4L2_BUF_FLAG_ERROR) &&
	                  decode(mode_.format, mode_.width, mode_.height, stride_, static_cast<const unsigned char *>(b.data),
	                         std::min<std::size_t>(newest.bytesused, b.size), out);
	if (control(fd_, VIDIOC_QBUF, &newest) != 0) return Got::LOST;
	return good ? Got::FRAME : Got::NOTHING;
}

}  // namespace camera
