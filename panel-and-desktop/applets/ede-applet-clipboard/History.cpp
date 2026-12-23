// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "History.h"

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <fcntl.h>
#include <poll.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>

namespace edclip {

namespace {

constexpr size_t MAX_OUTPUT = 64u << 20;

/* length of the valid UTF-8 character at the start of `s`, 0 if there is none */
size_t utf8_length(std::string_view s) {
	const auto first = static_cast<unsigned char>(s[0]);
	size_t n = 0;
	if(first < 0x80) n = 1;
	else if(first >= 0xc2 && first <= 0xdf) n = 2;
	else if((first & 0xf0) == 0xe0) n = 3;
	else if(first >= 0xf0 && first <= 0xf4) n = 4;
	if(n == 0 || n > s.size()) return 0;
	for(size_t i = 1; i < n; i++)
		if((static_cast<unsigned char>(s[i]) & 0xc0) != 0x80) return 0;
	return n;
}

/* "[[ binary data 12 KiB png 640x480 ]]", as cliphist describes a picture */
bool parse_picture(std::string_view text, Entry &e) {
	constexpr std::string_view head = "[[ binary data ", tail = " ]]";
	if(!text.starts_with(head) || !text.ends_with(tail) || text.size() <= head.size() + tail.size())
		return false;
	text = text.substr(head.size(), text.size() - head.size() - tail.size());

	const size_t dim = text.rfind(' ');
	if(dim == std::string_view::npos || dim == 0) return false;
	const size_t fmt = text.rfind(' ', dim - 1);
	if(fmt == std::string_view::npos) return false;

	const std::string_view format = text.substr(fmt + 1, dim - fmt - 1);
	if(format.empty() || !std::ranges::all_of(format, [](char c) { return c >= 'a' && c <= 'z'; }))
		return false;
	e.size = text.substr(0, fmt);
	e.image = format;
	e.dimensions = text.substr(dim + 1);
	return true;
}

std::vector<char *> c_args(const std::vector<std::string> &args) {
	std::vector<char *> argv;
	for(const std::string &a : args) argv.push_back(const_cast<char *>(a.c_str()));
	argv.push_back(nullptr);
	return argv;
}

/* a descriptor that closes itself */
struct Fd {
	int fd = -1;
	~Fd() { reset(); }
	void reset() {
		if(fd >= 0) close(fd);
		fd = -1;
	}
};

bool make_pipe(Fd &read_end, Fd &write_end) {
	int fds[2];
	if(pipe2(fds, O_CLOEXEC) != 0) return false;
	read_end.fd = fds[0];
	write_end.fd = fds[1];
	return true;
}

}

std::vector<Entry> parse_list(std::string_view output, size_t max) {
	std::vector<Entry> list;
	while(!output.empty() && list.size() < max) {
		const size_t end = output.find('\n');
		const std::string_view line = output.substr(0, end);
		output.remove_prefix(end == std::string_view::npos ? output.size() : end + 1);

		const size_t tab = line.find('\t');
		if(tab == std::string_view::npos || tab == 0) continue;
		const std::string_view id = line.substr(0, tab);
		if(!std::ranges::all_of(id, [](char c) { return c >= '0' && c <= '9'; })) continue;

		Entry e;
		e.id = id;
		if(!parse_picture(line.substr(tab + 1), e)) e.preview = line.substr(tab + 1);
		list.push_back(std::move(e));
	}
	return list;
}

std::string shorten(std::string_view text, size_t chars) {
	std::string out;
	size_t count = 0;
	while(!text.empty()) {
		size_t n = utf8_length(text);
		if(n == 0) { /* cliphist cuts its preview by bytes: drop what is not a character */
			text.remove_prefix(1);
			continue;
		}
		if(count == chars) {
			out += "\xe2\x80\xa6";
			break;
		}
		if(n == 1 && (static_cast<unsigned char>(text[0]) < 0x20 || text[0] == 0x7f)) out += ' ';
		else out += text.substr(0, n);
		text.remove_prefix(n);
		count++;
	}
	return out;
}

std::string escape_label(std::string_view text) {
	std::string out;
	for(char c : text) {
		out += c;
		if(c == '&' || c == '@') out += c;
	}
	return out;
}

bool in_path(const char *name) {
	const char *env = std::getenv("PATH");
	std::string_view path = env ? env : "";
	while(!path.empty()) {
		const size_t end = path.find(':');
		const std::string_view dir = path.substr(0, end);
		path.remove_prefix(end == std::string_view::npos ? path.size() : end + 1);
		if(!dir.empty() && access((std::string(dir) + '/' + name).c_str(), X_OK) == 0) return true;
	}
	return false;
}

bool run(const std::vector<std::string> &args, std::string_view input, std::string *output,
         std::chrono::milliseconds timeout) {
	if(args.empty()) return false;
	Fd in_read, in_write, out_read, out_write;
	if(!make_pipe(in_read, in_write)) return false;
	if(output) {
		output->clear();
		if(!make_pipe(out_read, out_write)) return false;
	} else {
		out_write.fd = open("/dev/null", O_WRONLY | O_CLOEXEC);
		if(out_write.fd < 0) return false;
	}

	std::vector<char *> argv = c_args(args);
	const pid_t pid = fork();
	if(pid < 0) return false;
	if(pid == 0) {
		dup2(in_read.fd, STDIN_FILENO);
		dup2(out_write.fd, STDOUT_FILENO);
		execvp(argv[0], argv.data());
		_exit(127);
	}
	in_read.reset();
	out_write.reset();

	/* a program that does not read all its input must not kill the panel with SIGPIPE */
	struct sigaction ignore = {}, old = {};
	ignore.sa_handler = SIG_IGN;
	sigaction(SIGPIPE, &ignore, &old);
	fcntl(in_write.fd, F_SETFL, O_NONBLOCK);
	if(input.empty()) in_write.reset();

	const auto deadline = std::chrono::steady_clock::now() + timeout;
	bool ok = true;
	while(ok && (in_write.fd >= 0 || out_read.fd >= 0)) {
		const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
			deadline - std::chrono::steady_clock::now());
		pollfd fds[2] = {{in_write.fd, POLLOUT, 0}, {out_read.fd, POLLIN, 0}};
		const int n = left.count() > 0 ? poll(fds, 2, static_cast<int>(left.count())) : 0;
		if(n < 0 && errno == EINTR) continue;
		if(n <= 0) {
			ok = false;
			break;
		}
		if(fds[0].revents) {
			const ssize_t w = write(in_write.fd, input.data(), input.size());
			if(w > 0) input.remove_prefix(static_cast<size_t>(w));
			if(input.empty() || (w < 0 && errno != EAGAIN && errno != EINTR)) in_write.reset();
		}
		if(fds[1].revents) {
			char buf[65536];
			const ssize_t r = read(out_read.fd, buf, sizeof(buf));
			if(r > 0) output->append(buf, static_cast<size_t>(r));
			else if(r == 0 || errno != EINTR) out_read.reset();
			if(output->size() > MAX_OUTPUT) ok = false;
		}
	}
	sigaction(SIGPIPE, &old, nullptr);

	/* the pipes are closed (or there was none): wait for the end, within the same time */
	int status = 0;
	while(ok) {
		const pid_t r = waitpid(pid, &status, WNOHANG);
		if(r == pid) return WIFEXITED(status) && WEXITSTATUS(status) == 0;
		if(r < 0 && errno != EINTR) return false;
		if(std::chrono::steady_clock::now() >= deadline) ok = false;
		else usleep(2000);
	}
	kill(pid, SIGKILL);
	while(waitpid(pid, &status, 0) < 0 && errno == EINTR) { }
	return false;
}

bool Child::start(const std::vector<std::string> &args) {
	stop();
	if(args.empty()) return false;
	std::vector<char *> argv = c_args(args);
	const pid_t parent = getpid();
	const pid_t child = fork();
	if(child < 0) return false;
	if(child == 0) {
		prctl(PR_SET_PDEATHSIG, SIGTERM);
		if(getppid() != parent) _exit(0); /* it died before the line above */
		execvp(argv[0], argv.data());
		_exit(127);
	}
	pid = child;
	return true;
}

bool Child::running() {
	if(pid < 0) return false;
	int status = 0;
	if(waitpid(pid, &status, WNOHANG) == 0) return true;
	pid = -1;
	return false;
}

void Child::stop() {
	if(!running()) return;
	kill(pid, SIGTERM);
	/* wl-paste ends at once; SIGKILL is the safeguard so that the panel never waits */
	for(int i = 0; i < 100 && running(); i++) usleep(2000);
	if(pid < 0) return;
	kill(pid, SIGKILL);
	int status = 0;
	waitpid(pid, &status, 0);
	pid = -1;
}

}
