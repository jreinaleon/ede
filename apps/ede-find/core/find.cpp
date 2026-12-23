// SPDX-FileCopyrightText: 2026 Jose Reina Leon
// SPDX-License-Identifier: GPL-2.0-or-later

#include "find.h"

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstring>
#include <ctime>

#include <fcntl.h>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

namespace find {
namespace {

// read in one poll(), so the window stays alive with a long output
constexpr std::size_t PER_POLL = 256 * 1024;

// processes that were killed and had not ended yet (a disk that does not answer)
std::vector<pid_t> abandoned;

void reap() {
	std::erase_if(abandoned, [](pid_t p) { return waitpid(p, nullptr, WNOHANG) != 0; });
}


// Reads at most `limit` bytes; closes the pipe at its end
void drain(edelib::UniqueFd &fd, std::string &into, std::size_t limit) {
	char buffer[65536];
	std::size_t got = 0;
	while (fd && got < limit) {
		const ssize_t n = read(fd.get(), buffer, sizeof(buffer));
		if (n > 0) {
			into.append(buffer, static_cast<std::size_t>(n));
			got += static_cast<std::size_t>(n);
		} else if (n < 0 && errno == EINTR) {
			continue;
		} else {
			if (n == 0 || errno != EAGAIN) fd.reset();
			return;
		}
	}
}

std::string without_slash(std::string path) {
	while (path.size() > 1 && path.back() == '/') path.pop_back();
	return path;
}

}  // namespace

std::string name_pattern(const std::string &name) {
	const bool wild = name.find_first_of("*?") != std::string::npos;
	std::string out = wild ? "" : "*";
	for (char c : name) {
		if (c == '[' || c == ']' || c == '\\') out += '\\';
		out += c;
	}
	if (!wild) out += '*';
	return out;
}

bool index_can_answer(const Query &query) { return query.text.empty() && !query.name.empty(); }

std::vector<std::string> command(const Query &query, const std::string &program) {
	if (query.index) {
		std::vector<std::string> args{program, "--basename", "--null"};
		if (!query.match_case) args.emplace_back("--ignore-case");
		args.insert(args.end(), {"--", name_pattern(query.name)});
		return args;
	}
	const std::string folder = without_slash(query.folder);
	// -H: the chosen folder may be a link; links inside it are not followed
	std::vector<std::string> args{program, "-H", folder, "-mindepth", "1"};
	// the trees of the kernel hold no files of anybody
	for (const char *skip : {"/proc", "/sys", "/dev", "/run"})
		if (folder == "/") args.insert(args.end(), {"-path", skip, "-prune", "-o"});
	if (!query.hidden) args.insert(args.end(), {"-name", ".*", "-prune", "-o"});
	if (!query.name.empty())
		args.insert(args.end(), {query.match_case ? "-name" : "-iname", name_pattern(query.name)});
	if (query.days > 0) args.insert(args.end(), {"-mmin", "-" + std::to_string(query.days * 1440L)});
	if (!query.text.empty()) {
		if (query.type == Type::FOLDERS) args.emplace_back("-false");
		args.insert(args.end(), {"-type", "f", "-exec", "grep", "--files-with-matches", "--null",
		                         "--binary-files=without-match", "--fixed-strings"});
		if (!query.match_case) args.emplace_back("--ignore-case");
		args.insert(args.end(), {"-e", query.text, "--", "{}", "+"});
		return args;
	}
	if (query.type == Type::FILES) args.insert(args.end(), {"!", "-type", "d"});
	if (query.type == Type::FOLDERS) args.insert(args.end(), {"-type", "d"});
	args.emplace_back("-print0");
	return args;
}

bool accept(const Query &query, const std::string &path, std::int64_t now, Entry &entry) {
	const std::string folder = without_slash(query.folder);
	const std::string prefix = folder == "/" ? folder : folder + "/";
	if (path.size() <= prefix.size() || !path.starts_with(prefix)) return false;
	if (!query.hidden && ("/" + path.substr(prefix.size())).find("/.") != std::string::npos) return false;
	struct stat st;
	if (lstat(path.c_str(), &st) != 0) return false;  // the index may be old
	const bool is_folder = S_ISDIR(st.st_mode);
	if (query.type == Type::FILES && is_folder) return false;
	if (query.type == Type::FOLDERS && !is_folder) return false;
	if (query.days > 0 && now - st.st_mtime >= query.days * 86400L) return false;
	entry = {path, static_cast<std::uint64_t>(st.st_size), st.st_mtime, is_folder};
	return true;
}

std::string printable(const std::string &text) {
	std::string out;
	for (std::size_t i = 0; i < text.size();) {
		const unsigned char c = static_cast<unsigned char>(text[i]);
		std::size_t length = c < 0x80 ? 1 : (c >> 5) == 6 && c >= 0xC2 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 && c <= 0xF4 ? 4 : 0;
		bool good = length > 0 && i + length <= text.size();
		for (std::size_t k = 1; good && k < length; k++)
			good = (static_cast<unsigned char>(text[i + k]) & 0xC0) == 0x80;
		if (!good || c < 0x20 || c == 0x7F) {
			out += '?';
			i++;
			continue;
		}
		out.append(text, i, length);
		i += length;
	}
	return out;
}

Search::~Search() { stop(); }

bool Search::start(const Query &query, const std::string &program) {
	stop();
	reap();
	query_ = query;
	pending_.clear();
	errors_.clear();
	first_problem_.clear();
	problems_ = 0;
	failed_ = false;
	if (program.empty()) return false;
	int ends[2];
	if (pipe2(ends, O_CLOEXEC) != 0) return false;
	edelib::UniqueFd out_read(ends[0]), out_write(ends[1]);
	if (pipe2(ends, O_CLOEXEC) != 0) return false;
	edelib::UniqueFd err_read(ends[0]), err_write(ends[1]);
	posix_spawn_file_actions_t actions;
	posix_spawn_file_actions_init(&actions);
	posix_spawn_file_actions_addopen(&actions, 0, "/dev/null", O_RDONLY, 0);
	posix_spawn_file_actions_adddup2(&actions, out_write.get(), 1);
	posix_spawn_file_actions_adddup2(&actions, err_write.get(), 2);
	// its own group: stop() ends grep too
	posix_spawnattr_t attr;
	posix_spawnattr_init(&attr);
	sigset_t defaults;
	sigemptyset(&defaults);
	sigaddset(&defaults, SIGPIPE);
	posix_spawnattr_setsigdefault(&attr, &defaults);
	posix_spawnattr_setpgroup(&attr, 0);
	posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETPGROUP | POSIX_SPAWN_SETSIGDEF);

	// names are UTF-8, whatever the language of the session
	std::vector<std::string> env;
	for (char **e = environ; *e; e++)
		if (std::strncmp(*e, "LC_", 3) != 0 && std::strncmp(*e, "LANG", 4) != 0) env.emplace_back(*e);
	env.emplace_back("LC_ALL=C.UTF-8");
	std::vector<std::string> args = command(query, program);
	std::vector<char *> argv, envp;
	for (std::string &a : args) argv.push_back(a.data());
	for (std::string &e : env) envp.push_back(e.data());
	argv.push_back(nullptr);
	envp.push_back(nullptr);

	pid_t child = -1;
	const int error = posix_spawnp(&child, argv[0], &actions, &attr, argv.data(), envp.data());
	posix_spawn_file_actions_destroy(&actions);
	posix_spawnattr_destroy(&attr);
	out_write.reset();
	err_write.reset();
	if (error != 0) return false;
	pid_ = child;
	out_ = std::move(out_read);
	err_ = std::move(err_read);
	fcntl(out_.get(), F_SETFL, O_NONBLOCK);
	fcntl(err_.get(), F_SETFL, O_NONBLOCK);
	return true;
}

// the whole paths that have arrived
void Search::take(std::vector<Entry> &found) {
	const std::int64_t now = std::time(nullptr);
	std::size_t start = 0;
	for (std::size_t end; (end = pending_.find('\0', start)) != std::string::npos; start = end + 1) {
		Entry entry;
		if (accept(query_, pending_.substr(start, end - start), now, entry)) found.push_back(std::move(entry));
	}
	pending_.erase(0, start);
}

bool Search::poll(std::vector<Entry> &found) {
	reap();
	if (pid_ <= 0) return true;
	drain(err_, errors_, PER_POLL);
	for (std::size_t end; (end = errors_.find('\n')) != std::string::npos; errors_.erase(0, end + 1)) {
		if (first_problem_.empty()) first_problem_ = errors_.substr(0, end);
		problems_++;
	}
	if (errors_.size() > PER_POLL) errors_.clear();
	drain(out_, pending_, PER_POLL);
	take(found);
	if (out_ || err_) return false;
	int status = 0;
	const pid_t got = waitpid(pid_, &status, WNOHANG);
	if (got == 0) return false;
	pid_ = -1;
	// both find and plocate end with 1 for "nothing" or for a folder they could not read
	failed_ = got > 0 && (!WIFEXITED(status) || WEXITSTATUS(status) > 1);
	return true;
}

void Search::close_pipes() {
	out_.reset();
	err_.reset();
}

void Search::stop() {
	close_pipes();
	if (pid_ <= 0) return;
	kill(-pid_, SIGKILL);
	if (waitpid(pid_, nullptr, WNOHANG) == 0) abandoned.push_back(pid_);
	pid_ = -1;
}

}  // namespace find
