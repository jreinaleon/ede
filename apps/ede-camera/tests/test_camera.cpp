// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// The reading of pictures, the files written and, with the made-up camera preloaded, the
// capture and the recording.

#include "camera.h"
#include "record.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <linux/videodev2.h>
#include <poll.h>
#include <string>
#include <unistd.h>

#include <jpeglib.h>

namespace fs = std::filesystem;

namespace {

int failures = 0;

void check(bool ok, const char *what, int line) {
	if (ok) return;
	std::fprintf(stderr, "line %d: %s\n", line, what);
	failures++;
}
#define CHECK(x) check((x), #x, __LINE__)

bool near(const unsigned char *p, int r, int g, int b) {
	return std::abs(p[0] - r) < 20 && std::abs(p[1] - g) < 20 && std::abs(p[2] - b) < 20;
}

void test_decode() {
	camera::Frame f;
	// two white and then two black pixels, two lines
	const unsigned char yuyv[] = {235, 128, 235, 128, 16, 128, 16, 128, 235, 128, 235, 128, 16, 128, 16, 128};
	CHECK(camera::decode(V4L2_PIX_FMT_YUYV, 4, 2, 0, yuyv, sizeof(yuyv), f));
	CHECK(near(&f.rgb[0], 255, 255, 255) && near(&f.rgb[2 * 3], 0, 0, 0));
	CHECK(!camera::decode(V4L2_PIX_FMT_YUYV, 4, 2, 0, yuyv, sizeof(yuyv) - 1, f));
	camera::mirror(f);
	CHECK(near(&f.rgb[0], 0, 0, 0) && near(&f.rgb[3 * 3], 255, 255, 255));

	// 2x2 grey planes with red in the chroma
	const unsigned char nv12[] = {81, 81, 81, 81, 90, 240};
	CHECK(camera::decode(V4L2_PIX_FMT_NV12, 2, 2, 2, nv12, sizeof(nv12), f));
	CHECK(near(&f.rgb[9], 255, 0, 0));
	CHECK(camera::decode(V4L2_PIX_FMT_YUV420, 2, 2, 2, nv12, sizeof(nv12), f));
	CHECK(near(&f.rgb[9], 255, 0, 0));
	CHECK(!camera::decode(V4L2_PIX_FMT_NV12, 2, 2, 2, nv12, 5, f));

	const unsigned char bgr[] = {1, 2, 3, 0, 4, 5, 6};  // one byte of padding
	CHECK(camera::decode(V4L2_PIX_FMT_BGR24, 1, 2, 4, bgr, sizeof(bgr), f));
	CHECK(f.rgb[0] == 3 && f.rgb[2] == 1 && f.rgb[3] == 6);

	const unsigned char rubbish[] = {0xff, 0xd8, 1, 2, 3};
	CHECK(!camera::decode(V4L2_PIX_FMT_MJPEG, 16, 16, 0, rubbish, sizeof(rubbish), f));
	CHECK(!camera::decode(V4L2_PIX_FMT_H264, 2, 2, 0, nv12, sizeof(nv12), f));
	CHECK(!camera::decode(V4L2_PIX_FMT_YUYV, 0, 2, 0, yuyv, sizeof(yuyv), f));
}

void test_modes() {
	const auto modes = camera::choose_modes({{V4L2_PIX_FMT_YUYV, 640, 480, 30},
	                                         {V4L2_PIX_FMT_MJPEG, 640, 480, 30},
	                                         {V4L2_PIX_FMT_YUYV, 1920, 1080, 5},
	                                         {V4L2_PIX_FMT_MJPEG, 1920, 1080, 30},
	                                         {V4L2_PIX_FMT_H264, 3840, 2160, 30}});
	CHECK(modes.size() == 2);
	CHECK(modes[0].width == 1920 && modes[0].format == V4L2_PIX_FMT_MJPEG);
	CHECK(modes[1].format == V4L2_PIX_FMT_YUYV);
	CHECK(camera::preferred_mode(modes) == 1);
}

std::pair<int, int> jpeg_size(const std::string &path) {
	std::FILE *file = std::fopen(path.c_str(), "rb");
	if (!file) return {0, 0};
	jpeg_decompress_struct jpeg{};
	jpeg_error_mgr error{};
	jpeg.err = jpeg_std_error(&error);
	jpeg_create_decompress(&jpeg);
	jpeg_stdio_src(&jpeg, file);
	jpeg_read_header(&jpeg, TRUE);
	const std::pair<int, int> size{jpeg.image_width, jpeg.image_height};
	jpeg_destroy_decompress(&jpeg);
	std::fclose(file);
	return size;
}

void test_files(const fs::path &dir) {
	camera::Frame f{8, 4, std::vector<unsigned char>(8 * 4 * 3, 100)};
	const std::string first = camera::new_file(dir, "Photo", ".jpg", 0);
	CHECK(camera::save_jpeg(first, f));
	CHECK(jpeg_size(first) == std::make_pair(8, 4));
	const std::string second = camera::new_file(dir, "Photo", ".jpg", 0);
	CHECK(second != first && second.ends_with("_2.jpg"));
	CHECK(!camera::save_jpeg(first, f));  // never over a file
	CHECK(!camera::save_jpeg((dir / "none/x.jpg").string(), f));
	CHECK(!camera::save_jpeg(second, camera::Frame{}));
	int entries = 0;
	for ([[maybe_unused]] const auto &e : fs::directory_iterator(dir)) entries++;
	CHECK(entries == 1);  // nothing left aside
}

bool next_frame(camera::Device &device, camera::Frame &frame) {
	for (int i = 0; i < 50; i++) {
		pollfd p{device.fd(), POLLIN, 0};
		poll(&p, 1, 200);
		const camera::Got got = device.read(frame);
		if (got == camera::Got::FRAME) return true;
		if (got == camera::Got::LOST) return false;
	}
	return false;
}

bool wait_end(camera::Recorder &recorder) {
	for (int i = 0; i < 600; i++) {
		if (recorder.poll()) return true;
		usleep(50000);
	}
	return false;
}

void test_capture(const fs::path &dir) {
	const std::string node = dir / "video0";
	std::ofstream(node) << "";
	std::ofstream(dir / "video-not") << "";

	const auto found = camera::list(dir);
	CHECK(found.size() == 1);
	if (found.empty()) return;
	CHECK(found[0].name == "Test camera");
	camera::Error error{};
	const auto modes = camera::Device::modes(node, error);
	CHECK(modes.size() == 2 && error == camera::Error::NONE);
	if (modes.size() != 2) return;

	camera::Device device;
	camera::Frame frame;
	for (const camera::Mode &mode : modes) {  // MJPEG 640x480, then YUYV 320x240
		CHECK(device.open(node, mode) == camera::Error::NONE);
		for (int i = 0; i < 6; i++) CHECK(next_frame(device, frame));
		CHECK(frame.width == mode.width && frame.height == mode.height);
		const unsigned char *middle = &frame.rgb[std::size_t(frame.height / 2) * frame.width * 3];
		CHECK(near(middle + 10 * 3, 220, 30, 30));
		CHECK(near(middle + (frame.width - 10) * 3, 230, 230, 230));
	}

	camera::Recorder recorder;
	CHECK(recorder.start({"false"}));
	recorder.add(frame);
	CHECK(wait_end(recorder) && !recorder.succeeded());
	CHECK(!recorder.start({"/no/such/program"}));

	if (std::system("command -v ffmpeg >/dev/null") == 0) {
		const std::string video = dir / "v.mp4";
		CHECK(recorder.start(camera::video_command(frame.width, frame.height, 30, false, video)));
		for (int i = 0; i < 30; i++) {
			CHECK(next_frame(device, frame));
			recorder.add(frame);
		}
		recorder.finish();
		CHECK(wait_end(recorder) && recorder.succeeded());
		CHECK(fs::exists(video) && fs::file_size(video) > 500);
	} else
		std::puts("no ffmpeg: recording not tried");

	// unplugged
	setenv("FAKE_CAMERA_GONE", node.c_str(), 1);
	usleep(100000);
	CHECK(device.read(frame) == camera::Got::LOST);
	CHECK(camera::list(dir).empty());
	unsetenv("FAKE_CAMERA_GONE");
}

}  // namespace

int main(int argc, char **argv) {
	if (argc < 2) return 1;
	char name[] = "/tmp/ede-camera-test-XXXXXX";
	if (!mkdtemp(name)) return 1;
	const fs::path root = name;
	// run again with the made-up camera loaded
	const char *fake = std::getenv("FAKE_CAMERA");
	if (!fake) {
		setenv("LD_PRELOAD", argv[1], 1);
		setenv("FAKE_CAMERA", (root / "dev/video0").c_str(), 1);
		fs::remove(root);
		execv(argv[0], argv);
		return 1;
	}
	fs::remove(root);
	const fs::path dev = fs::path(fake).parent_path();
	const fs::path base = dev.parent_path();
	fs::create_directories(dev);
	fs::create_directories(base / "photos");
	test_decode();
	test_modes();
	test_files(base / "photos");
	test_capture(dev);
	fs::remove_all(base);
	return failures ? 1 : 0;
}
