// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// A camera that is not there, for the tests: preloaded, it makes the file named in
// FAKE_CAMERA behave as a V4L2 device that gives coloured bars at 320x240 (YUYV) and
// 640x480 (MJPEG). Its descriptor is a timer, so it can be waited on. While the file named in
// FAKE_CAMERA_GONE exists, the camera has been unplugged.

#include <cerrno>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/timerfd.h>
#include <unistd.h>

#include <jpeglib.h>

namespace {

constexpr unsigned COUNT = 4;
constexpr std::size_t LENGTH = 1024 * 1024;

int camera_fd[8] = {-1, -1, -1, -1, -1, -1, -1, -1};
unsigned char *buffers[COUNT];
bool queued[COUNT];
unsigned width = 320, height = 240;
std::uint32_t format = V4L2_PIX_FMT_YUYV;

bool ours(int fd) {
	for (int f : camera_fd)
		if (f == fd && fd >= 0) return true;
	return false;
}

bool gone() {
	const char *path = std::getenv("FAKE_CAMERA_GONE");
	return path && access(path, F_OK) == 0;
}

// red, green, blue, white, from the left
const unsigned char BARS[4][3] = {{220, 30, 30}, {30, 200, 30}, {30, 30, 220}, {230, 230, 230}};

std::size_t paint(unsigned char *to) {
	if (format == V4L2_PIX_FMT_YUYV) {
		for (unsigned y = 0; y < height; y++)
			for (unsigned x = 0; x < width; x += 2) {
				const unsigned char *c = BARS[x * 4 / width];
				const int r = c[0], g = c[1], b = c[2];
				const unsigned char Y = ((66 * r + 129 * g + 25 * b + 128) >> 8) + 16;
				*to++ = Y;
				*to++ = ((-38 * r - 74 * g + 112 * b + 128) >> 8) + 128;
				*to++ = Y;
				*to++ = ((112 * r - 94 * g - 18 * b + 128) >> 8) + 128;
			}
		return std::size_t(width) * height * 2;
	}
	jpeg_compress_struct jpeg{};
	jpeg_error_mgr error{};
	jpeg.err = jpeg_std_error(&error);
	jpeg_create_compress(&jpeg);
	unsigned char *out = nullptr;
	unsigned long size = 0;
	jpeg_mem_dest(&jpeg, &out, &size);
	jpeg.image_width = width;
	jpeg.image_height = height;
	jpeg.input_components = 3;
	jpeg.in_color_space = JCS_RGB;
	jpeg_set_defaults(&jpeg);
	jpeg_start_compress(&jpeg, TRUE);
	static unsigned char row[640 * 3];
	for (unsigned x = 0; x < width; x++) std::memcpy(row + x * 3, BARS[x * 4 / width], 3);
	JSAMPROW line = row;
	while (jpeg.next_scanline < height) jpeg_write_scanlines(&jpeg, &line, 1);
	jpeg_finish_compress(&jpeg);
	jpeg_destroy_compress(&jpeg);
	std::memcpy(to, out, size);
	std::free(out);
	return size;
}

int answer(unsigned long request, void *arg) {
	if (gone()) {
		errno = ENODEV;
		return -1;
	}
	if (request == VIDIOC_QUERYCAP) {
		auto *c = static_cast<v4l2_capability *>(arg);
		std::memset(c, 0, sizeof(*c));
		std::strcpy(reinterpret_cast<char *>(c->card), "Test camera");
		c->device_caps = V4L2_CAP_VIDEO_CAPTURE | V4L2_CAP_STREAMING;
		c->capabilities = c->device_caps | V4L2_CAP_DEVICE_CAPS;
	} else if (request == VIDIOC_ENUM_FMT) {
		auto *f = static_cast<v4l2_fmtdesc *>(arg);
		if (f->index > 1) return errno = EINVAL, -1;
		f->pixelformat = f->index ? V4L2_PIX_FMT_MJPEG : V4L2_PIX_FMT_YUYV;
	} else if (request == VIDIOC_ENUM_FRAMESIZES) {
		auto *s = static_cast<v4l2_frmsizeenum *>(arg);
		if (s->index > 0) return errno = EINVAL, -1;
		s->type = V4L2_FRMSIZE_TYPE_DISCRETE;
		s->discrete.width = s->pixel_format == V4L2_PIX_FMT_YUYV ? 320 : 640;
		s->discrete.height = s->pixel_format == V4L2_PIX_FMT_YUYV ? 240 : 480;
	} else if (request == VIDIOC_ENUM_FRAMEINTERVALS) {
		auto *i = static_cast<v4l2_frmivalenum *>(arg);
		if (i->index > 0) return errno = EINVAL, -1;
		i->type = V4L2_FRMIVAL_TYPE_DISCRETE;
		i->discrete = {1, 30};
	} else if (request == VIDIOC_S_FMT) {
		auto *f = static_cast<v4l2_format *>(arg);
		format = f->fmt.pix.pixelformat == V4L2_PIX_FMT_MJPEG ? V4L2_PIX_FMT_MJPEG : V4L2_PIX_FMT_YUYV;
		width = format == V4L2_PIX_FMT_YUYV ? 320 : 640;
		height = format == V4L2_PIX_FMT_YUYV ? 240 : 480;
		f->fmt.pix.pixelformat = format;
		f->fmt.pix.width = width;
		f->fmt.pix.height = height;
		f->fmt.pix.bytesperline = format == V4L2_PIX_FMT_YUYV ? width * 2 : 0;
	} else if (request == VIDIOC_REQBUFS) {
		static_cast<v4l2_requestbuffers *>(arg)->count = COUNT;
		std::memset(queued, 0, sizeof(queued));
	} else if (request == VIDIOC_QUERYBUF) {
		auto *b = static_cast<v4l2_buffer *>(arg);
		b->length = LENGTH;
		b->m.offset = b->index * LENGTH;
	} else if (request == VIDIOC_QBUF) {
		queued[static_cast<v4l2_buffer *>(arg)->index] = true;
	} else if (request == VIDIOC_DQBUF) {
		return errno = EINVAL, -1;  // handled by dequeue()
	}
	return 0;
}

int dequeue(int fd, v4l2_buffer *b) {
	std::uint64_t expired = 0;
	if (gone()) return errno = ENODEV, -1;
	if (read(fd, &expired, sizeof(expired)) != sizeof(expired)) return errno = EAGAIN, -1;
	for (unsigned i = 0; i < COUNT; i++)
		if (queued[i]) {
			queued[i] = false;
			b->index = i;
			b->flags = 0;
			b->bytesused = paint(buffers[i]);
			return 0;
		}
	return errno = EAGAIN, -1;
}

}  // namespace

extern "C" {

int open(const char *path, int flags, ...) {
	static auto real = reinterpret_cast<int (*)(const char *, int, ...)>(dlsym(RTLD_NEXT, "open"));
	mode_t mode = 0;
	if (flags & (O_CREAT | O_TMPFILE)) {
		va_list ap;
		va_start(ap, flags);
		mode = va_arg(ap, mode_t);
		va_end(ap);
	}
	const char *fake = std::getenv("FAKE_CAMERA");
	if (!fake || std::strcmp(path, fake) != 0) return real(path, flags, mode);
	if (gone()) return errno = ENODEV, -1;
	const int fd = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK | TFD_CLOEXEC);
	const itimerspec every = {{0, 33000000}, {0, 33000000}};
	timerfd_settime(fd, 0, &every, nullptr);
	for (int &f : camera_fd)
		if (f < 0) {
			f = fd;
			break;
		}
	return fd;
}

int close(int fd) {
	static auto real = reinterpret_cast<int (*)(int)>(dlsym(RTLD_NEXT, "close"));
	for (int &f : camera_fd)
		if (f == fd) f = -1;
	return real(fd);
}

int ioctl(int fd, unsigned long request, ...) __THROW {
	static auto real = reinterpret_cast<int (*)(int, unsigned long, ...)>(dlsym(RTLD_NEXT, "ioctl"));
	va_list ap;
	va_start(ap, request);
	void *arg = va_arg(ap, void *);
	va_end(ap);
	if (!ours(fd)) return real(fd, request, arg);
	if (request == VIDIOC_DQBUF) return dequeue(fd, static_cast<v4l2_buffer *>(arg));
	return answer(request, arg);
}

void *mmap(void *address, size_t length, int protection, int flags, int fd, off_t offset) __THROW {
	static auto real = reinterpret_cast<void *(*)(void *, size_t, int, int, int, off_t)>(dlsym(RTLD_NEXT, "mmap"));
	if (!ours(fd)) return real(address, length, protection, flags, fd, offset);
	void *memory = real(nullptr, length, protection, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	if (memory != MAP_FAILED) buffers[offset / LENGTH] = static_cast<unsigned char *>(memory);
	return memory;
}

}
