// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: LGPL-2.0-or-later

/*
 * Owners for what the C library hands out: FILE, popen(), DIR, malloc'ed memory and file
 * descriptors. Header-only.
 */

#ifndef __EDELIB_HANDLE_H__
#define __EDELIB_HANDLE_H__

#include <cstdio>
#include <cstdlib>
#include <memory>
#include <utility>

#include <dirent.h>
#include <unistd.h>

namespace edelib {

struct FileCloser {
  void operator()(FILE *f) const { std::fclose(f); }
};
struct PipeCloser {
  void operator()(FILE *f) const { pclose(f); }
};
struct DirCloser {
  void operator()(DIR *d) const { closedir(d); }
};
struct FreeDeleter {
  void operator()(void *p) const { std::free(p); }
};

/* fopen(), fdopen(); release() it to read the result of fclose() */
using FileHandle = std::unique_ptr<FILE, FileCloser>;
/* popen(); release() it to read the status of pclose() */
using PipeHandle = std::unique_ptr<FILE, PipeCloser>;
using DirHandle = std::unique_ptr<DIR, DirCloser>;
/* memory from strdup(), realpath() and other C functions */
template <class T> using MallocPtr = std::unique_ptr<T, FreeDeleter>;

/* a file descriptor, closed on destruction; -1 is "none" */
class UniqueFd {
public:
  UniqueFd() = default;
  explicit UniqueFd(int fd) : fd_(fd) {}
  UniqueFd(UniqueFd &&other) noexcept : fd_(other.release()) {}
  UniqueFd &operator=(UniqueFd &&other) noexcept {
    reset(other.release());
    return *this;
  }
  UniqueFd(const UniqueFd &) = delete;
  UniqueFd &operator=(const UniqueFd &) = delete;
  ~UniqueFd() { reset(); }

  int get() const { return fd_; }
  explicit operator bool() const { return fd_ >= 0; }
  int release() { return std::exchange(fd_, -1); }
  void reset(int fd = -1) {
    if (fd_ >= 0)
      ::close(fd_);
    fd_ = fd;
  }

private:
  int fd_ = -1;
};

}  // namespace edelib

#endif
