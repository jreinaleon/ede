// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "pactl.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

namespace mixer {
namespace {

// What follows "prefix", or nothing
std::optional<std::string> after(const std::string &line, const std::string &prefix) {
	if (line.compare(0, prefix.size(), prefix) != 0) return std::nullopt;
	return line.substr(prefix.size());
}

int to_int(const std::string &text, int fallback = -1) {
	if (text.empty() || !std::isdigit(static_cast<unsigned char>(text[0]))) return fallback;
	const long v = std::strtol(text.c_str(), nullptr, 10);
	return v > 0x7fffffffL ? fallback : static_cast<int>(v);
}

// "front-left: 42598 /  65% / -11.22 dB,   front-right: ..."
std::vector<long> volumes_of(const std::string &text) {
	std::vector<long> out;
	for (std::size_t at = text.find(": "); at != std::string::npos; at = text.find(": ", at + 2)) {
		const char *start = text.c_str() + at + 2;
		char *end = nullptr;
		const long v = std::strtol(start, &end, 10);
		if (end == start || v < 0) continue;
		while (*end == ' ') end++;
		if (*end == '/') out.push_back(v);
	}
	return out;
}

// application.name = "A \"quoted\" name"
std::optional<std::string> property(const std::string &line, const std::string &key) {
	auto rest = after(line, key + " = \"");
	if (!rest || rest->empty() || rest->back() != '"') return std::nullopt;
	rest->pop_back();
	std::string out;
	for (std::size_t i = 0; i < rest->size(); i++) {
		if ((*rest)[i] == '\\' && i + 1 < rest->size()) i++;
		out += (*rest)[i];
	}
	return out;
}

// "analog-output-speaker: Speakers (type: Speaker, priority: 100, not available)"
std::optional<Port> port_of(const std::string &line) {
	const std::size_t colon = line.find(": "), paren = line.rfind(" (");
	if (colon == std::string::npos || paren == std::string::npos || paren < colon + 2) return std::nullopt;
	Port p;
	p.name = line.substr(0, colon);
	p.description = line.substr(colon + 2, paren - colon - 2);
	p.available = line.find("not available", paren) == std::string::npos;
	return p;
}

const char *header(Kind kind) {
	switch (kind) {
	case Kind::Output: return "Sink #";
	case Kind::Input: return "Source #";
	case Kind::Playback: return "Sink Input #";
	default: return "Source Output #";
	}
}

// The environment of pactl: its messages in English (they are read), the text in UTF-8
std::vector<std::string> english_environment() {
	std::vector<std::string> env;
	for (char **e = environ; *e; e++) {
		const std::string v = *e;
		if (v.starts_with("LC_") || v.starts_with("LANG=") || v.starts_with("LANGUAGE=")) continue;
		env.push_back(v);
	}
	env.push_back("LC_ALL=C.UTF-8");
	return env;
}

// Starts pactl with its output in a pipe
bool spawn(const std::vector<std::string> &arguments, pid_t &pid, int &fd) {
	int ends[2];
	if (pipe2(ends, O_CLOEXEC) != 0) return false;

	std::vector<std::string> words{"pactl"};
	words.insert(words.end(), arguments.begin(), arguments.end());
	std::vector<std::string> env = english_environment();
	std::vector<char *> argv, envp;
	for (std::string &w : words) argv.push_back(w.data());
	for (std::string &e : env) envp.push_back(e.data());
	argv.push_back(nullptr);
	envp.push_back(nullptr);

	posix_spawn_file_actions_t actions;
	posix_spawn_file_actions_init(&actions);
	posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
	posix_spawn_file_actions_adddup2(&actions, ends[1], STDOUT_FILENO);
	posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
	const int failed = posix_spawnp(&pid, "pactl", &actions, nullptr, argv.data(), envp.data());
	posix_spawn_file_actions_destroy(&actions);
	close(ends[1]);
	if (failed) {
		close(ends[0]);
		return false;
	}
	fd = ends[0];
	return true;
}

int reap(pid_t pid) {
	int status = 0;
	while (waitpid(pid, &status, 0) < 0)
		if (errno != EINTR) return -1;
	return status;
}

}  // namespace

std::vector<Item> parse_list(const std::string &text, Kind kind) {
	std::vector<Item> items;
	enum class Section { None, Properties, Ports } section = Section::None;
	bool inside = false;
	std::size_t start = 0;
	while (start < text.size()) {
		std::size_t end = text.find('\n', start);
		if (end == std::string::npos) end = text.size();
		std::string line = text.substr(start, end - start);
		start = end + 1;

		if (auto n = after(line, header(kind))) {
			items.emplace_back();
			items.back().index = to_int(*n);
			inside = items.back().index >= 0;
			if (!inside) items.pop_back();
			section = Section::None;
			continue;
		}
		if (!inside || line.empty() || line[0] != '\t') continue;
		Item &item = items.back();
		if (line.size() > 1 && line[1] == '\t') {
			const std::string value = line.substr(2);
			if (section == Section::Ports) {
				if (auto p = port_of(value)) item.ports.push_back(*p);
			} else if (section == Section::Properties) {
				if (auto v = property(value, "application.name")) item.application = *v;
				if (auto v = property(value, "media.name")) item.media = *v;
			}
			continue;
		}
		line.erase(0, 1);
		section = line == "Properties:" ? Section::Properties : line == "Ports:" ? Section::Ports : Section::None;
		if (auto v = after(line, "Name: ")) item.name = *v;
		else if (auto v = after(line, "Description: ")) item.description = *v;
		else if (auto v = after(line, "Mute: ")) item.muted = *v == "yes";
		else if (auto v = after(line, "Volume: ")) item.volumes = volumes_of(*v);
		else if (auto v = after(line, "Active Port: ")) item.active_port = *v;
		else if (auto v = after(line, "Monitor of Sink: ")) item.monitor = *v != "n/a";
		else if (auto v = after(line, "Sink: "); v && kind == Kind::Playback) item.device = to_int(*v);
		else if (auto v = after(line, "Source: "); v && kind == Kind::Recording) item.device = to_int(*v);
	}
	return items;
}

int percent(const std::vector<long> &volumes) {
	if (volumes.empty()) return 0;
	const long long top = *std::max_element(volumes.begin(), volumes.end());
	return static_cast<int>((top * 100 + NORMAL_VOLUME / 2) / NORMAL_VOLUME);
}

std::vector<long> scaled(const std::vector<long> &shape, int value) {
	const long long target = static_cast<long long>(std::clamp(value, 0, 100)) * NORMAL_VOLUME / 100;
	const long top = shape.empty() ? 0 : *std::max_element(shape.begin(), shape.end());
	std::vector<long> out;
	for (long v : shape) out.push_back(static_cast<long>(top > 0 ? v * target / top : target));
	return out;
}

bool is_relevant_event(const std::string &line) {
	// Every run of pactl is a "client" event: reading again for those would never end
	const std::size_t on = line.find("' on ");
	if (!line.starts_with("Event '") || on == std::string::npos) return false;
	const std::string what = line.substr(on + 5);
	for (const char *kind : {"sink #", "source #", "sink-input #", "source-output #", "server", "card #"})
		if (what.starts_with(kind)) return true;
	return false;
}

std::optional<std::string> pactl(const std::vector<std::string> &arguments, int timeout_ms) {
	pid_t pid = -1;
	int fd = -1;
	if (!spawn(arguments, pid, fd)) return std::nullopt;

	using clock = std::chrono::steady_clock;
	const auto deadline = clock::now() + std::chrono::milliseconds(timeout_ms);
	std::string out;
	bool complete = false;
	while (out.size() < (1u << 20)) {
		const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - clock::now()).count();
		if (left <= 0) break;
		pollfd p{fd, POLLIN, 0};
		const int ready = poll(&p, 1, static_cast<int>(left));
		if (ready < 0 && errno == EINTR) continue;
		if (ready <= 0) break;
		char buf[4096];
		const ssize_t n = read(fd, buf, sizeof buf);
		if (n < 0 && errno == EINTR) continue;
		if (n <= 0) {
			complete = n == 0;
			break;
		}
		out.append(buf, static_cast<std::size_t>(n));
	}
	close(fd);
	if (!complete) kill(pid, SIGKILL);
	const int status = reap(pid);
	if (!complete || !WIFEXITED(status) || WEXITSTATUS(status) != 0) return std::nullopt;
	return out;
}

bool installed() { return pactl({"--version"}).has_value(); }

bool Monitor::start() {
	stop();
	return spawn({"subscribe"}, pid_, fd_);
}

void Monitor::stop() {
	if (fd_ >= 0) close(fd_);
	fd_ = -1;
	if (pid_ > 0) {
		kill(pid_, SIGKILL);
		reap(pid_);
	}
	pid_ = -1;
	buffer_.clear();
}

bool Monitor::read(bool &changed) {
	changed = false;
	char buf[4096];
	const ssize_t n = ::read(fd_, buf, sizeof buf);
	if (n < 0 && errno == EINTR) return true;
	if (n <= 0) return false;
	buffer_.append(buf, static_cast<std::size_t>(n));
	std::size_t end;
	while ((end = buffer_.find('\n')) != std::string::npos) {
		if (is_relevant_event(buffer_.substr(0, end))) changed = true;
		buffer_.erase(0, end + 1);
	}
	if (buffer_.size() > 4096) buffer_.clear();
	return true;
}

}  // namespace mixer
