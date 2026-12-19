/*
 *
 * Various functions
 * Copyright (c) 2005-2007 edelib authors
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this library. If not, see <http://www.gnu.org/licenses/>.
 */

#include <stdlib.h> // getenv
#include <string.h> // strlen

#include <edelib/Debug.h>
#include <edelib/Util.h>
#include <edelib/StrUtil.h>
#include <sys/types.h>
#include <unistd.h>  // access, getuid, sysconf
#include <pwd.h>     // getpwuid_r
#include <filesystem>

namespace edelib {

typedef std::list<std::string> StringList;
typedef std::list<std::string>::iterator StringListIter;

static std::string _config_get(const char* env, const char* fallback) {
	int len = 0;
	char* path = getenv(env);
	if(!path)
		goto bail;
	/*
	 * getenv() can return empty variable ("") and
	 * will see it as existing; with additional checking
	 * we make sure we have meaningfull data
	 */
	len = strlen(path);
	if(!len)
		goto bail;

	// case when we got only one character in path
	if(len == 1)
		return path;
	else {
		std::string ret;
		ret.reserve(len);
		// assure path does not ends with slash.
		if(path[len-1] == '/') 
			ret.assign(path, len-1);
		else
			ret.assign(path);
		return ret;
	}

bail:
	std::string ret;
	ret.reserve(128);

	ret = dir_home();
	// unable to fetch HOME @#??#; fall to '~/'
	if(ret.empty())
		ret = "~/";

	ret += fallback;
	return ret;
}

static int _dirs_get(const char* env, const char* fallback, StringList& lst) {
	E_ASSERT(fallback != NULL);

	char* path = getenv(env);
	if(!path)
		path = (char*)fallback;

	stringtok(lst, path, ":");
	return lst.size();
}

static void _build_path_segment(const char* separator, int separator_len, 
		const char* path, 
		int keep_leading, int keep_trailing, 
		std::string& ret) 
{
	const char* p = path;
	const char* end;

	if(separator_len && !keep_leading) {
		while(p && strncmp(p, separator, separator_len) == 0)
			p += separator_len;
	}

	end = p + strlen(p);

	if(separator_len && !keep_trailing) {
		const char* t = p + separator_len;

		while(end >= t && strncmp(end - separator_len, separator, separator_len) == 0)
			end -= separator_len;
	}

	ret.append(p, end - p);
}

std::string user_config_dir(void) { 
	return _config_get("XDG_CONFIG_HOME", "/.config");
}

std::string user_data_dir(void) {
	return _config_get("XDG_DATA_HOME", "/.local/share");
}

std::string user_cache_dir(void) {
	return _config_get("XDG_CACHE_HOME", "/.cache");
}

int system_config_dirs(StringList& lst) {
	/*
	 * stringtok will correctly see /etc/xdg (without ':')
	 * as one entry
	 */
	return _dirs_get("XDG_CONFIG_DIRS", "/etc/xdg", lst);
}

int system_data_dirs(StringList& lst) {
	return _dirs_get("XDG_DATA_DIRS", "/usr/local/share:/usr/share", lst);
}

std::string build_filename(const char* p1, const char* p2, const char* p3) {
	E_ASSERT(p1 != NULL);
	
	std::string ret;
	int separator_len = strlen("/");
	int keep_trailing = 1;

	// see if we have other params so can keep trailing separator
	if(!p2 && !p3)
		keep_trailing = 1;
	else
		keep_trailing = 0;

	_build_path_segment("/", separator_len, p1, 1, keep_trailing, ret);

	if(p2) {
		ret += "/";

		if(p3)
			keep_trailing = 0;
		else
			keep_trailing = 1;

		_build_path_segment("/", separator_len, p2, 0, keep_trailing, ret);
	}

	if(p3) {
		ret += "/";
		_build_path_segment("/", separator_len, p3, 0, 1, ret);
	}

	return ret;
}

std::string dir_home(void) {
	const char* p = getenv("HOME");
	if(E_LIKELY(p)) return p;

	/* fall back to the passwd entry */
	long bufsz = sysconf(_SC_GETPW_R_SIZE_MAX);
	if(bufsz <= 0) bufsz = 1024;

	std::string buf(bufsz, '\0');
	struct passwd pwd, *pw = NULL;
	if(getpwuid_r(getuid(), &pwd, &buf[0], buf.size(), &pw) != 0 || !pw)
		return "";

	return pw->pw_dir;
}

std::string file_path(const char* fname, bool skip_link) {
	E_ASSERT(fname != NULL);
	namespace fs = std::filesystem;

	/* a regular file that can be executed */
	auto runnable = [](const std::string& path) {
		std::error_code ec;
		return fs::is_regular_file(path, ec) && access(path.c_str(), X_OK) == 0;
	};

	if(runnable(fname))
		return fname;

	const char* val = getenv("PATH");
	if(!val)
		return "";

	StringList vs;
	stringtok(vs, val, ":");

	for(StringListIter it = vs.begin(); it != vs.end(); ++it) {
		std::string path = *it + "/" + fname;
		if(!runnable(path))
			continue;

		std::error_code ec;
		if(skip_link && fs::is_symlink(path, ec))
			continue;

		return path;
	}

	return "";
}

}
