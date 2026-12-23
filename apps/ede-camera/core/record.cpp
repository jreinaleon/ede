// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "record.h"

#include <memory>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <spawn.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <jpeglib.h>

extern "C" char **environ;

namespace camera {
namespace {

constexpr int QUALITY = 92;
constexpr std::size_t QUEUE = 4;
// seconds given to ffmpeg to complete the file before it is interrupted, and then killed
constexpr int INTERRUPT_AFTER = 5, KILL_AFTER = 15;

std::time_t monotonic() {
	timespec now{};
	clock_gettime(CLOCK_MONOTONIC, &now);
	return now.tv_sec;
}

}  // namespace

std::string new_file(const std::string &dir, const std::string &prefix, const std::string &ending,
                     std::time_t when) {
	std::tm tm{};
	localtime_r(&when, &tm);
	char date[64] = "";
	std::strftime(date, sizeof(date), "%Y-%m-%d_%H-%M-%S", &tm);
	const std::string base = dir + "/" + prefix + "_" + date;
	std::string path = base + ending;
	for (int i = 2; access(path.c_str(), F_OK) == 0; i++) path = base + "_" + std::to_string(i) + ending;
	return path;
}

bool save_jpeg(const std::string &path, const Frame &frame) {
	if (frame.width <= 0 || frame.height <= 0 ||
	    frame.rgb.size() != static_cast<std::size_t>(frame.width) * frame.height * 3)
		return false;
	std::string aside = path + ".XXXXXX";
	const int fd = mkstemp(aside.data());
	if (fd < 0) return false;
	// mkstemp() makes it private: give it what any new file would get
	const mode_t mask = umask(0);
	umask(mask);
	fchmod(fd, 0666 & ~mask);
	std::unique_ptr<std::FILE, int (*)(std::FILE *)> handle(fdopen(fd, "wb"), std::fclose);
	std::FILE *file = handle.get();
	if (!file) {
		close(fd);
		unlink(aside.c_str());
		return false;
	}
	// libjpeg's own error handling ends the program only on a fault of this code
	jpeg_compress_struct jpeg{};
	jpeg_error_mgr error{};
	jpeg.err = jpeg_std_error(&error);
	jpeg_create_compress(&jpeg);
	jpeg_stdio_dest(&jpeg, file);
	jpeg.image_width = frame.width;
	jpeg.image_height = frame.height;
	jpeg.input_components = 3;
	jpeg.in_color_space = JCS_RGB;
	jpeg_set_defaults(&jpeg);
	jpeg_set_quality(&jpeg, QUALITY, TRUE);
	jpeg_start_compress(&jpeg, TRUE);
	while (jpeg.next_scanline < jpeg.image_height) {
		JSAMPROW row = const_cast<unsigned char *>(frame.rgb.data()) +
		               static_cast<std::size_t>(jpeg.next_scanline) * frame.width * 3;
		jpeg_write_scanlines(&jpeg, &row, 1);
	}
	jpeg_finish_compress(&jpeg);
	jpeg_destroy_compress(&jpeg);
	bool ok = std::fflush(file) == 0 && !std::ferror(file) && fsync(fd) == 0;
	ok = std::fclose(handle.release()) == 0 && ok;
	// link() does not replace; rename() where the file system has no links
	if (ok && link(aside.c_str(), path.c_str()) != 0)
		ok = errno != EEXIST && std::rename(aside.c_str(), path.c_str()) == 0;
	unlink(aside.c_str());
	return ok;
}

std::vector<std::string> video_command(int width, int height, double fps, bool sound, const std::string &path) {
	const int rate = fps >= 1 && fps < 30 ? static_cast<int>(fps + 0.5) : 30;
	std::vector<std::string> argv = {"ffmpeg", "-hide_banner", "-loglevel", "error", "-nostdin", "-n",
	                                 // pictures are timed as they arrive, so dropped ones leave no gap
	                                 "-f", "rawvideo", "-pixel_format", "rgb24", "-video_size",
	                                 std::to_string(width) + "x" + std::to_string(height), "-framerate",
	                                 std::to_string(rate), "-use_wallclock_as_timestamps", "1", "-thread_queue_size",
	                                 "64", "-i", "pipe:0"};
	if (sound)
		argv.insert(argv.end(), {"-f", "pulse", "-thread_queue_size", "1024", "-i", "default", "-c:a", "aac"});
	// H.264 wants even sides
	argv.insert(argv.end(), {"-vf", "crop=trunc(iw/2)*2:trunc(ih/2)*2", "-c:v", "libx264", "-preset", "veryfast",
	                         "-pix_fmt", "yuv420p"});
	// the sound would go on for ever
	if (sound) argv.push_back("-shortest");
	argv.insert(argv.end(), {"-movflags", "+faststart", path});
	return argv;
}

Recorder::~Recorder() {
	if (pid_ > 0) {
		kill(pid_, SIGKILL);
		while (waitpid(pid_, nullptr, 0) < 0 && errno == EINTR) {}
		pid_ = -1;
	}
	join();
}

void Recorder::join() {
	{
		std::lock_guard<std::mutex> hold(lock_);
		closing_ = true;
	}
	wake_.notify_one();
	if (writer_.joinable()) writer_.join();
}

bool Recorder::start(const std::vector<std::string> &argv) {
	if (pid_ > 0 || argv.empty()) return false;
	join();
	queue_.clear();
	closing_ = false;
	ok_ = false;
	finishing_ = 0;
	signals_ = 0;
	error_.clear();
	errors_.reset(memfd_create("ede-camera-ffmpeg", MFD_CLOEXEC));
	int ends[2];
	if (!errors_ || pipe2(ends, O_CLOEXEC) != 0) return false;
	edelib::UniqueFd in_read(ends[0]), in_write(ends[1]);

	posix_spawn_file_actions_t actions;
	posix_spawn_file_actions_init(&actions);
	posix_spawn_file_actions_adddup2(&actions, in_read.get(), 0);
	posix_spawn_file_actions_addopen(&actions, 1, "/dev/null", O_WRONLY, 0);
	posix_spawn_file_actions_adddup2(&actions, errors_.get(), 2);
	// the caller ignores SIGPIPE; the program must not inherit that
	posix_spawnattr_t attributes;
	posix_spawnattr_init(&attributes);
	sigset_t defaults;
	sigemptyset(&defaults);
	sigaddset(&defaults, SIGPIPE);
	posix_spawnattr_setsigdefault(&attributes, &defaults);
	posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETSIGDEF);
	std::vector<char *> args;
	for (const std::string &a : argv) args.push_back(const_cast<char *>(a.c_str()));
	args.push_back(nullptr);
	pid_t pid = -1;
	const int rc = posix_spawnp(&pid, args[0], &actions, &attributes, args.data(), environ);
	posix_spawnattr_destroy(&attributes);
	posix_spawn_file_actions_destroy(&actions);
	in_read.reset();
	if (rc != 0) return false;
	pid_ = pid;
	writer_ = std::thread(&Recorder::write_loop, this, std::move(in_write));
	return true;
}

void Recorder::write_loop(edelib::UniqueFd fd) {
	// a write to an ffmpeg that has ended must fail, not end this program
	sigset_t block;
	sigemptyset(&block);
	sigaddset(&block, SIGPIPE);
	pthread_sigmask(SIG_BLOCK, &block, nullptr);
	for (;;) {
		std::vector<unsigned char> picture;
		{
			std::unique_lock<std::mutex> hold(lock_);
			wake_.wait(hold, [this] { return closing_ || !queue_.empty(); });
			if (queue_.empty()) break;
			picture = std::move(queue_.front());
			queue_.pop_front();
		}
		std::size_t done = 0;
		while (done < picture.size()) {
			const ssize_t n = write(fd.get(), picture.data() + done, picture.size() - done);
			if (n < 0 && errno == EINTR) continue;
			if (n <= 0) break;
			done += static_cast<std::size_t>(n);
		}
		if (done < picture.size()) break;  // ffmpeg is gone
	}
}  // closing its end of the pipe tells ffmpeg that the video is complete

void Recorder::add(const Frame &frame) {
	if (pid_ <= 0) return;
	{
		std::lock_guard<std::mutex> hold(lock_);
		if (closing_ || queue_.size() >= QUEUE) return;
		queue_.push_back(frame.rgb);
	}
	wake_.notify_one();
}

void Recorder::finish() {
	if (pid_ <= 0 || finishing_) return;
	finishing_ = monotonic();
	{
		std::lock_guard<std::mutex> hold(lock_);
		closing_ = true;
	}
	wake_.notify_one();
}

bool Recorder::poll() {
	if (pid_ <= 0) return true;
	int status = 0;
	const pid_t got = waitpid(pid_, &status, WNOHANG);
	if (got == 0) {
		const std::time_t waited = finishing_ ? monotonic() - finishing_ : 0;
		if (waited >= KILL_AFTER) kill(pid_, SIGKILL);
		else if (waited >= INTERRUPT_AFTER && signals_ == 0) {
			kill(pid_, SIGINT);
			signals_ = 1;
		}
		return false;
	}
	// 255: interrupted, with the file completed
	ok_ = got == pid_ && WIFEXITED(status) && (WEXITSTATUS(status) == 0 || (signals_ && WEXITSTATUS(status) == 255));
	pid_ = -1;
	join();
	char text[4096];
	const off_t size = lseek(errors_.get(), 0, SEEK_END);
	const off_t from = size > off_t(sizeof(text)) ? size - off_t(sizeof(text)) : 0;
	const ssize_t n = size > 0 ? pread(errors_.get(), text, sizeof(text), from) : 0;
	if (n > 0) {
		std::string all(text, static_cast<std::size_t>(n));
		const std::size_t end = all.find_last_not_of(" \r\n\t");
		if (end != std::string::npos) {
			const std::size_t start = all.rfind('\n', end);
			const std::size_t first = start == std::string::npos ? 0 : start + 1;
			error_ = all.substr(first, end + 1 - first);
		}
	}
	return true;
}

}  // namespace camera
