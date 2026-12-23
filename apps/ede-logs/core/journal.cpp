// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "journal.h"

#include <cerrno>
#include <charconv>
#include <csignal>
#include <cwchar>
#include <cwctype>
#include <fcntl.h>
#include <nlohmann/json.hpp>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

namespace logs {

namespace {

constexpr std::size_t LINE_MAX_BYTES = 1 << 20;    // a longer entry is left out
constexpr std::size_t READ_AT_ONCE = 512 * 1024;   // so that a flood never stops the window
constexpr std::size_t ERRORS_MAX = 4096;

// The fields asked for. Others can be huge (the memory of a crashed program).
constexpr const char *FIELDS =
    "MESSAGE,PRIORITY,SYSLOG_IDENTIFIER,SYSLOG_FACILITY,_COMM,_EXE,_CMDLINE,_PID,_UID,_GID,"
    "_SYSTEMD_UNIT,_SYSTEMD_USER_UNIT,UNIT,USER_UNIT,_TRANSPORT,_HOSTNAME,_KERNEL_SUBSYSTEM,"
    "_KERNEL_DEVICE,CODE_FILE,CODE_LINE,CODE_FUNC,ERRNO";

// The value of a field as text. journalctl writes a string, an array of bytes (not printable
// or not UTF-8), an array of values (a field given twice) or null (too large).
std::string value_text(const nlohmann::json &value) {
	if (value.is_string()) return value.get<std::string>();
	if (!value.is_array()) return {};
	std::string out;
	if (!value.empty() && value.front().is_number()) {
		for (const auto &byte : value)
			if (byte.is_number()) out += static_cast<char>(byte.get<int>() & 0xff);
		return out;
	}
	for (const auto &one : value) {
		if (!out.empty()) out += '\n';
		out += value_text(one);
	}
	return out;
}

std::string field(const nlohmann::json &object, const char *name) {
	const auto it = object.find(name);
	return it == object.end() ? std::string() : printable(value_text(*it));
}

nlohmann::json parse_line(std::string_view line) {
	if (line.empty() || line.front() != '{') return nullptr;
	auto object = nlohmann::json::parse(line, nullptr, false);
	return object.is_object() ? object : nlohmann::json(nullptr);
}

template <typename T>
void number(const std::string &text, T &out) {
	T value{};
	const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
	if (result.ec == std::errc() && result.ptr == text.data() + text.size()) out = value;
}

// Bytes of the UTF-8 character at p, or 0 if it is not one
std::size_t utf8_length(std::string_view p) {
	const auto first = static_cast<unsigned char>(p[0]);
	const std::size_t length = first < 0x80 ? 1 : first < 0xc2 ? 0 : first < 0xe0 ? 2 : first < 0xf0 ? 3
	                           : first < 0xf5 ? 4 : 0;
	if (length == 0 || length > p.size()) return 0;
	for (std::size_t i = 1; i < length; i++)
		if ((static_cast<unsigned char>(p[i]) & 0xc0) != 0x80) return 0;
	const auto second = length > 1 ? static_cast<unsigned char>(p[1]) : 0;
	if ((first == 0xe0 && second < 0xa0) || (first == 0xed && second > 0x9f) || (first == 0xf0 && second < 0x90) ||
	    (first == 0xf4 && second > 0x8f))
		return 0;
	return length;
}

std::wstring lower(std::string_view text) {
	std::wstring out;
	std::mbstate_t state{};
	while (!text.empty()) {
		wchar_t c = 0;
		std::size_t n = std::mbrtowc(&c, text.data(), text.size(), &state);
		if (n == 0 || n > text.size()) {  // not a character of the locale: the byte as it is
			c = static_cast<unsigned char>(text.front());
			n = 1;
			state = {};
		}
		out += static_cast<wchar_t>(std::towlower(static_cast<wint_t>(c)));
		text.remove_prefix(n);
	}
	return out;
}

void close_fd(int &fd) {
	if (fd >= 0) close(fd);
	fd = -1;
}

}  // namespace

std::string escape_regex(std::string_view text) {
	std::string out;
	for (char c : text) {
		const auto byte = static_cast<unsigned char>(c);
		if (byte < 0x80 && !std::isalnum(byte) && byte >= 0x20) out += '\\';
		out += c;
	}
	return out;
}

bool matches(std::string_view message, std::string_view search) {
	return search.empty() || lower(message).find(lower(search)) != std::wstring::npos;
}

std::vector<std::string> arguments(const Query &query) {
	std::vector<std::string> args = {"--no-pager", "--output=json", "--all",
	                                 std::string("--output-fields=") + FIELDS,
	                                 "--lines=" + (query.since ? std::string("all") : std::to_string(query.limit))};
	if (query.since) {
		std::string micro = std::to_string(query.since % 1000000);
		micro.insert(0, 6 - micro.size(), '0');
		args.push_back("--since=@" + std::to_string(query.since / 1000000) + "." + micro);
	}
	if (query.follow) args.push_back("--follow");
	if (query.boot == Boot::Current) args.push_back("--boot=0");
	else if (query.boot == Boot::Previous) args.push_back("--boot=-1");
	else if (query.follow) args.push_back("--boot=all");  // following means this boot otherwise
	if (query.priority >= 0 && query.priority < 7) args.push_back("--priority=" + std::to_string(query.priority));
	if (query.source == Source::System) args.push_back("--system");
	if (query.source == Source::User) args.push_back("--user");
	if (!query.search.empty() && !query.since) {
		args.push_back("--case-sensitive=no");
		args.push_back("--grep=" + escape_regex(query.search));
	}
	// a match and not --dmesg, which would change the boot asked for
	if (query.source == Source::Kernel) args.push_back("_TRANSPORT=kernel");
	if (!query.program.empty()) args.push_back("SYSLOG_IDENTIFIER=" + query.program);
	return args;
}

std::string printable(std::string_view text) {
	std::string out;
	out.reserve(text.size());
	for (std::size_t i = 0; i < text.size();) {
		const auto c = static_cast<unsigned char>(text[i]);
		if (c == 0x1b) {  // a terminal escape: ESC [ parameters letter
			i++;
			if (i < text.size() && text[i] == '[') {
				for (i++; i < text.size() && (text[i] < '@' || text[i] > '~'); i++) {}
				if (i < text.size()) i++;
			}
			continue;
		}
		if (c < 0x20 || c == 0x7f) {
			if (c == '\n' || c == '\t') out += static_cast<char>(c);
			i++;
			continue;
		}
		const std::size_t length = utf8_length(text.substr(i));
		if (length == 0) {
			out += "\xef\xbf\xbd";  // the replacement character
			i++;
			continue;
		}
		out.append(text.substr(i, length));
		i += length;
	}
	return out;
}

std::optional<Entry> parse_entry(std::string_view line) {
	const auto object = parse_line(line);
	if (object.is_null()) return std::nullopt;
	Entry entry;
	number(field(object, "__REALTIME_TIMESTAMP"), entry.time);
	number(field(object, "PRIORITY"), entry.priority);
	if (entry.priority < 0 || entry.priority > 7) entry.priority = 6;
	entry.message = field(object, "MESSAGE");
	entry.identifier = field(object, "SYSLOG_IDENTIFIER");
	entry.program = entry.identifier;
	for (const char *name : {"_COMM", "_SYSTEMD_UNIT", "_TRANSPORT"})
		if (entry.program.empty()) entry.program = field(object, name);
	entry.raw = line;
	entry.cursor = field(object, "__CURSOR");
	return entry;
}

std::vector<std::pair<std::string, std::string>> fields(std::string_view line) {
	std::vector<std::pair<std::string, std::string>> out;
	const auto object = parse_line(line);
	if (object.is_null()) return out;
	for (const auto &[name, value] : object.items()) out.emplace_back(printable(name), printable(value_text(value)));
	return out;
}

bool Reader::start(const std::string &program, const std::vector<std::string> &args) {
	stop();
	partial_.clear();
	errors_.clear();
	skipping_ = false;

	int out[2], err[2];
	if (pipe2(out, O_CLOEXEC) != 0) return false;
	if (pipe2(err, O_CLOEXEC) != 0) {
		const int saved = errno;
		close(out[0]);
		close(out[1]);
		errno = saved;
		return false;
	}
	std::vector<char *> argv = {const_cast<char *>(program.c_str())};
	for (const auto &a : args) argv.push_back(const_cast<char *>(a.c_str()));
	argv.push_back(nullptr);

	posix_spawn_file_actions_t actions;
	posix_spawn_file_actions_init(&actions);
	posix_spawn_file_actions_addopen(&actions, 0, "/dev/null", O_RDONLY, 0);
	posix_spawn_file_actions_adddup2(&actions, out[1], 1);
	posix_spawn_file_actions_adddup2(&actions, err[1], 2);
	pid_t pid = -1;
	const int error = posix_spawnp(&pid, program.c_str(), &actions, nullptr, argv.data(), environ);
	posix_spawn_file_actions_destroy(&actions);
	close(out[1]);
	close(err[1]);
	if (error != 0) {
		close(out[0]);
		close(err[0]);
		errno = error;
		return false;
	}
	fcntl(out[0], F_SETFL, O_NONBLOCK);
	fcntl(err[0], F_SETFL, O_NONBLOCK);
	out_ = out[0];
	err_ = err[0];
	pid_ = pid;
	return true;
}

void Reader::stop() {
	close_fd(out_);
	close_fd(err_);
	if (pid_ > 0) {
		kill(pid_, SIGKILL);  // it only reads: nothing is lost
		while (waitpid(pid_, nullptr, 0) < 0 && errno == EINTR) {}
		pid_ = -1;
	}
}

bool Reader::read_lines(std::vector<std::string> &lines) {
	if (out_ < 0) return false;
	char buffer[65536];
	for (std::size_t total = 0; total < READ_AT_ONCE;) {
		const ssize_t n = read(out_, buffer, sizeof(buffer));
		if (n < 0) {
			if (errno == EINTR) continue;
			if (errno == EAGAIN || errno == EWOULDBLOCK) return true;
		}
		if (n <= 0) {
			close_fd(out_);
			return false;
		}
		total += static_cast<std::size_t>(n);
		std::string_view data(buffer, static_cast<std::size_t>(n));
		for (std::size_t end; (end = data.find('\n')) != std::string_view::npos; data.remove_prefix(end + 1)) {
			if (!skipping_ && partial_.size() + end <= LINE_MAX_BYTES) {
				partial_.append(data.substr(0, end));
				lines.push_back(std::move(partial_));
			}
			partial_.clear();
			skipping_ = false;
		}
		if (skipping_ || partial_.size() + data.size() > LINE_MAX_BYTES) {
			partial_.clear();
			skipping_ = true;
		} else
			partial_.append(data);
	}
	return true;
}

const std::string &Reader::errors() {
	char buffer[1024];
	while (err_ >= 0) {
		const ssize_t n = read(err_, buffer, sizeof(buffer));
		if (n < 0 && errno == EINTR) continue;
		if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) break;
		if (n <= 0) {
			close_fd(err_);
			break;
		}
		// past the limit it is still read, so that the program never waits on a full pipe
		if (errors_.size() < ERRORS_MAX)
			errors_.append(buffer, std::min(static_cast<std::size_t>(n), ERRORS_MAX - errors_.size()));
	}
	return errors_;
}

int Reader::finish() {
	errors();
	int status = 0;
	pid_t done = -1;
	if (pid_ > 0)
		while ((done = waitpid(pid_, &status, 0)) < 0 && errno == EINTR) {}
	pid_ = -1;
	close_fd(out_);
	close_fd(err_);
	return done > 0 && WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

}  // namespace logs
