/*
 *
 * Run external program
 * Copyright (c) 2005-2009 edelib authors
 * Part of the code was based on GLib's gspawn.c, copyright (c) 2000 Red Hat
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this library.  If not, see <http://www.gnu.org/licenses/>.
 */

#include <edelib/Nls.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <stdlib.h>
#include <fcntl.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include <sys/param.h> /* BSD's keeps BSD specific macro (for #ifdef) in this file */

#ifdef BSD
# include <limits.h>      /* PATH_MAX */
# include <sys/signal.h>  /* SIGPIPE, SIG_DFL */
#endif

#if defined(sun) || defined(__sun)
# include <limits.h>      /* PATH_MAX */
# include <signal.h>      /* signal() */
#endif

#include <string>
#include <string_view>
#include <vector>

#include <edelib/Run.h>
#include <edelib/Debug.h>
#include <edelib/Handle.h>

namespace edelib {

/*
 * A bunch of these functions are shamelessly stolen from glib (gspawn.c) and/or are
 * served as ideas for writing the current ones. Also, the way of using pipes with grandchild process
 * is also from glib. What to say, a good library :)
 */

/*
 * Splits a command line into words like a (very small) shell: words are separated by blanks,
 * '...' keeps everything literally, "..." allows \" and \\ inside, and a backslash outside
 * quotes escapes the next character. There is no variable or glob expansion.
 */
static std::vector<std::string> cmd_split(const char* cmd) {
	std::vector<std::string> words;
	std::string cur;
	bool in_word = false;

	for(const char *p = cmd; *p; p++) {
		char c = *p;

		if(c == ' ' || c == '\t' || c == '\n') {
			if(in_word) {
				words.push_back(cur);
				cur.clear();
				in_word = false;
			}
			continue;
		}

		in_word = true;

		if(c == '\'') {
			for(p++; *p && *p != '\''; p++) cur += *p;
			if(!*p) break;
		} else if(c == '"') {
			for(p++; *p && *p != '"'; p++) {
				if(*p == '\\' && (p[1] == '"' || p[1] == '\\')) p++;
				cur += *p;
			}
			if(!*p) break;
		} else if(c == '\\' && p[1]) {
			cur += *++p;
		} else {
			cur += c;
		}
	}

	if(in_word) words.push_back(cur);

	return words;
}

static int convert_from_errno(int e, int fallback) {
	switch(e) {
		case ENOEXEC:
			return RUN_NOT_EXEC;
		case ENOENT:
			return RUN_NOT_FOUND;
		case EACCES:
			return RUN_NO_ACCESS;
	}

	return fallback;
}

static void write_int(int fd, int val) {
	E_RETURN_IF_FAIL(fd != -1);

	char* buf = (char*)&val;
	int bufsz = sizeof(val), count = 0;

	while(bufsz > 0) {
		count = write(fd, buf, bufsz);
		if(count < 0) {
			if(errno != EINTR)
				return;
		} else {
			bufsz -= count;
			buf += count;
		}
	}
}

static bool read_ints(int fd, int* buf, int bufsz, int* int_read) {
	E_RETURN_VAL_IF_FAIL(fd != -1, false);

	unsigned int bytes, part;
	errno = 0;
	bytes = part = *int_read = 0;

	while(1) {
		/* extra safety */
		if(bytes >= sizeof(int) * 2)
			break;

		while(1) {
			part = read(fd, (char*)buf + bytes, sizeof(int) * bufsz - bytes);
			if(errno != EINTR)
				break;
		}

		if(part > 0) {
			bytes += part;
		} else if(part == 0) {
			break;
		} else {
			/* bad happened; bail out */
			return false;
		}
	}

	*int_read = (int)(bytes / sizeof(int));
	return true;
}

static void exec_cmd_via_shell(const char* program, const std::vector<char*>& args) {
	/* "/bin/sh", the program, its arguments and the final NULL (args ends with one) */
	std::vector<char*> new_args;
	new_args.reserve(args.size() + 1);
	new_args.push_back(const_cast<char*>("/bin/sh"));
	new_args.push_back(const_cast<char*>(program));
	new_args.insert(new_args.end(), args.begin() + 1, args.end());

	execv(new_args[0], new_args.data());
}

static void exec_cmd(const char* cmd, int child_err_report_fd) {
	/* let it be closed on exec */
	if(child_err_report_fd != -1)
		fcntl(child_err_report_fd, F_SETFD, FD_CLOEXEC); 

	std::vector<std::string> words = cmd_split(cmd);
	std::vector<char*> args;
	args.reserve(words.size() + 1);
	for(std::string& word : words)
		args.push_back(word.data());
	args.push_back(NULL);

	if(words.empty()) {
		errno = ENOENT;
	} else if(words[0].find('/') != std::string::npos) {
		/* see if it has a path component in itself */
		execv(args[0], args.data());

		/* execute it then via shell if failed */
		if(errno == ENOEXEC)
			exec_cmd_via_shell(args[0], args);
	} else {
		/*
		 * search PATH then; here will not be used file_path() or similar checker
		 * but execve() will be directly called on each path component and if failed,
		 * it will go to the next available
		 */
		const char* env = getenv("PATH");
		/* in glib was stated that '.' is put last for security so I'm using that here too */
		std::string_view path = env ? env : "/bin:/usr/bin:.";

		while(!path.empty()) {
			const std::string_view::size_type colon = path.find(':');
			const std::string_view dir = path.substr(0, colon);
			path.remove_prefix(colon == std::string_view::npos ? path.size() : colon + 1);
			if(dir.empty())
				continue;

			const std::string name = std::string(dir) + "/" + words[0];

			/* execute it */
			execv(name.c_str(), args.data());

			/* or try with shell instead */
			if(errno == ENOEXEC)
				exec_cmd_via_shell(name.c_str(), args);

			/* these indicates that current entry wasn't found; go to the next */
			if(errno != EACCES && errno != ENOENT && errno != ENOTDIR)
				break;
		}
	}

	/* quickly save it before any further stdlib calls */
	const int errnosv = errno;

	/* got here; everything failed so report it then */
	if(child_err_report_fd != -1) {
		/* report for async code */
		write_int(child_err_report_fd, RUN_EXECVE_FAILED);
		write_int(child_err_report_fd, errnosv);
		_exit(1);
	} else {
		/* report for sync code */
		_exit(errnosv);
	}
}

static bool make_pipe(UniqueFd& read_end, UniqueFd& write_end) {
	int fds[2];
	if(pipe(fds) != 0)
		return false;

	read_end.reset(fds[0]);
	write_end.reset(fds[1]);
	return true;
}

static int fork_child_async(const char* cmd, int* child_pid) {
	pid_t pid, grandchild_pid;
	UniqueFd pid_read, pid_write, err_read, err_write;
	int null_dev;

	/* by default is assumed how command wasn't found */
	int ret = RUN_NOT_FOUND;

	errno = 0;
	if(!make_pipe(pid_read, pid_write) || !make_pipe(err_read, err_write)) {
		E_WARNING(_("%s: pipe() failed with '%s'\n"), E_STRLOC, strerror(errno));
		return RUN_PIPE_FAILED;
	}

	pid = fork();

	if(pid < 0) {
		E_WARNING(_("%s: fork() failed with '%s'\n"), E_STRLOC, strerror(errno));
		return RUN_FORK_FAILED;
	} else if(pid == 0) {
		signal(SIGPIPE, SIG_DFL);

		pid_read.reset();
		err_read.reset();

		/* TODO stdin, stdout, stderr */

		grandchild_pid = fork();

		if(grandchild_pid < 0) {
			/* report -1 as returned value */
			write_int(pid_write.get(), grandchild_pid);
			write_int(err_write.get(), RUN_FORK_FAILED);
			_exit(1);
		} else if(grandchild_pid == 0) {
			/* 
			 * second child code is here; from now on every error
			 * is reported via pipe
			 */
			null_dev = open("/dev/null", O_RDWR);

			if(null_dev == -1) {
				write_int(pid_write.get(), grandchild_pid);
				write_int(err_write.get(), errno);
				_exit(1);
			}

			/* close on exec */
			fcntl(err_write.get(), F_SETFD, FD_CLOEXEC);

			/* just send stdin, stdout, stderr to null dev */
			dup2(null_dev, 0);

			dup2(null_dev, 1);

			dup2(null_dev, 2);

			exec_cmd(cmd, err_write.get());
		} else {
			/* child (a grandchild parent) is here; report it's pid before normal exit */
			write_int(pid_write.get(), grandchild_pid);
			err_write.reset();
			_exit(0);
		}
	} else {
		/* parent */
		int status, buf[2], n_ints = 0;

		pid_write.reset();
		err_write.reset();

		/* reap intermediate child */
		while(waitpid(pid, &status, 0) < 0) {
			if(errno == EINTR)
				continue;
			break;
		}

		if(!read_ints(err_read.get(), buf, 2, &n_ints))
			goto fail;

		/* child signaled some error; inspect it and bail out */
		if(n_ints >= 2) {
			ret = convert_from_errno(buf[1], buf[0]);
			goto fail;
		}

		/* get pid from grandchild pid, this is the pid of actual forked program */
		n_ints = 0;
		if(!read_ints(pid_read.get(), buf, 1, &n_ints)) {
			ret = RUN_PIPE_FAILED;
			goto fail;
		}

		if(n_ints < 1) {
			ret = RUN_PIPE_FAILED;
			goto fail;
		}

		if(child_pid)
			*child_pid = buf[0];

		/* everything went fine */
		return 0;
	}

fail:
	/* we got some error in first child; reap it so it does not become a zombie */
	if(pid > 0) {
		while(waitpid(pid, NULL, 0) < 0) {
			if(errno != EINTR)
				break;
		}
	}

	return ret;
}

static int fork_child_sync(const char* cmd) {
	pid_t pid;
	int null_dev;

	pid = fork();
	if(pid == -1)
		return RUN_FORK_FAILED;
	else if(pid == 0) {
		/* child */
		null_dev = open("/dev/null", O_RDWR);
		if(null_dev == -1)
			return RUN_FORK_FAILED;

		/* just send stdin, stdout, stderr to null dev */
		dup2(null_dev, 0);

		dup2(null_dev, 1);

		dup2(null_dev, 2);

		exec_cmd(cmd, -1);
	}

	/* parent */
	int status, ret = -1;
	if(waitpid(pid, &status, 0) == -1)
		return RUN_WAITPID_FAILED;

	if(!WIFEXITED(status))
		ret = WEXITSTATUS(status);
	else if(WIFSIGNALED(status))
		ret = WTERMSIG(status);
	else {
		int s = WEXITSTATUS(status);
		ret = convert_from_errno(s, s);
	}

	return ret;
}

static int run_internal(bool async, int *child_pid, const char *fmt, va_list args) {
	E_ASSERT(fmt != NULL);

	/* commands can be long (paths, URLs): size the buffer to the result */
	va_list copy;
	va_copy(copy, args);
	int len = vsnprintf(NULL, 0, fmt, copy);
	va_end(copy);
	if(len < 0) return RUN_EMPTY;

	std::vector<char> buf((size_t)len + 1);
	vsnprintf(buf.data(), buf.size(), fmt, args);

	return async ? fork_child_async(buf.data(), child_pid) : fork_child_sync(buf.data());
}

int run_sync(const char* fmt, ...) {
	int ret;
	va_list args;

	va_start(args, fmt);
	ret = run_internal(false, 0, fmt, args);
	va_end(args);

	return ret;
}

int run_async_with_pid(int *child_pid, const char *fmt, ...) {
	int ret;
	va_list args;

	va_start(args, fmt);
	ret = run_internal(true, child_pid, fmt, args);
	va_end(args);

	return ret;
}

int run_async(const char *fmt, ...) {
	int ret;
	va_list args;

	va_start(args, fmt);
	ret = run_internal(true, NULL, fmt, args);
	va_end(args);

	return ret;
}

std::string shell_quote(const char *s) {
	std::string ret = "'";
	for(; s && *s; s++) {
		if(*s == '\'')
			ret += "'\\''";
		else
			ret += *s;
	}
	ret += '\'';
	return ret;
}

}
