// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

// Child processes whose output is read from the FLTK event loop.
#pragma once

#include <functional>
#include <string>
#include <sys/types.h>

namespace glimmer {

class Process {
public:
    Process() = default;
    ~Process();  // kills a running process

    Process(const Process &) = delete;
    Process &operator=(const Process &) = delete;

    // Run "/bin/sh -c command" in dir. stdin comes from stdin_file (or
    // /dev/null when empty). With merge_stderr, stderr goes to the same
    // callback as stdout. Returns false if it could not start.
    bool start(const std::string &command, const std::string &dir,
               const std::string &stdin_file = {}, bool merge_stderr = true);

    bool running() const { return pid_ > 0; }
    // Ask the process (and its children) to stop.
    void stop();

    std::function<void(const std::string &)> on_stdout;
    std::function<void(const std::string &)> on_stderr;
    // Exit status as from the shell: the exit code, or 128 + signal.
    std::function<void(int)> on_exit;

    // Start a program that outlives the editor (terminal windows).
    static bool spawn_detached(const std::string &command, const std::string &dir);

private:
    pid_t pid_ = -1;
    int out_fd_ = -1;
    int err_fd_ = -1;
    bool stopping_ = false;

    static void fd_cb(int fd, void *data);
    static void reap_cb(void *data);
    void close_fd(int &fd);
    void check_finished();
};

}  // namespace glimmer
