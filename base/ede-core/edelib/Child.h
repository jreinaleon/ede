// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: LGPL-2.0-or-later

/*
 * A program run beside the caller, with no shell: its input is given whole, its output and
 * errors are read with poll() from the window's loop, so nothing blocks. Header-only.
 */

#ifndef __EDELIB_CHILD_H__
#define __EDELIB_CHILD_H__

#include <cerrno>
#include <csignal>
#include <cstddef>
#include <cstdlib>
#include <fcntl.h>
#include <spawn.h>
#include <string>
#include <sys/mman.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

extern "C" char **environ;

namespace edelib {

class Child {
public:
  Child() = default;
  Child(const Child &) = delete;
  Child &operator=(const Child &) = delete;
  ~Child() { stop(); }  // a child still running is killed

  // `input` goes to its standard input; `input_file`, if given, is used instead.
  // With `capture` false its output is thrown away (wl-copy leaves a process behind that
  // would keep a pipe open). False if it cannot be started.
  bool start(const std::vector<std::string> &argv, const std::string &input = {},
             const std::string &input_file = {}, bool capture = true) {
    stop();
    out_.clear();
    err_.clear();
    ok_ = false;
    truncated_ = false;
    code_ = -1;
    if (argv.empty()) return false;

    const int in = input_file.empty() ? memory_file(input) : open(input_file.c_str(), O_RDONLY | O_CLOEXEC);
    if (in < 0) return false;
    int out[2] = {-1, -1}, err[2] = {-1, -1};
    if (capture && (pipe2(out, O_CLOEXEC) != 0 || pipe2(err, O_CLOEXEC) != 0)) {
      for (int fd : {in, out[0], out[1], err[0], err[1]})
        if (fd >= 0) close(fd);
      return false;
    }

    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, in, 0);
    if (capture) {
      posix_spawn_file_actions_adddup2(&actions, out[1], 1);
      posix_spawn_file_actions_adddup2(&actions, err[1], 2);
    } else {
      posix_spawn_file_actions_addopen(&actions, 1, "/dev/null", O_WRONLY, 0);
      posix_spawn_file_actions_addopen(&actions, 2, "/dev/null", O_WRONLY, 0);
    }
    std::vector<char *> args;
    for (const std::string &a : argv) args.push_back(const_cast<char *>(a.c_str()));
    args.push_back(nullptr);
    pid_t pid = -1;
    const int rc = posix_spawnp(&pid, args[0], &actions, nullptr, args.data(), environ);
    posix_spawn_file_actions_destroy(&actions);
    close(in);
    if (capture) {
      close(out[1]);
      close(err[1]);
      fcntl(out[0], F_SETFL, O_NONBLOCK);
      fcntl(err[0], F_SETFL, O_NONBLOCK);
      out_fd_ = out[0];
      err_fd_ = err[0];
    }
    if (rc != 0) {
      stop();
      return false;
    }
    pid_ = pid;
    return true;
  }

  // How much of its output and errors is kept (the last bytes)
  void set_output_limit(std::size_t bytes) { limit_ = bytes; }

  // True once it has ended
  bool poll() {
    if (pid_ <= 0) return true;
    drain(out_fd_, out_);
    drain(err_fd_, err_);
    int status = 0;
    const pid_t got = waitpid(pid_, &status, WNOHANG);
    if (got == 0) return false;
    code_ = got == pid_ && WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    ok_ = code_ == 0;
    drain(out_fd_, out_);
    drain(err_fd_, err_);
    pid_ = -1;
    stop();  // closes the pipes
    return true;
  }

  bool running() const { return pid_ > 0; }
  bool succeeded() const { return ok_; }
  int exit_code() const { return code_; }        // -1: killed, or not ended yet
  bool truncated() const { return truncated_; }  // some output was dropped
  const std::string &output() const { return out_; }  // standard output
  const std::string &errors() const { return err_; }  // standard error

  // SIGINT: asks a program such as wf-recorder to finish its file and end
  void interrupt() {
    if (pid_ > 0) kill(pid_, SIGINT);
  }

  void stop() {  // kills it
    if (pid_ > 0) {
      kill(pid_, SIGKILL);
      while (waitpid(pid_, nullptr, 0) < 0 && errno == EINTR) {}
      pid_ = -1;
    }
    for (int *fd : {&out_fd_, &err_fd_})
      if (*fd >= 0) {
        close(*fd);
        *fd = -1;
      }
  }

private:
  // Safeguard: unless the caller says so, no program run here says more than this
  static constexpr std::size_t MAX_OUTPUT = 64 * 1024;

  // The input as a file in memory: nothing blocks, whatever its size and the child's reading
  static int memory_file(const std::string &text) {
    const int fd = memfd_create("ede-child", MFD_CLOEXEC);
    if (fd < 0) return -1;
    if (write(fd, text.data(), text.size()) != ssize_t(text.size()) || lseek(fd, 0, SEEK_SET) != 0) {
      close(fd);
      return -1;
    }
    return fd;
  }

  void drain(int &fd, std::string &into) {
    char buf[4096];
    while (fd >= 0) {
      const ssize_t n = read(fd, buf, sizeof(buf));
      if (n > 0) {
        into.append(buf, std::size_t(n));
        // the end is what matters: a failing program says why last
        if (into.size() > limit_) {
          into.erase(0, into.size() - limit_);
          truncated_ = true;
        }
      } else if (n < 0 && errno == EINTR) {
        continue;
      } else {
        if (n == 0 || errno != EAGAIN) {
          close(fd);
          fd = -1;
        }
        return;
      }
    }
  }

  pid_t pid_ = -1;
  int out_fd_ = -1, err_fd_ = -1;
  std::string out_, err_;
  bool ok_ = false;
  bool truncated_ = false;
  int code_ = -1;
  std::size_t limit_ = MAX_OUTPUT;
};

// True if the program is in PATH
inline bool have_program(const std::string &name) {
  const char *path = std::getenv("PATH");
  const std::string dirs = path ? path : "";
  for (std::size_t pos = 0; pos < dirs.size();) {
    std::size_t end = dirs.find(':', pos);
    if (end == std::string::npos) end = dirs.size();
    if (end > pos && access((dirs.substr(pos, end - pos) + "/" + name).c_str(), X_OK) == 0) return true;
    pos = end + 1;
  }
  return false;
}

}

#endif
