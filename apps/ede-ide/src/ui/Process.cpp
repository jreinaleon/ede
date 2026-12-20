// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Process.h"

#include <FL/Fl.H>

#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>

namespace glimmer {

Process::~Process() {
    if (pid_ > 0) {
        on_stdout = nullptr;
        on_stderr = nullptr;
        on_exit = nullptr;
        ::kill(-pid_, SIGKILL);
        ::waitpid(pid_, nullptr, 0);
    }
    close_fd(out_fd_);
    close_fd(err_fd_);
    Fl::remove_timeout(reap_cb, this);
}

void Process::close_fd(int &fd) {
    if (fd >= 0) {
        Fl::remove_fd(fd);
        ::close(fd);
        fd = -1;
    }
}

bool Process::start(const std::string &command, const std::string &dir,
                    const std::string &stdin_file, bool merge_stderr) {
    if (pid_ > 0)
        return false;
    int out[2], err[2] = {-1, -1};
    if (::pipe(out) != 0)
        return false;
    if (!merge_stderr && ::pipe(err) != 0) {
        ::close(out[0]);
        ::close(out[1]);
        return false;
    }
    pid_t pid = ::fork();
    if (pid < 0) {
        ::close(out[0]);
        ::close(out[1]);
        if (err[0] >= 0) {
            ::close(err[0]);
            ::close(err[1]);
        }
        return false;
    }
    if (pid == 0) {
        // Child: own process group so stop() reaches its children too.
        ::setpgid(0, 0);
        int in = ::open(stdin_file.empty() ? "/dev/null" : stdin_file.c_str(), O_RDONLY);
        if (in >= 0) {
            ::dup2(in, 0);
            ::close(in);
        }
        ::dup2(out[1], 1);
        ::dup2(merge_stderr ? out[1] : err[1], 2);
        ::close(out[0]);
        ::close(out[1]);
        if (err[0] >= 0) {
            ::close(err[0]);
            ::close(err[1]);
        }
        if (!dir.empty() && ::chdir(dir.c_str()) != 0)
            _exit(127);
        ::execl("/bin/sh", "sh", "-c", command.c_str(), static_cast<char *>(nullptr));
        _exit(127);
    }
    ::setpgid(pid, pid);  // also from the parent, to avoid a race
    pid_ = pid;
    stopping_ = false;
    ::close(out[1]);
    out_fd_ = out[0];
    ::fcntl(out_fd_, F_SETFL, O_NONBLOCK);
    Fl::add_fd(out_fd_, FL_READ, fd_cb, this);
    if (err[0] >= 0) {
        ::close(err[1]);
        err_fd_ = err[0];
        ::fcntl(err_fd_, F_SETFL, O_NONBLOCK);
        Fl::add_fd(err_fd_, FL_READ, fd_cb, this);
    }
    return true;
}

void Process::fd_cb(int fd, void *data) {
    auto *p = static_cast<Process *>(data);
    char buf[8192];
    for (;;) {
        ssize_t n = ::read(fd, buf, sizeof buf);
        if (n > 0) {
            std::string chunk(buf, size_t(n));
            if (fd == p->out_fd_) {
                if (p->on_stdout)
                    p->on_stdout(chunk);
            } else if (p->on_stderr) {
                p->on_stderr(chunk);
            } else if (p->on_stdout) {
                p->on_stdout(chunk);
            }
            // A callback may have destroyed the descriptor meanwhile.
            if (fd != p->out_fd_ && fd != p->err_fd_)
                return;
            continue;
        }
        if (n < 0 && (errno == EAGAIN || errno == EINTR))
            return;
        // End of file or error.
        if (fd == p->out_fd_)
            p->close_fd(p->out_fd_);
        else if (fd == p->err_fd_)
            p->close_fd(p->err_fd_);
        p->check_finished();
        return;
    }
}

void Process::check_finished() {
    if (out_fd_ >= 0 || err_fd_ >= 0 || pid_ <= 0)
        return;
    reap_cb(this);
}

void Process::reap_cb(void *data) {
    auto *p = static_cast<Process *>(data);
    if (p->pid_ <= 0)
        return;
    int status = 0;
    pid_t r = ::waitpid(p->pid_, &status, WNOHANG);
    if (r == 0) {
        // Output closed but still running: look again shortly.
        Fl::add_timeout(0.1, reap_cb, data);
        return;
    }
    p->pid_ = -1;
    int code = 0;
    if (r > 0) {
        if (WIFEXITED(status))
            code = WEXITSTATUS(status);
        else if (WIFSIGNALED(status))
            code = 128 + WTERMSIG(status);
    }
    if (p->on_exit) {
        auto cb = p->on_exit;  // the callback may delete the Process
        cb(code);
    }
}

void Process::stop() {
    if (pid_ <= 0)
        return;
    stopping_ = true;
    ::kill(-pid_, SIGTERM);
}

bool Process::spawn_detached(const std::string &command, const std::string &dir) {
    pid_t pid = ::fork();
    if (pid < 0)
        return false;
    if (pid == 0) {
        ::setsid();
        pid_t again = ::fork();
        if (again != 0)
            _exit(again < 0 ? 1 : 0);
        int in = ::open("/dev/null", O_RDWR);
        if (in >= 0) {
            ::dup2(in, 0);
            ::close(in);
        }
        if (!dir.empty() && ::chdir(dir.c_str()) != 0)
            _exit(127);
        ::execl("/bin/sh", "sh", "-c", command.c_str(), static_cast<char *>(nullptr));
        _exit(127);
    }
    int status = 0;
    ::waitpid(pid, &status, 0);
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

}  // namespace glimmer
