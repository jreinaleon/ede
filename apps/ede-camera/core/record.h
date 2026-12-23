// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// The files written: photos as JPEG, videos through ffmpeg. No window here.

#ifndef EDE_CAMERA_CORE_RECORD_H
#define EDE_CAMERA_CORE_RECORD_H

#include "camera.h"

#include <condition_variable>
#include <ctime>
#include <deque>
#include <mutex>
#include <string>
#include <sys/types.h>
#include <thread>
#include <vector>

#include <edelib/Handle.h>

namespace camera {

// "Photo_2026-12-23_10-30-00.jpg" in `dir`, with _2, _3... if it is taken
std::string new_file(const std::string &dir, const std::string &prefix, const std::string &ending,
                     std::time_t when);

// Writes aside and then gives the name, never over a file that is there
bool save_jpeg(const std::string &path, const Frame &frame);

// The command that takes raw pictures on its standard input and writes `path`
std::vector<std::string> video_command(int width, int height, double fps, bool sound, const std::string &path);

// ffmpeg being given pictures. A thread writes them, so that the window never waits for it;
// if ffmpeg is slow, pictures are dropped.
class Recorder {
public:
	Recorder() = default;
	~Recorder();
	Recorder(const Recorder &) = delete;
	Recorder &operator=(const Recorder &) = delete;

	bool start(const std::vector<std::string> &argv);  // no shell
	void add(const Frame &frame);
	void finish();  // no more pictures: ffmpeg completes the file
	bool poll();    // true once it has ended; call it until then
	bool active() const { return pid_ > 0; }
	bool succeeded() const { return ok_; }
	const std::string &error() const { return error_; }  // the last line ffmpeg said

private:
	void write_loop(edelib::UniqueFd fd);
	void join();

	pid_t pid_ = -1;
	edelib::UniqueFd errors_;
	bool ok_ = false;
	std::string error_;
	std::thread writer_;
	std::mutex lock_;
	std::condition_variable wake_;
	std::deque<std::vector<unsigned char>> queue_;
	bool closing_ = false;
	std::time_t finishing_ = 0;
	int signals_ = 0;
};

}  // namespace camera

#endif
