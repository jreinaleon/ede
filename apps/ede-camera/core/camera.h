// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// The cameras of the computer (Video4Linux2) and their pictures. No window here.

#ifndef EDE_CAMERA_CORE_CAMERA_H
#define EDE_CAMERA_CORE_CAMERA_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace camera {

struct Info {
	std::string path;  // /dev/video0
	std::string name;  // what the camera calls itself
};

struct Mode {
	std::uint32_t format = 0;  // V4L2 fourcc
	int width = 0, height = 0;
	double fps = 0;
};

// 8-bit RGB, no padding
struct Frame {
	int width = 0, height = 0;
	std::vector<unsigned char> rgb;
};

// The devices in `dev` that take pictures
std::vector<Info> list(const std::string &dev = "/dev");

// One mode per size of the formats that can be read here, the largest first: the fastest of
// each size, and the one that costs least to read when two are as fast
std::vector<Mode> choose_modes(std::vector<Mode> all);

// The mode to start with: the largest up to 1280x720, else the smallest
std::size_t preferred_mode(const std::vector<Mode> &modes);

// One picture as the camera gives it, to RGB; false if it is damaged or short
bool decode(std::uint32_t format, int width, int height, std::size_t stride, const unsigned char *data,
            std::size_t size, Frame &out);

void mirror(Frame &frame);

enum class Error { NONE, BUSY, DENIED, FAILED };

enum class Got {
	FRAME,    // a new picture
	NOTHING,  // none yet (or a damaged one)
	LOST      // the camera is gone or has failed
};

class Device {
public:
	Device() = default;
	~Device() { close(); }
	Device(const Device &) = delete;
	Device &operator=(const Device &) = delete;

	// What the camera offers, after choose_modes(); empty with `error` set if it cannot be opened
	static std::vector<Mode> modes(const std::string &path, Error &error);

	// Starts taking pictures
	Error open(const std::string &path, const Mode &mode);
	void close();

	// Readable when there is a picture to read; -1 when closed
	int fd() const { return fd_; }

	// The newest picture; older ones that wait are dropped
	Got read(Frame &out);

	const Mode &mode() const { return mode_; }  // what the camera really gives

private:
	struct Buffer {
		void *data;
		std::size_t size;
	};
	int fd_ = -1;
	std::size_t stride_ = 0;
	Mode mode_;
	std::vector<Buffer> buffers_;
};

}  // namespace camera

#endif
